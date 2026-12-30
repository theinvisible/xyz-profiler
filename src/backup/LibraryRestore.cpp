#include "LibraryRestore.h"

#include "LibraryBackup.h"
#include "TarArchive.h"
#include "ZstdStream.h"
#include "db/CoverFile.h"
#include "db/Database.h"
#include "db/Migrations.h"
#include "db/MovieRepository.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QStorageInfo>
#include <QTemporaryDir>

#include <algorithm>

namespace xyz {
namespace {

constexpr int kKeptSafetyBackups = 3;
constexpr auto kWorkPrefix = "xyzbak-restore-";

QByteArray hashOf(const QString& path)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) return {};
    return hash.result();
}

// Leftovers of a run that crashed. Only folders this class made, and only old
// ones: another instance may be busy with a recent one.
void removeStaleWorkFolders(const QDir& root)
{
    const auto folders = root.entryInfoList({QLatin1String(kWorkPrefix) + QStringLiteral("??????")},
                                            QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo& folder : folders)
        if (folder.lastModified() < QDateTime::currentDateTime().addDays(-1))
            QDir(folder.absoluteFilePath()).removeRecursively();
}

// Covers the library keeps itself, i.e. files directly in covers/.
QStringList ownCovers(Database& db, const QString& libraryRoot)
{
    MovieRepository repo(db);
    repo.setLibraryRoot(libraryRoot);
    const QString folder = QDir(coversDirectory(libraryRoot)).absolutePath();
    QStringList out;
    const auto titles = repo.localData();
    for (const auto& title : titles)
        for (const QString& path : {title.coverFrontPath, title.coverBackPath}) {
            if (path.isEmpty()) continue;
            const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
            if (QFileInfo(clean).absolutePath() == folder) out << clean;
        }
    return out;
}

QStringList firstColumn(QSqlQuery& q)
{
    QStringList out;
    while (q.next()) out << q.value(0).toString();
    return out;
}

QString quoted(const QString& identifier)
{
    QString escaped = identifier;
    escaped.replace(u'"', QStringLiteral("\"\""));
    return u'"' + escaped + u'"';
}

// Replaces the content of every table by that of the attached database "src".
// Both have the same schema version. Returns an error message.
QString copyTables(QSqlDatabase conn)
{
    QSqlQuery q(conn);
    const auto error = [&q] { return q.lastError().text(); };

    // movies_fts is copied like any table; SQLite maintains the movies_fts_*
    // tables behind it.
    if (!q.exec(QStringLiteral(
            "SELECT name FROM main.sqlite_master WHERE type = 'table' AND name NOT GLOB 'sqlite_*' "
            "AND name NOT GLOB 'movies_fts_*' AND name <> 'schema_version'")))
        return error();
    const QStringList tables = firstColumn(q);

    for (const QString& table : tables) {
        q.prepare(QStringLiteral("SELECT name FROM pragma_table_info(?)"));
        q.addBindValue(table);
        if (!q.exec()) return error();
        QStringList columns = firstColumn(q);
        std::transform(columns.begin(), columns.end(), columns.begin(), quoted);
        const QString list = columns.join(QStringLiteral(", "));
        const QString name = quoted(table);

        if (!q.exec(QStringLiteral("DELETE FROM main.%1").arg(name))
            || !q.exec(QStringLiteral("INSERT INTO main.%1 (%2) SELECT %2 FROM src.%1").arg(name, list))
            || !q.exec(QStringLiteral("SELECT (SELECT COUNT(*) FROM main.%1) = (SELECT COUNT(*) FROM src.%1)")
                           .arg(name))
            || !q.next())
            return error();
        if (!q.value(0).toBool()) return QStringLiteral("%1: incomplete").arg(table);
    }
    if (!q.exec(QStringLiteral("PRAGMA main.foreign_key_check"))) return error();
    if (q.next()) return QStringLiteral("%1: inconsistent").arg(q.value(0).toString());
    return {};
}

} // namespace

LibraryRestore::LibraryRestore(QString libraryPath)
    : m_libraryPath(std::move(libraryPath)), m_libraryRoot(QFileInfo(m_libraryPath).absolutePath())
{}

LibraryRestore::~LibraryRestore() = default;

bool LibraryRestore::fail_(const QString& message)
{
    m_errorString = message;
    return false;
}

bool LibraryRestore::failDamaged_(const QString& detail)
{
    return fail_(tr("The backup is damaged or incomplete (%1).").arg(detail));
}

// ---------------------------------------------------------------------------
// prepare
// ---------------------------------------------------------------------------

bool LibraryRestore::prepare(const QString& backupPath, const BackupProgress& progress)
{
    m_prepared = m_cancelled = false;
    m_errorString.clear();

    QFile file(backupPath);
    if (!file.open(QIODevice::ReadOnly))
        return fail_(tr("Cannot read %1: %2").arg(QDir::toNativeSeparators(backupPath), file.errorString()));
    if (!ZstdReader::looksLikeZstd(file.peek(4)))
        return fail_(tr("This is not an XYZ-Profiler backup."));

    ZstdReader stream(file);
    TarReader  tar(stream);
    if (!readManifest_(tar)) return false;

    removeStaleWorkFolders(QDir(m_libraryRoot));
    // Next to the library, so that covers only need to be moved.
    m_work = std::make_unique<QTemporaryDir>(QDir(m_libraryRoot).filePath(
        QLatin1String(kWorkPrefix) + QStringLiteral("XXXXXX")));
    if (!m_work->isValid() || !QDir(m_work->path()).mkdir(QStringLiteral("covers")))
        return fail_(tr("Cannot create a temporary folder: %1").arg(m_work->errorString()));
    const QStorageInfo storage(m_work->path());
    if (storage.isValid() && storage.bytesAvailable() < m_manifest.unpackedBytes)
        return fail_(tr("There is not enough free disk space to restore the backup."));

    if (!unpack_(tar, progress) || !checkDatabase_()) {
        m_work.reset();
        return false;
    }
    m_prepared = true;
    return true;
}

bool LibraryRestore::readManifest_(TarReader& tar)
{
    TarReader::Entry entry;
    const auto next = tar.next(entry);
    if (next == TarReader::Next::Error) return failDamaged_(tar.errorString());
    if (next == TarReader::Next::End || entry.name != QLatin1String("manifest.json"))
        return fail_(tr("This is not an XYZ-Profiler backup."));

    QByteArray json;
    if (!tar.readAll(json, 1024 * 1024)) return failDamaged_(tar.errorString());
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    if (o.value(QStringLiteral("format")).toString() != QLatin1String("xyz-profiler-backup"))
        return fail_(tr("This is not an XYZ-Profiler backup."));

    m_manifest.formatVersion = o.value(QStringLiteral("formatVersion")).toInt();
    m_manifest.schemaVersion = o.value(QStringLiteral("schemaVersion")).toInt();
    m_manifest.appVersion    = o.value(QStringLiteral("appVersion")).toString();
    m_manifest.created = QDateTime::fromString(o.value(QStringLiteral("created")).toString(), Qt::ISODate);
    m_manifest.titles        = o.value(QStringLiteral("titles")).toInt();
    m_manifest.covers        = o.value(QStringLiteral("covers")).toInt();
    m_manifest.unpackedBytes = o.value(QStringLiteral("unpackedBytes")).toInteger();

    if (m_manifest.formatVersion > kBackupFormatVersion
        || m_manifest.schemaVersion > Migrations::latestVersion())
        return fail_(tr("The backup was made with a newer version of XYZ-Profiler (%1). "
                        "Update the program to restore it.").arg(m_manifest.appVersion));
    if (m_manifest.formatVersion < 1) return failDamaged_(QStringLiteral("no format version"));
    return true;
}

bool LibraryRestore::unpack_(TarReader& tar, const BackupProgress& progress)
{
    // Exactly the names LibraryBackup writes. Nothing else may become a path.
    static const QRegularExpression coverName(QRegularExpression::anchoredPattern(
        QStringLiteral("covers/[A-Za-z0-9_][A-Za-z0-9_.-]{0,80}[A-Za-z0-9_]")));

    const double total = double(std::max<qint64>(1, m_manifest.unpackedBytes));
    qint64 done = 0;
    const auto advance = [&](qint64 bytes) {
        done += bytes;
        return !progress || progress(tr("Reading the backup…"), std::min(1.0, double(done) / total));
    };

    bool haveDatabase = false;
    int  covers = 0;
    TarReader::Entry entry;
    for (;;) {
        const auto next = tar.next(entry);
        if (next == TarReader::Next::Error) return failDamaged_(tar.errorString());
        if (next == TarReader::Next::End) break;

        if (entry.name == QLatin1String("library.db")) haveDatabase = true;
        else if (coverName.match(entry.name).hasMatch()) ++covers;
        else return failDamaged_(QStringLiteral("unexpected file"));

        // NewOnly: an entry that occurs twice is an error, not a replacement.
        QFile out(m_work->filePath(entry.name));
        if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return failDamaged_(out.errorString());
        switch (tar.copyTo(&out, advance)) {
        case TarReader::Copy::Done: break;
        case TarReader::Copy::ReadError: return failDamaged_(tar.errorString());
        case TarReader::Copy::Stopped: m_cancelled = true; return false;
        case TarReader::Copy::WriteError:
            return fail_(tr("Cannot write %1: %2").arg(QDir::toNativeSeparators(out.fileName()), out.errorString()));
        }
        if (!out.flush())
            return fail_(tr("Cannot write %1: %2").arg(QDir::toNativeSeparators(out.fileName()), out.errorString()));
    }
    if (!haveDatabase || covers != m_manifest.covers) return failDamaged_(QStringLiteral("missing files"));
    return true;
}

bool LibraryRestore::checkDatabase_()
{
    Database db;
    if (!db.open(m_work->filePath(QStringLiteral("library.db")))) return failDamaged_(db.errorString());
    {
        QSqlQuery q(db.handle());
        if (!q.exec(QStringLiteral("PRAGMA integrity_check")) || !q.next()) return failDamaged_(q.lastError().text());
        if (q.value(0).toString() != QLatin1String("ok")) return failDamaged_(q.value(0).toString());
    }
    // The file decides, not the manifest.
    const int version = Migrations::currentVersion(db);
    if (version < 1 || version > Migrations::latestVersion())
        return failDamaged_(QStringLiteral("schema version %1").arg(version));
    QString error;
    if (!Migrations::migrateToLatest(db, &error)) return failDamaged_(error);
    if (MovieRepository(db).count() != m_manifest.titles) return failDamaged_(QStringLiteral("missing titles"));
    return true;
}

// ---------------------------------------------------------------------------
// apply
// ---------------------------------------------------------------------------

bool LibraryRestore::apply(const BackupProgress& progress)
{
    m_errorString.clear();
    m_writtenCovers.clear();
    m_safetyBackupPath.clear();
    if (!m_prepared) return fail_(tr("There is no backup to restore."));
    m_prepared = false;   // the unpacked files are used up by this

    constexpr double kSafetyShare = 0.8;
    if (!backUpCurrent_([&](const QString&, double fraction) {
            if (progress) progress(tr("Saving the current library…"), kSafetyShare * fraction);
            return true;
        }))
        return false;

    if (progress) progress(tr("Replacing the library…"), kSafetyShare);
    if (placeCovers_() && replaceContent_()) {
        if (progress) progress(tr("Replacing the library…"), 1.0);
        m_work.reset();
        return true;
    }
    // The library still has its old content; take the added covers away again.
    for (const QString& path : std::as_const(m_writtenCovers)) QFile::remove(path);
    m_writtenCovers.clear();
    m_work.reset();
    return false;
}

bool LibraryRestore::backUpCurrent_(const BackupProgress& progress)
{
    {
        Database library;
        if (!library.open(m_libraryPath))
            return fail_(tr("The library could not be opened: %1").arg(library.errorString()));
        const int titles = MovieRepository(library).count();
        if (titles == 0) return true;
        if (titles < 0) return fail_(tr("The library could not be opened: %1").arg(QStringLiteral("movies")));
    }

    QDir folder(QDir(m_libraryRoot).filePath(QStringLiteral("backups")));
    if (!folder.mkpath(QStringLiteral(".")))
        return fail_(tr("Cannot create %1").arg(QDir::toNativeSeparators(folder.path())));
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmsszzz"));
    const QString path = folder.absoluteFilePath(QStringLiteral("before-restore-%1.xyzbak").arg(stamp));

    const auto saved = LibraryBackup::create(m_libraryPath, path, progress);
    if (!saved.errorString.isEmpty())
        return fail_(tr("The current library could not be saved first, so nothing was changed. %1")
                         .arg(saved.errorString));
    m_safetyBackupPath = path;
    m_unsavedCovers    = saved.missingCovers;

    // Only files with exactly the name given above; the names sort by date.
    static const QRegularExpression ours(QStringLiteral("^before-restore-\\d{8}-\\d{9}\\.xyzbak$"));
    QStringList files = folder.entryList({QStringLiteral("before-restore-*.xyzbak")}, QDir::Files, QDir::Name);
    files = files.filter(ours);
    while (files.size() > kKeptSafetyBackups) folder.remove(files.takeFirst());
    return true;
}

// Moves the unpacked covers into the library without overwriting anything: a
// name that is taken by a different image gets a suffix, which the unpacked
// database is then adapted to.
bool LibraryRestore::placeCovers_()
{
    const QDir source(m_work->filePath(QStringLiteral("covers")));
    const QDir target(coversDirectory(m_libraryRoot));
    if (!target.mkpath(QStringLiteral(".")))
        return fail_(tr("Cannot create %1").arg(QDir::toNativeSeparators(target.path())));

    QHash<QString, QString> renamed;
    const QStringList files = source.entryList(QDir::Files | QDir::Hidden);
    for (const QString& file : files) {
        const QString from = source.absoluteFilePath(file);
        QString name = file;
        if (QFileInfo::exists(target.filePath(name))) {
            const QByteArray hash = hashOf(from);
            // Drop the suffix of an earlier restore, or names would keep growing.
            static const QRegularExpression suffix(QStringLiteral("-[0-9a-f]{8}$"));
            const QString stem = QFileInfo(file).completeBaseName().remove(suffix);
            const QString ext  = QFileInfo(file).suffix();
            for (int i = 0; QFileInfo::exists(target.filePath(name)) && hashOf(target.filePath(name)) != hash; ++i)
                name = QStringLiteral("%1-%2.%3").arg(stem, QString::fromLatin1(hash.mid(i, 4).toHex()), ext);
        }
        if (name != file) renamed.insert(file, name);
        const QString to = target.absoluteFilePath(name);
        if (QFileInfo::exists(to)) continue;   // the same image is there already
        if (!QFile::rename(from, to)) return fail_(tr("Cannot write %1").arg(QDir::toNativeSeparators(to)));
        m_writtenCovers << QDir::cleanPath(to);
    }
    if (renamed.isEmpty()) return true;

    Database db;
    if (!db.open(m_work->filePath(QStringLiteral("library.db")))) return failDamaged_(db.errorString());
    auto conn = db.handle();
    conn.transaction();
    QSqlQuery front(conn), back(conn);
    front.prepare(QStringLiteral("UPDATE movies SET cover_front_path = ? WHERE cover_front_path = ?"));
    back.prepare(QStringLiteral("UPDATE movies SET cover_back_path = ? WHERE cover_back_path = ?"));
    const QString prefix = QStringLiteral("covers/");
    for (auto it = renamed.cbegin(); it != renamed.cend(); ++it)
        for (QSqlQuery* q : {&front, &back}) {
            q->bindValue(0, prefix + it.value());
            q->bindValue(1, prefix + it.key());
            if (!q->exec()) return failDamaged_(q->lastError().text());
        }
    return conn.commit() || failDamaged_(conn.lastError().text());
}

bool LibraryRestore::replaceContent_()
{
    const auto fail = [this](const QString& detail) {
        return fail_(tr("The library could not be replaced and is unchanged: %1").arg(detail));
    };
    Database db;
    QString error;
    if (!db.open(m_libraryPath)) return fail(db.errorString());
    if (!Migrations::migrateToLatest(db, &error)) return fail(error);
    const QStringList previous = ownCovers(db, m_libraryRoot);

    auto conn = db.handle();
    {
        // Tables are replaced one after the other; references are checked at
        // the end instead. Only outside a transaction, only on this connection.
        QSqlQuery q(conn);
        if (!q.exec(QStringLiteral("PRAGMA foreign_keys = OFF"))) return fail(q.lastError().text());
        q.prepare(QStringLiteral("ATTACH DATABASE ? AS src"));
        q.addBindValue(QDir::toNativeSeparators(m_work->filePath(QStringLiteral("library.db"))));
        if (!q.exec()) return fail(q.lastError().text());
    }
    if (!conn.transaction()) return fail(conn.lastError().text());
    error = copyTables(conn);
    if (error.isEmpty() && !conn.commit()) error = conn.lastError().text();
    if (!error.isEmpty()) {
        conn.rollback();
        return fail(error);
    }
    removeUnusedCovers_(previous, ownCovers(db, m_libraryRoot));
    return true;
}

// Deletes covers only the previous library used, provided they made it into the
// safety backup. Files neither library refers to are not ours to judge.
void LibraryRestore::removeUnusedCovers_(const QStringList& previous, const QStringList& current) const
{
    const auto key = [](const QString& path) { return QFileInfo(path).canonicalFilePath(); };
    QSet<QString> used;
    for (const QString& path : current)
        if (const QString k = key(path); !k.isEmpty()) used.insert(k);
    for (const QString& path : previous) {
        if (m_unsavedCovers.contains(QDir::toNativeSeparators(path))) continue;
        if (const QString k = key(path); !k.isEmpty() && !used.contains(k)) QFile::remove(path);
    }
}

} // namespace xyz

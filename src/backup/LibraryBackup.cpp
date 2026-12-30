#include "LibraryBackup.h"

#include "TarArchive.h"
#include "ZstdStream.h"
#include "db/Database.h"
#include "db/Migrations.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>

#include <algorithm>

namespace xyz {
namespace {

struct Cover {
    QString source;   // absolute path on this computer
    QString name;     // file name inside covers/
    qint64  size = 0;
};

// File names for the archive: as they are where possible, but safe on every
// system the backup may be unpacked on.
class CoverNames {
public:
    QString take(const QString& source)
    {
        static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.-]{0,80}[A-Za-z0-9_]$"));
        static const QRegularExpression unsafeSuffix(QStringLiteral("[^a-z0-9]"));
        const QFileInfo file(source);
        QString name = file.fileName();
        QString suffix = file.suffix().toLower().remove(unsafeSuffix).left(8);
        if (suffix.isEmpty()) suffix = QStringLiteral("jpg");
        while (!safe.match(name).hasMatch() || m_used.contains(name.toLower()))
            name = QStringLiteral("cover-%1.%2").arg(++m_counter).arg(suffix);
        m_used.insert(name.toLower());   // Windows ignores case
        return name;
    }

private:
    QSet<QString> m_used;
    int           m_counter = 0;
};

bool isReadable(const QString& path)
{
    QFile file(path);
    return QFileInfo(path).isFile() && file.open(QIODevice::ReadOnly);
}

// The copy of the library that goes into the backup.
struct Snapshot {
    BackupManifest manifest;
    QList<Cover>   covers;
    QStringList    missing;
    QString        errorString;
};

// Points the cover paths of the copy at the archive's covers/ folder and
// collects the files that belong there.
bool collectCovers(QSqlDatabase conn, const QDir& libraryRoot, Snapshot& snapshot)
{
    struct Row { QString id, front, back; };
    QList<Row> rows;
    QSqlQuery q(conn);
    if (!q.exec(QStringLiteral("SELECT id, cover_front_path, cover_back_path FROM movies ORDER BY id"))) {
        snapshot.errorString = q.lastError().text();
        return false;
    }
    while (q.next()) rows << Row{q.value(0).toString(), q.value(1).toString(), q.value(2).toString()};

    CoverNames names;
    QHash<QString, QString> stored;   // absolute path -> path in the backup
    const auto pathInBackup = [&](const QString& path) -> QString {
        if (path.isEmpty()) return path;
        const QString absolute = QDir::cleanPath(libraryRoot.absoluteFilePath(path));
        if (const auto it = stored.constFind(absolute); it != stored.cend()) return *it;

        QString result;
        if (isReadable(absolute)) {
            const Cover cover{absolute, names.take(absolute), QFileInfo(absolute).size()};
            snapshot.covers << cover;
            snapshot.manifest.unpackedBytes += cover.size;
            result = QStringLiteral("covers/") + cover.name;
        } else {
            snapshot.missing << QDir::toNativeSeparators(absolute);
            // "../Images/x.jpg" would point somewhere else after a restore in
            // another place; the full path at least still says what it was.
            result = path.startsWith(QLatin1String("covers/")) ? path : absolute;
        }
        stored.insert(absolute, result);
        return result;
    };

    if (!conn.transaction()) {
        snapshot.errorString = conn.lastError().text();
        return false;
    }
    q.prepare(QStringLiteral("UPDATE movies SET cover_front_path = ?, cover_back_path = ? WHERE id = ?"));
    for (const Row& row : rows) {
        const QString front = pathInBackup(row.front);
        const QString back  = pathInBackup(row.back);
        if (front == row.front && back == row.back) continue;
        q.bindValue(0, front);
        q.bindValue(1, back);
        q.bindValue(2, row.id);
        if (!q.exec()) {
            snapshot.errorString = q.lastError().text();
            conn.rollback();
            return false;
        }
    }
    if (!conn.commit()) {
        snapshot.errorString = conn.lastError().text();
        return false;
    }
    snapshot.manifest.titles = int(rows.size());
    snapshot.manifest.covers = int(snapshot.covers.size());
    return true;
}

Snapshot takeSnapshot(const QString& libraryPath, const QString& copyPath)
{
    Snapshot snapshot;
    {
        Database library;
        if (!library.open(libraryPath)) {
            snapshot.errorString = library.errorString();
            return snapshot;
        }
        QSqlQuery q(library.handle());
        q.prepare(QStringLiteral("VACUUM INTO ?"));
        q.addBindValue(QDir::toNativeSeparators(copyPath));
        if (!q.exec()) {
            snapshot.errorString = q.lastError().text();
            return snapshot;
        }
    }
    Database copy;
    if (!copy.open(copyPath)) {
        snapshot.errorString = copy.errorString();
        return snapshot;
    }
    snapshot.manifest.schemaVersion = Migrations::currentVersion(copy, &snapshot.errorString);
    snapshot.manifest.appVersion    = QCoreApplication::applicationVersion();
    snapshot.manifest.created       = QDateTime::currentDateTimeUtc();
    if (!collectCovers(copy.handle(), QFileInfo(libraryPath).absoluteDir(), snapshot)) return snapshot;

    // Everything into the one file: no -wal next to it that would be missed.
    {
        QSqlQuery q(copy.handle());
        if (!q.exec(QStringLiteral("PRAGMA journal_mode = DELETE")) || !q.next()
            || q.value(0).toString() != QLatin1String("delete")) {
            snapshot.errorString = QStringLiteral("journal_mode: %1").arg(q.lastError().text());
            return snapshot;
        }
    }
    copy.close();
    snapshot.manifest.unpackedBytes += QFileInfo(copyPath).size();
    return snapshot;
}

QByteArray toJson(const BackupManifest& m)
{
    return QJsonDocument(QJsonObject{
        {QStringLiteral("format"), QStringLiteral("xyz-profiler-backup")},
        {QStringLiteral("formatVersion"), m.formatVersion},
        {QStringLiteral("schemaVersion"), m.schemaVersion},
        {QStringLiteral("appVersion"), m.appVersion},
        {QStringLiteral("created"), m.created.toString(Qt::ISODate)},
        {QStringLiteral("titles"), m.titles},
        {QStringLiteral("covers"), m.covers},
        {QStringLiteral("unpackedBytes"), m.unpackedBytes},
    }).toJson();
}

// Reads the whole file once, which verifies its checksum, and counts entries.
QString verify(const QString& path, int expectedEntries, const TarProgress& progress)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return file.errorString();
    ZstdReader stream(file);
    TarReader  tar(stream);
    TarReader::Entry entry;
    int entries = 0;
    for (;;) {
        switch (tar.next(entry)) {
        case TarReader::Next::Error: return tar.errorString();
        case TarReader::Next::End:
            return entries == expectedEntries ? QString() : QStringLiteral("incomplete");
        case TarReader::Next::Entry: break;
        }
        if (tar.copyTo(nullptr, progress) != TarReader::Copy::Done) return tar.errorString();
        ++entries;
    }
}

} // namespace

LibraryBackup::Result LibraryBackup::create(const QString& libraryPath, const QString& targetPath,
                                            const BackupProgress& progress)
{
    Result result;
    result.path = targetPath;
    const auto fail = [&result](const QString& message) {
        result.errorString = message;
        return result;
    };
    const auto cancel = [&result] {
        result.cancelled = true;
        return result;
    };

    if (!QFileInfo(libraryPath).isFile()) return fail(tr("There is no library to back up."));
    if (progress && !progress(tr("Preparing the backup…"), 0.0)) return cancel();

    const QTemporaryDir work;
    if (!work.isValid()) return fail(tr("Cannot create a temporary folder: %1").arg(work.errorString()));
    const QString copyPath = work.filePath(QStringLiteral("library.db"));
    const Snapshot snapshot = takeSnapshot(libraryPath, copyPath);
    if (!snapshot.errorString.isEmpty())
        return fail(tr("The library could not be read: %1").arg(snapshot.errorString));

    // Normally the file is written next to the target and swapped in at the
    // end. Where no second file may be created (a Flatpak file portal), write
    // to the target itself.
    QSaveFile target(targetPath);
    bool direct = false;
    if (!target.open(QIODevice::WriteOnly)) {
        target.setDirectWriteFallback(true);
        direct = target.open(QIODevice::WriteOnly);
        if (!direct)
            return fail(tr("Cannot write %1: %2").arg(QDir::toNativeSeparators(targetPath), target.errorString()));
    }
    const auto discard = [&] {
        target.cancelWriting();
        target.commit();
        if (direct) QFile::remove(targetPath);
    };

    // Two passes over the same amount of data: writing, then reading back,
    // which is a good deal faster.
    constexpr double kWriteShare = 0.85;
    const double total = double(std::max<qint64>(1, snapshot.manifest.unpackedBytes));
    qint64 done = 0;
    bool   stopped = false;
    const TarProgress written = [&](qint64 bytes) {
        done += bytes;
        stopped = progress && !progress(tr("Writing the backup…"), kWriteShare * std::min(1.0, double(done) / total));
        return !stopped;
    };

    ZstdWriter stream(target);
    TarWriter  tar(stream);
    QString    sourceError;
    const auto addFile = [&](const QString& name, const QString& path, qint64 size) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            sourceError = QStringLiteral("%1: %2").arg(QDir::toNativeSeparators(path), file.errorString());
            return false;
        }
        return tar.add(name, file, size, written);
    };

    bool ok = tar.add(QStringLiteral("manifest.json"), toJson(snapshot.manifest))
           && addFile(QStringLiteral("library.db"), copyPath, QFileInfo(copyPath).size());
    for (const Cover& cover : snapshot.covers) {
        if (!ok) break;
        ok = addFile(QStringLiteral("covers/") + cover.name, cover.source, cover.size);
    }
    ok = ok && tar.finish();
    if (!ok) {
        const QString reason = sourceError.isEmpty() ? tar.errorString() : sourceError;
        discard();
        return stopped ? cancel() : fail(tr("The backup could not be written: %1").arg(reason));
    }
    if (!target.commit()) {
        const QString reason = target.errorString();
        if (direct) QFile::remove(targetPath);
        return fail(tr("The backup could not be written: %1").arg(reason));
    }

    // Too late to cancel: the file is in place.
    done = 0;
    const QString damage = verify(targetPath, int(snapshot.covers.size()) + 2, [&](qint64 bytes) {
        done += bytes;
        if (progress)
            progress(tr("Checking the backup…"),
                     kWriteShare + (1.0 - kWriteShare) * std::min(1.0, double(done) / total));
        return true;
    });
    if (!damage.isEmpty())
        return fail(tr("The backup was written, but reading it back failed (%1). Do not rely on this file: %2")
                        .arg(damage, QDir::toNativeSeparators(targetPath)));

    result.titles        = snapshot.manifest.titles;
    result.covers        = snapshot.manifest.covers;
    result.missingCovers = snapshot.missing;
    result.bytes         = QFileInfo(targetPath).size();
    return result;
}

} // namespace xyz

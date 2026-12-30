#include "backup/LibraryBackup.h"
#include "backup/LibraryRestore.h"
#include "backup/TarArchive.h"
#include "backup/ZstdStream.h"
#include "db/Database.h"
#include "db/Migrations.h"
#include "db/MovieRepository.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

using namespace xyz;

namespace {

QByteArray contents(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

// A library in a folder of its own.
struct Library {
    QTemporaryDir dir;

    QString root() const { return dir.path(); }
    QString path() const { return dir.filePath(QStringLiteral("library.db")); }
    QString cover(const QString& name) const { return dir.filePath(QStringLiteral("covers/") + name); }
    QStringList coverFiles() const
    {
        return QDir(dir.filePath(QStringLiteral("covers"))).entryList(QDir::Files, QDir::Name);
    }
    QStringList safetyBackups() const
    {
        return QDir(dir.filePath(QStringLiteral("backups"))).entryList(QDir::Files, QDir::Name);
    }

    bool create()
    {
        Database db;
        return db.open(path()) && Migrations::migrateToLatest(db);
    }
    bool add(const Movie& movie)
    {
        Database db;
        MovieRepository repo(db);
        repo.setLibraryRoot(root());
        return db.open(path()) && repo.insert(movie);
    }
    QList<Movie> movies() const
    {
        Database db;
        MovieRepository repo(db);
        repo.setLibraryRoot(root());
        return db.open(path()) ? repo.getAll() : QList<Movie>();
    }
    Movie movie(const QString& id) const
    {
        Database db;
        MovieRepository repo(db);
        repo.setLibraryRoot(root());
        return db.open(path()) ? repo.getById(id).value_or(Movie()) : Movie();
    }
    int hits(const QString& query) const
    {
        Database db;
        MovieRepository repo(db);
        return db.open(path()) ? int(repo.search(query).size()) : -1;
    }
    QString exec(const QString& sql) const
    {
        Database db;
        if (!db.open(path())) return db.errorString();
        QSqlQuery q(db.handle());
        return q.exec(sql) ? QString() : q.lastError().text();
    }
    // Every row of every table as text, to compare whole libraries.
    QStringList dump() const
    {
        QStringList out;
        Database db;
        if (!db.open(path())) return {db.errorString()};
        QSqlQuery q(db.handle());
        q.exec(QStringLiteral("SELECT name FROM sqlite_master WHERE type = 'table' "
                              "AND name NOT GLOB 'movies_fts_*' ORDER BY name"));
        QStringList tables;
        while (q.next()) tables << q.value(0).toString();
        for (const QString& table : tables) {
            QStringList rows;
            q.exec(QStringLiteral("SELECT * FROM %1").arg(table));
            while (q.next()) {
                QStringList row{table};
                for (int i = 0; q.value(i).isValid(); ++i) row << q.value(i).toString();
                rows << row.join(u'|');
            }
            rows.sort();
            out << rows;
        }
        return out;
    }
};

Movie movie(const QString& id, const QString& title)
{
    Movie m;
    m.id    = id;
    m.title = title;
    return m;
}

Movie fullMovie(const Library& library)
{
    Movie m = movie(QStringLiteral("5051890.5"), QStringLiteral("Größe & \"Zeit\""));
    m.tmdbId    = 603;
    m.overview  = QStringLiteral("Overview with\nlines");
    m.format    = QStringLiteral("UHD");
    m.genres    = {QStringLiteral("Drama"), QStringLiteral("Sci-Fi")};
    m.studios   = {QStringLiteral("Metro-Goldwyn-Mayer, Inc.")};
    Person actor;
    actor.firstName = QStringLiteral("Keanu");
    actor.lastName  = QStringLiteral("Reeves");
    m.actors    = {actor};
    Disc disc;
    disc.labelSideA = QStringLiteral("DISC_A");
    m.discs     = {disc, Disc()};
    m.coverFrontPath = library.cover(QStringLiteral("5051890.5f.jpg"));
    m.coverBackPath  = library.cover(QStringLiteral("5051890.5b.jpg"));
    return m;
}

using Files = QList<std::pair<QString, QByteArray>>;

Files unpack(const QString& path)
{
    Files files;
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) return {};
    ZstdReader stream(in);
    TarReader  tar(stream);
    TarReader::Entry entry;
    while (tar.next(entry) == TarReader::Next::Entry) {
        QByteArray content;
        if (!tar.readAll(content, 1 << 30)) return {};
        files.append({entry.name, content});
    }
    return tar.errorString().isEmpty() ? files : Files();
}

bool pack(const QString& path, const Files& files)
{
    QFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return false;
    ZstdWriter stream(out);
    TarWriter  tar(stream);
    for (const auto& [name, content] : files)
        if (!tar.add(name, content)) return false;
    return tar.finish();
}

} // namespace

class TestLibraryBackup : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QCoreApplication::setApplicationVersion(QStringLiteral("9.8.7")); }

    void init()
    {
        m_source = std::make_unique<Library>();
        m_target = std::make_unique<Library>();
        m_files  = std::make_unique<QTemporaryDir>();
        m_backup = m_files->filePath(QStringLiteral("test.xyzbak"));
        QVERIFY(m_source->create());
        QVERIFY(m_target->create());
        QVERIFY(writeFile(m_source->cover(QStringLiteral("5051890.5f.jpg")), "front"));
        QVERIFY(writeFile(m_source->cover(QStringLiteral("5051890.5b.jpg")), "back"));
        QVERIFY(m_source->add(fullMovie(*m_source)));
        QVERIFY(m_source->add(movie(QStringLiteral("manual:1"), QStringLiteral("No cover"))));
    }

    void restoresIntoAnEmptyLibrary()
    {
        const auto r = LibraryBackup::create(m_source->path(), m_backup);
        QVERIFY2(r.errorString.isEmpty(), qPrintable(r.errorString));
        QCOMPARE(r.titles, 2);
        QCOMPARE(r.covers, 2);
        QCOMPARE(r.bytes, QFileInfo(m_backup).size());
        QVERIFY(r.missingCovers.isEmpty());

        LibraryRestore restore(m_target->path());
        QVERIFY2(restore.prepare(m_backup), qPrintable(restore.errorString()));
        QCOMPARE(restore.manifest().titles, 2);
        QCOMPARE(restore.manifest().covers, 2);
        QCOMPARE(restore.manifest().appVersion, QStringLiteral("9.8.7"));
        QVERIFY(qAbs(restore.manifest().created.secsTo(QDateTime::currentDateTimeUtc())) < 60);
        QVERIFY(m_target->movies().isEmpty());   // nothing happened yet

        QVERIFY2(restore.apply(), qPrintable(restore.errorString()));
        QCOMPARE(m_target->dump(), m_source->dump());
        QCOMPARE(m_target->hits(QStringLiteral("Reeves")), 1);
        const Movie m = m_target->movie(QStringLiteral("5051890.5"));
        QCOMPARE(m.coverFrontPath, m_target->cover(QStringLiteral("5051890.5f.jpg")));
        QCOMPARE(contents(m.coverFrontPath), QByteArray("front"));
        QCOMPARE(contents(m.coverBackPath), QByteArray("back"));
        QCOMPARE(m.discs.size(), 2);
        QCOMPARE(restore.writtenCovers().size(), 2);
        QVERIFY(restore.safetyBackupPath().isEmpty());
        QVERIFY(noWorkFolder(*m_target));
    }

    void contentIsAnOrdinaryArchive()
    {
        QVERIFY(LibraryBackup::create(m_source->path(), m_backup).errorString.isEmpty());
        const Files files = unpack(m_backup);
        QStringList names;
        for (const auto& [name, content] : files) names << name;
        QCOMPARE(QJsonDocument::fromJson(files[0].second).object().value(QStringLiteral("formatVersion")).toInt(), 1);
        QCOMPARE(names, QStringList({QStringLiteral("manifest.json"), QStringLiteral("library.db"),
                                     QStringLiteral("covers/5051890.5f.jpg"), QStringLiteral("covers/5051890.5b.jpg")}));
        QVERIFY(files[1].second.startsWith("SQLite format 3"));
    }

    void replacesTheLibraryAndSavesItFirst()
    {
        QVERIFY(LibraryBackup::create(m_source->path(), m_backup).errorString.isEmpty());
        // The library went on: a changed title with another cover under the
        // same name, a new title, and a file it knows nothing about.
        Movie changed = fullMovie(*m_target);
        changed.title = QStringLiteral("Changed");
        QVERIFY(writeFile(changed.coverFrontPath, "other front"));
        QVERIFY(writeFile(changed.coverBackPath, "back"));
        Movie added = movie(QStringLiteral("2.5"), QStringLiteral("Added later"));
        added.coverFrontPath = m_target->cover(QStringLiteral("2.5f.jpg"));
        QVERIFY(writeFile(added.coverFrontPath, "later"));
        QVERIFY(writeFile(m_target->cover(QStringLiteral("stray.jpg")), "stray"));
        QVERIFY(m_target->add(changed));
        QVERIFY(m_target->add(added));
        const QStringList before = m_target->dump();

        LibraryRestore restore(m_target->path());
        QVERIFY(restore.prepare(m_backup) && restore.apply());
        QCOMPARE(m_target->movies().size(), 2);
        QCOMPARE(m_target->hits(QStringLiteral("later")), 0);
        const Movie m = m_target->movie(changed.id);
        QCOMPARE(m.title, fullMovie(*m_source).title);
        QCOMPARE(contents(m.coverFrontPath), QByteArray("front"));
        QCOMPARE(contents(m.coverBackPath), QByteArray("back"));
        // One new file, one that was the same anyway, one that is not ours.
        QCOMPARE(restore.writtenCovers(), QStringList{QDir::cleanPath(m.coverFrontPath)});
        QCOMPARE(m_target->coverFiles().size(), 3);
        QVERIFY(m_target->coverFiles().contains(QStringLiteral("stray.jpg")));
        QVERIFY(m_target->coverFiles().contains(QStringLiteral("5051890.5b.jpg")));

        // And back again with the copy made on the way.
        QCOMPARE(m_target->safetyBackups().size(), 1);
        LibraryRestore undo(m_target->path());
        QVERIFY(undo.prepare(restore.safetyBackupPath()) && undo.apply());
        QCOMPARE(m_target->movies().size(), 2);
        QCOMPARE(m_target->movie(changed.id).title, QStringLiteral("Changed"));
        QCOMPARE(contents(m_target->movie(changed.id).coverFrontPath), QByteArray("other front"));
        QCOMPARE(contents(m_target->movie(added.id).coverFrontPath), QByteArray("later"));
        QCOMPARE(m_target->dump(), before);   // the names are free again, too
    }

    void coversFromElsewhereMoveIntoTheLibrary()
    {
        // Referenced in place, as the XML import does it. The file name exists
        // in covers/ as well, with another image.
        const QString images = m_files->filePath(QStringLiteral("Images"));
        Movie m = movie(QStringLiteral("3.5"), QStringLiteral("From DP4"));
        m.coverFrontPath = images + QStringLiteral("/5051890.5f.jpg");
        m.coverBackPath  = images + QStringLiteral("/Rück seite.JPG");
        QVERIFY(writeFile(m.coverFrontPath, "scan front"));
        QVERIFY(writeFile(m.coverBackPath, "scan back"));
        QVERIFY(m_source->add(m));

        const auto r = LibraryBackup::create(m_source->path(), m_backup);
        QVERIFY2(r.errorString.isEmpty(), qPrintable(r.errorString));
        QCOMPARE(r.covers, 4);
        QCOMPARE(QDir::cleanPath(m_source->movie(m.id).coverFrontPath), m.coverFrontPath);   // source unchanged

        LibraryRestore restore(m_target->path());
        QVERIFY(restore.prepare(m_backup) && restore.apply());
        const Movie restored = m_target->movie(m.id);
        QCOMPARE(QFileInfo(restored.coverFrontPath).absolutePath(), QFileInfo(m_target->cover(QString())).absolutePath());
        QCOMPARE(contents(restored.coverFrontPath), QByteArray("scan front"));
        QCOMPARE(contents(restored.coverBackPath), QByteArray("scan back"));
        QCOMPARE(contents(m_target->movie(QStringLiteral("5051890.5")).coverFrontPath), QByteArray("front"));
        QCOMPARE(m_target->coverFiles().size(), 4);
    }

    void missingCoversAreReported()
    {
        QVERIFY(QFile::remove(m_source->cover(QStringLiteral("5051890.5b.jpg"))));
        const auto r = LibraryBackup::create(m_source->path(), m_backup);
        QVERIFY2(r.errorString.isEmpty(), qPrintable(r.errorString));
        QCOMPARE(r.covers, 1);
        QCOMPARE(r.missingCovers, QStringList{QDir::toNativeSeparators(
                                      QDir::cleanPath(m_source->cover(QStringLiteral("5051890.5b.jpg"))))});
        LibraryRestore restore(m_target->path());
        QVERIFY(restore.prepare(m_backup) && restore.apply());
        QCOMPARE(m_target->movies().size(), 2);
    }

    void olderSchemaIsUpgraded()
    {
        QVERIFY(LibraryBackup::create(m_source->path(), m_backup).errorString.isEmpty());
        // Version 4 differs from 5 in content only.
        Files files = unpack(m_backup);
        const QString old = m_files->filePath(QStringLiteral("old.db"));
        QVERIFY(writeFile(old, files[1].second));
        {
            Database db;
            QVERIFY(db.open(old));
            QSqlQuery q(db.handle());
            QVERIFY(q.exec(QStringLiteral("UPDATE movies SET format = 'BluRay' WHERE tmdb_id = 603")));
            QVERIFY(q.exec(QStringLiteral("DELETE FROM movie_media_types")));
            QVERIFY(q.exec(QStringLiteral("INSERT INTO movie_media_types VALUES ('5051890.5', 0, 'BluRay'), ('5051890.5', 1, 'UHD')")));
            QVERIFY(q.exec(QStringLiteral("UPDATE schema_version SET version = 4")));
            QVERIFY(q.exec(QStringLiteral("PRAGMA journal_mode = DELETE")));
        }
        files[1].second = contents(old);
        QVERIFY(pack(m_backup, files));
        LibraryRestore restore(m_target->path());
        QVERIFY2(restore.prepare(m_backup) && restore.apply(), qPrintable(restore.errorString()));
        QCOMPARE(m_target->movie(QStringLiteral("5051890.5")).format, QStringLiteral("UHD"));
    }

    void refusesBadBackups_data()
    {
        QTest::addColumn<QString>("damage");
        for (const char* name : {"newer format", "no format version", "newer schema", "newer database", "other archive", "extra path",
                                 "backslash path", "cover missing", "cover twice", "no database", "broken database",
                                 "titles missing", "truncated", "not zstd", "no file"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }
    void refusesBadBackups()
    {
        QFETCH(QString, damage);
        QVERIFY(m_target->add(movie(QStringLiteral("9"), QStringLiteral("Keep me"))));
        const QStringList before = m_target->dump();
        QVERIFY(LibraryBackup::create(m_source->path(), m_backup).errorString.isEmpty());
        Files files = unpack(m_backup);
        const auto manifest = [&](const QString& key, const QJsonValue& value) {
            QJsonObject o = QJsonDocument::fromJson(files[0].second).object();
            o.insert(key, value);
            files[0].second = QJsonDocument(o).toJson();
        };

        QString expected = QStringLiteral("damaged");
        if (damage == QLatin1String("newer format")) {
            manifest(QStringLiteral("formatVersion"), 2);
            expected = QStringLiteral("newer version");
        } else if (damage == QLatin1String("no format version")) {
            manifest(QStringLiteral("formatVersion"), QJsonValue());
        } else if (damage == QLatin1String("newer schema")) {
            manifest(QStringLiteral("schemaVersion"), Migrations::latestVersion() + 1);
            expected = QStringLiteral("newer version");
        } else if (damage == QLatin1String("newer database")) {
            QVERIFY(m_source->exec(QStringLiteral("UPDATE schema_version SET version = 99")).isEmpty());
            QVERIFY(LibraryBackup::create(m_source->path(), m_backup).errorString.isEmpty());
            files = unpack(m_backup);
            manifest(QStringLiteral("schemaVersion"), Migrations::latestVersion());
        } else if (damage == QLatin1String("other archive")) {
            files.removeFirst();
            expected = QStringLiteral("not an XYZ-Profiler backup");
        } else if (damage == QLatin1String("extra path")) {
            files.append({QStringLiteral("covers/../../evil.jpg"), "x"});
        } else if (damage == QLatin1String("backslash path")) {
            files.append({QStringLiteral("covers/..\\..\\evil.jpg"), "x"});
        } else if (damage == QLatin1String("cover missing")) {
            files.removeLast();
        } else if (damage == QLatin1String("cover twice")) {
            files.append(files.last());
        } else if (damage == QLatin1String("no database")) {
            files.removeAt(1);
        } else if (damage == QLatin1String("broken database")) {
            files[1].second = QByteArray(files[1].second.size(), 'x');
        } else if (damage == QLatin1String("titles missing")) {
            manifest(QStringLiteral("titles"), 3);
        }
        QVERIFY(pack(m_backup, files));
        if (damage == QLatin1String("truncated")) {
            QVERIFY(QFile::resize(m_backup, QFileInfo(m_backup).size() - 1));
        } else if (damage == QLatin1String("not zstd")) {
            QVERIFY(writeFile(m_backup, "PK\x03\x04"));
            expected = QStringLiteral("not an XYZ-Profiler backup");
        } else if (damage == QLatin1String("no file")) {
            QVERIFY(QFile::remove(m_backup));
            expected = QStringLiteral("Cannot read");
        }

        LibraryRestore restore(m_target->path());
        QVERIFY(!restore.prepare(m_backup));
        QVERIFY2(restore.errorString().contains(expected), qPrintable(restore.errorString()));
        QVERIFY(!restore.apply());
        QCOMPARE(m_target->dump(), before);
        QVERIFY(noWorkFolder(*m_target));
        QVERIFY(!QFileInfo::exists(QFileInfo(m_target->root()).absolutePath() + QStringLiteral("/evil.jpg")));
    }

    void failureWhileReplacingChangesNothing()
    {
        QVERIFY(LibraryBackup::create(m_source->path(), m_backup).errorString.isEmpty());
        Movie mine = fullMovie(*m_target);
        mine.title = QStringLiteral("Mine");
        QVERIFY(writeFile(mine.coverFrontPath, "my front"));
        QVERIFY(writeFile(mine.coverBackPath, "my back"));
        QVERIFY(m_target->add(mine));
        // Fails after movies and several other tables were replaced.
        const QString error = m_target->exec(QStringLiteral(
            "CREATE TRIGGER fail BEFORE INSERT ON movie_studios BEGIN SELECT RAISE(ABORT, 'forced'); END"));
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const QStringList before = m_target->dump();
        const QStringList covers = m_target->coverFiles();

        LibraryRestore restore(m_target->path());
        QVERIFY(restore.prepare(m_backup));
        QVERIFY(!restore.apply());
        QVERIFY2(restore.errorString().contains(QStringLiteral("forced")), qPrintable(restore.errorString()));
        QCOMPARE(m_target->dump(), before);
        QCOMPARE(m_target->coverFiles(), covers);
        QCOMPARE(contents(mine.coverFrontPath), QByteArray("my front"));
        QCOMPARE(m_target->hits(QStringLiteral("Reeves")), 1);
        QVERIFY(restore.writtenCovers().isEmpty());
        QVERIFY(noWorkFolder(*m_target));
    }

    void noRestoreWithoutSafetyBackup()
    {
        QVERIFY(LibraryBackup::create(m_source->path(), m_backup).errorString.isEmpty());
        QVERIFY(m_target->add(movie(QStringLiteral("9"), QStringLiteral("Keep me"))));
        QVERIFY(writeFile(m_target->dir.filePath(QStringLiteral("backups")), "a file, not a folder"));
        const QStringList before = m_target->dump();
        LibraryRestore restore(m_target->path());
        QVERIFY(restore.prepare(m_backup));
        QVERIFY(!restore.apply());
        QCOMPARE(m_target->dump(), before);
    }

    void keepsThreeSafetyBackups()
    {
        QVERIFY(LibraryBackup::create(m_source->path(), m_backup).errorString.isEmpty());
        QVERIFY(m_target->add(movie(QStringLiteral("9"), QStringLiteral("Mine"))));
        const QString own = m_target->dir.filePath(QStringLiteral("backups/before-restore-mine.xyzbak"));
        QVERIFY(writeFile(own, "named by the user"));
        QString last;
        for (int i = 0; i < 5; ++i) {
            QTest::qWait(2);   // the names have milliseconds
            LibraryRestore restore(m_target->path());
            QVERIFY(restore.prepare(m_backup) && restore.apply());
            last = restore.safetyBackupPath();
        }
        QCOMPARE(m_target->safetyBackups().size(), 4);
        QVERIFY(QFileInfo::exists(own));
        QVERIFY(QFileInfo::exists(last));
    }

    void cancellingLeavesFilesAlone()
    {
        QVERIFY(writeFile(m_backup, "an earlier backup"));
        const auto stopLate = [](const QString&, double fraction) { return fraction < 0.5; };
        const auto r = LibraryBackup::create(m_source->path(), m_backup, stopLate);
        QVERIFY(r.cancelled);
        QVERIFY(r.errorString.isEmpty());
        QCOMPARE(contents(m_backup), QByteArray("an earlier backup"));
        QCOMPARE(QDir(m_files->path()).entryList(QDir::Files).size(), 1);

        QVERIFY(LibraryBackup::create(m_source->path(), m_backup).errorString.isEmpty());
        LibraryRestore restore(m_target->path());
        QVERIFY(!restore.prepare(m_backup, stopLate));
        QVERIFY(restore.cancelled());
        QVERIFY(restore.errorString().isEmpty());
        QVERIFY(noWorkFolder(*m_target));
    }

    void progressOnlyGrows()
    {
        double last = 0;
        const BackupProgress check = [&](const QString& stage, double fraction) {
            if (stage.isEmpty() || fraction < last || fraction > 1.0) qFatal("progress went wrong");
            last = fraction;
            return true;
        };
        QVERIFY(LibraryBackup::create(m_source->path(), m_backup, check).errorString.isEmpty());
        QCOMPARE(last, 1.0);
        LibraryRestore restore(m_source->path());
        last = 0;
        QVERIFY(restore.prepare(m_backup, check));
        last = 0;
        QVERIFY(restore.apply(check));
        QCOMPARE(last, 1.0);
    }

    // The app keeps its connection open the whole time.
    void worksWhileTheLibraryIsOpen()
    {
        QVERIFY(LibraryBackup::create(m_source->path(), m_backup).errorString.isEmpty());
        Database db;
        QVERIFY(db.open(m_target->path()));
        MovieRepository repo(db);
        QVERIFY(repo.insert(movie(QStringLiteral("9"), QStringLiteral("Uncheckpointed"))));
        LibraryRestore restore(m_target->path());
        QVERIFY2(restore.prepare(m_backup) && restore.apply(), qPrintable(restore.errorString()));
        QCOMPARE(repo.count(), 2);
        QVERIFY(repo.getById(QStringLiteral("5051890.5")).has_value());
        QCOMPARE(repo.search(QStringLiteral("Reeves")).size(), 1);

        LibraryRestore undo(m_target->path());
        QVERIFY(undo.prepare(restore.safetyBackupPath()) && undo.apply());
        QCOMPARE(repo.count(), 1);
    }

private:
    static bool noWorkFolder(const Library& library)
    {
        return QDir(library.root()).entryList({QStringLiteral("xyzbak-restore-*")}, QDir::Dirs).isEmpty();
    }

    std::unique_ptr<Library>       m_source;
    std::unique_ptr<Library>       m_target;
    std::unique_ptr<QTemporaryDir> m_files;
    QString                        m_backup;
};

QTEST_GUILESS_MAIN(TestLibraryBackup)
#include "test_library_backup.moc"

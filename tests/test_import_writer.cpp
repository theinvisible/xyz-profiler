#include "db/CoverFile.h"
#include "db/Database.h"
#include "db/ImportWriter.h"
#include "db/Migrations.h"
#include "db/MovieRepository.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace xyz;

namespace {

Movie movie(const QString& id, const QString& title)
{
    Movie m;
    m.id    = id;
    m.title = title;
    return m;
}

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

} // namespace

class TestImportWriter : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        m_db  = std::make_unique<Database>();
        QVERIFY(m_db->open(m_dir->filePath(QStringLiteral("library.db"))));
        QVERIFY(Migrations::migrateToLatest(*m_db));
        m_repo = std::make_unique<MovieRepository>(*m_db);
        m_repo->setLibraryRoot(m_dir->path());
    }
    void cleanup() { m_repo.reset(); m_db.reset(); m_dir.reset(); }

    void storesEmbeddedCovers()
    {
        const auto r = write({movie(QStringLiteral("1.5"), QStringLiteral("One"))},
                             {{QStringLiteral("1.5"), {"front", "back"}}});
        QVERIFY2(r.errorString.isEmpty(), qPrintable(r.errorString));
        const Movie m = *m_repo->getById(QStringLiteral("1.5"));
        QCOMPARE(m.coverFrontPath, coverFilePath(m_dir->path(), m.id, u'f', QStringLiteral("jpg")));
        QCOMPARE(contents(m.coverFrontPath), QByteArray("front"));
        QCOMPARE(contents(m.coverBackPath), QByteArray("back"));
        QVERIFY(r.replacedCovers.isEmpty());
    }

    void reimportKeepsTmdbLinkAndOwnCovers()
    {
        Movie linked = movie(QStringLiteral("1.5"), QStringLiteral("Old title"));
        linked.tmdbId         = 603;
        linked.coverFrontPath = coverFilePath(m_dir->path(), linked.id, u'f', QStringLiteral("jpg"));
        QVERIFY(writeFile(linked.coverFrontPath, "tmdb poster"));
        QVERIFY(m_repo->insert(linked));

        const auto r = write({movie(QStringLiteral("1.5"), QStringLiteral("New title"))},
                             {{QStringLiteral("1.5"), {"scan front", "scan back"}}});
        QCOMPARE(r.imported, 1);
        const Movie m = *m_repo->getById(QStringLiteral("1.5"));
        QCOMPARE(m.title, QStringLiteral("New title"));
        QCOMPARE(m.tmdbId, 603);
        QCOMPARE(contents(m.coverFrontPath), QByteArray("tmdb poster"));
        QCOMPARE(contents(m.coverBackPath), QByteArray("scan back"));   // had none
    }

    // The same protection for the XML route, where covers are file paths.
    void ownCoverWinsOverReferencedFile()
    {
        Movie existing = movie(QStringLiteral("1.5"), QStringLiteral("One"));
        existing.coverFrontPath = coverFilePath(m_dir->path(), existing.id, u'f', QStringLiteral("png"));
        QVERIFY(writeFile(existing.coverFrontPath, "mine"));
        QVERIFY(m_repo->insert(existing));

        Movie incoming = movie(QStringLiteral("1.5"), QStringLiteral("One"));
        incoming.coverFrontPath = m_dir->filePath(QStringLiteral("Images/1.5f.jpg"));
        incoming.coverBackPath  = m_dir->filePath(QStringLiteral("Images/1.5b.jpg"));
        write({incoming}, {});
        const Movie m = *m_repo->getById(QStringLiteral("1.5"));
        QCOMPARE(m.coverFrontPath, existing.coverFrontPath);
        QCOMPARE(m.coverBackPath, incoming.coverBackPath);
    }

    void missingOwnCoverIsReplaced()
    {
        Movie existing = movie(QStringLiteral("1.5"), QStringLiteral("One"));
        existing.coverFrontPath = coverFilePath(m_dir->path(), existing.id, u'f', QStringLiteral("png"));
        QVERIFY(m_repo->insert(existing));      // path recorded, file gone
        write({movie(QStringLiteral("1.5"), QStringLiteral("One"))},
              {{QStringLiteral("1.5"), {"scan", {}}}});
        QCOMPARE(contents(m_repo->getById(QStringLiteral("1.5"))->coverFrontPath), QByteArray("scan"));
    }

    void leavesOtherTitlesAlone()
    {
        QVERIFY(m_repo->insert(movie(QStringLiteral("manual:x"), QStringLiteral("Mine"))));
        write({movie(QStringLiteral("1.5"), QStringLiteral("One"))}, {});
        QCOMPARE(m_repo->count(), 2);
    }

    void abortWritesNothing()
    {
        const auto r = ImportWriter(*m_db, m_dir->path()).write(
            {movie(QStringLiteral("1.5"), QStringLiteral("One")),
             movie(QStringLiteral("2.5"), QStringLiteral("Two"))}, {},
            [](int done) { return done < 2; });
        QVERIFY(!r.errorString.isEmpty());
        QCOMPARE(r.imported, 0);
        QCOMPARE(m_repo->count(), 0);
    }

private:
    ImportWriter::Outcome write(const QList<Movie>& movies, const QHash<QString, EmbeddedCover>& covers)
    {
        return ImportWriter(*m_db, m_dir->path()).write(movies, covers);
    }

    std::unique_ptr<QTemporaryDir>   m_dir;
    std::unique_ptr<Database>        m_db;
    std::unique_ptr<MovieRepository> m_repo;
};

QTEST_GUILESS_MAIN(TestImportWriter)
#include "test_import_writer.moc"

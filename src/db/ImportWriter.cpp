#include "ImportWriter.h"

#include "CoverFile.h"
#include "Database.h"
#include "MovieRepository.h"

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlError>

namespace xyz {

ImportWriter::ImportWriter(Database& db, QString libraryRoot)
    : m_db(db), m_libraryRoot(std::move(libraryRoot))
{}

bool ImportWriter::isOwnCover_(const QString& path) const
{
    if (path.isEmpty() || m_libraryRoot.isEmpty()) return false;
    const QFileInfo file(path);
    return file.isFile()
        && QDir(file.absolutePath()) == QDir(QDir(coversDirectory(m_libraryRoot)).absolutePath());
}

bool ImportWriter::resolveCover_(const Movie& movie, QChar side, const QString& existingPath,
                                 const QByteArray& embedded, QString& path,
                                 Outcome& outcome) const
{
    if (isOwnCover_(existingPath)) {
        path = existingPath;
        return true;
    }
    if (embedded.isEmpty() || m_libraryRoot.isEmpty()) return true;

    const QString dest = coverFilePath(m_libraryRoot, movie.id, side, QStringLiteral("jpg"));
    const bool replaces = QFileInfo::exists(dest);
    QSaveFile file(dest);
    if (!file.open(QIODevice::WriteOnly) || file.write(embedded) != embedded.size()
        || !file.commit()) {
        outcome.errorString = QStringLiteral("Cannot write %1: %2").arg(dest, file.errorString());
        return false;
    }
    if (replaces) outcome.replacedCovers << dest;
    path = dest;
    return true;
}

ImportWriter::Outcome ImportWriter::write(QList<Movie> movies,
                                          const QHash<QString, EmbeddedCover>& covers,
                                          const Progress& progress)
{
    Outcome outcome;
    const auto fail = [&outcome](const QString& message) {
        outcome.imported = 0;
        outcome.errorString = message;
        return outcome;
    };

    MovieRepository repo(m_db);
    repo.setLibraryRoot(m_libraryRoot);
    const auto existing = repo.localData();

    if (!covers.isEmpty() && !m_libraryRoot.isEmpty()
        && !QDir().mkpath(coversDirectory(m_libraryRoot)))
        return fail(QStringLiteral("Cannot create %1").arg(coversDirectory(m_libraryRoot)));

    auto conn = m_db.handle();
    if (!conn.transaction())
        return fail(QStringLiteral("BEGIN failed: %1").arg(conn.lastError().text()));

    for (Movie& movie : movies) {
        const auto local = existing.value(movie.id);
        const auto cover = covers.value(movie.id);
        if (movie.tmdbId == 0) movie.tmdbId = local.tmdbId;
        if (!resolveCover_(movie, u'f', local.coverFrontPath, cover.front,
                           movie.coverFrontPath, outcome)
            || !resolveCover_(movie, u'b', local.coverBackPath, cover.back,
                              movie.coverBackPath, outcome)) {
            conn.rollback();
            return fail(outcome.errorString);
        }
        if (!repo.insert(movie)) {
            conn.rollback();
            return fail(repo.lastError());
        }
        ++outcome.imported;
        if (progress && !progress(outcome.imported)) {
            conn.rollback();
            return fail(QStringLiteral("Import cancelled"));
        }
    }
    if (!conn.commit())
        return fail(QStringLiteral("COMMIT failed: %1").arg(conn.lastError().text()));
    return outcome;
}

} // namespace xyz

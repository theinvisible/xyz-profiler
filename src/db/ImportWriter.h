#pragma once

#include "domain/EmbeddedCover.h"
#include "domain/Movie.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

namespace xyz {

class Database;

// Writes the result of an importer into the library, in one transaction.
//
// Titles that already exist are replaced by the imported version, except for
// what only this app knows and a re-import must not destroy: the TMDb link and
// covers stored in the library itself (TMDb posters, user-picked images).
class ImportWriter {
public:
    struct Outcome {
        int         imported = 0;
        QStringList replacedCovers;   // existing files that got new content
        QString     errorString;      // empty = success, else nothing was written
    };
    // Called after each title with the number done; return false to abort.
    using Progress = std::function<bool(int done)>;

    // Embedded covers need a library root to be stored in; without one they
    // are ignored.
    ImportWriter(Database& db, QString libraryRoot);

    Outcome write(QList<Movie> movies, const QHash<QString, EmbeddedCover>& covers = {},
                  const Progress& progress = {});

private:
    bool isOwnCover_(const QString& path) const;
    // Decides on the cover of one side and stores the embedded image if that
    // is the one to use. Returns false on a write error.
    bool resolveCover_(const Movie& movie, QChar side, const QString& existingPath,
                       const QByteArray& embedded, QString& path, Outcome& outcome) const;

    Database& m_db;
    QString   m_libraryRoot;
};

} // namespace xyz

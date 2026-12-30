#pragma once

#include "backup/BackupFormat.h"

#include <QCoreApplication>
#include <QString>
#include <QStringList>

namespace xyz {

// Writes a library with all its covers into one file. Works on a consistent
// copy, so the library may stay open meanwhile.
class LibraryBackup {
    Q_DECLARE_TR_FUNCTIONS(xyz::LibraryBackup)

public:
    struct Result {
        QString     path;
        int         titles = 0;
        int         covers = 0;
        qint64      bytes  = 0;       // size of the file
        QStringList missingCovers;    // recorded in the library, but not readable
        bool        cancelled = false;
        QString     errorString;      // empty = success (unless cancelled)
    };

    // An existing file at `targetPath` is only replaced once the new one is
    // complete. The result is read back and checked before success is reported.
    static Result create(const QString& libraryPath, const QString& targetPath,
                         const BackupProgress& progress = {});
};

} // namespace xyz

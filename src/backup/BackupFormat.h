#pragma once

#include <QDateTime>
#include <QString>
#include <functional>

namespace xyz {

// A backup (*.xyzbak) is a tar archive in one zstd frame with a checksum:
//
//   manifest.json      always first, see BackupManifest
//   library.db         the SQLite library
//   covers/<file>      every cover the library refers to, wherever it was stored
//
// Cover paths inside library.db are relative ("covers/<file>"); the paths of
// covers that could not be read are kept as they were.
//
// Raise the version whenever an older program could no longer read the file
// correctly; it then refuses the file and asks for an update. LibraryRestore
// has to keep reading every earlier version. Changes of the database schema do
// not count, they have their own version and are migrated.
inline constexpr int kBackupFormatVersion = 1;

struct BackupManifest {
    int       formatVersion = kBackupFormatVersion;
    int       schemaVersion = 0;     // of library.db
    QString   appVersion;
    QDateTime created;               // UTC
    int       titles        = 0;
    int       covers        = 0;
    qint64    unpackedBytes = 0;     // library.db plus covers
};

// Called repeatedly with what is being done and the overall progress (0 to 1);
// return false to cancel.
using BackupProgress = std::function<bool(const QString& stage, double fraction)>;

} // namespace xyz

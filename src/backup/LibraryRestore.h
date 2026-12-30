#pragma once

#include "backup/BackupFormat.h"

#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <memory>

class QTemporaryDir;

namespace xyz {

class TarReader;

// Replaces a library by the content of a backup, in two steps: prepare()
// unpacks and checks the backup without touching the library, apply() then
// swaps the content.
//
// apply() leaves a complete library behind at any point it may be interrupted,
// even by a crash: new covers get names of their own, the database changes in a
// single transaction, and only after that are the old covers deleted.
class LibraryRestore {
    Q_DECLARE_TR_FUNCTIONS(xyz::LibraryRestore)

public:
    explicit LibraryRestore(QString libraryPath);
    ~LibraryRestore();

    // Both return false on failure; see cancelled() and errorString().
    bool prepare(const QString& backupPath, const BackupProgress& progress = {});
    bool apply(const BackupProgress& progress = {});

    // The backup's description, once prepare() succeeded.
    const BackupManifest& manifest() const { return m_manifest; }

    bool    cancelled()   const { return m_cancelled; }
    QString errorString() const { return m_errorString; }

    // After apply(): where the previous library was saved (empty if it had no
    // titles) and which cover files were added.
    QString     safetyBackupPath() const { return m_safetyBackupPath; }
    QStringList writtenCovers()    const { return m_writtenCovers; }

private:
    bool fail_(const QString& message);
    bool failDamaged_(const QString& detail);
    bool readManifest_(TarReader& tar);
    bool unpack_(TarReader& tar, const BackupProgress& progress);
    bool checkDatabase_();
    bool backUpCurrent_(const BackupProgress& progress);
    bool placeCovers_();
    bool replaceContent_();
    void removeUnusedCovers_(const QStringList& previous, const QStringList& current) const;

    QString                        m_libraryPath;
    QString                        m_libraryRoot;
    std::unique_ptr<QTemporaryDir> m_work;   // the unpacked backup
    BackupManifest                 m_manifest;
    bool                           m_prepared  = false;
    bool                           m_cancelled = false;
    QString                        m_errorString;
    QString                        m_safetyBackupPath;
    QStringList                    m_unsavedCovers;   // unreadable during the safety backup
    QStringList                    m_writtenCovers;
};

} // namespace xyz

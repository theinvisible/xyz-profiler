#pragma once

#include "backup/BackupFormat.h"

#include <QDialog>

namespace xyz {

// Asks for confirmation before a backup replaces the library: what is in the
// backup, and what it replaces.
class RestoreDialog : public QDialog {
    Q_OBJECT

public:
    RestoreDialog(const QString& fileName, const BackupManifest& manifest,
                  int currentTitles, QWidget* parent = nullptr);
};

} // namespace xyz

#pragma once

#include "importers/ImportNote.h"

#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

class QLabel;
class QListWidget;

namespace xyz {

// Modal dialog shown after an import file was read. Summarises what is about to
// be written, so the user can confirm before the write-to-DB step — including
// what could not be carried over.
class ImportPreviewDialog : public QDialog {
    Q_OBJECT

public:
    struct Preview {
        int               movies   = 0;
        int               existing = 0;        // of these, already in the library
        QString           sourceName;
        QStringList       sampleTitles;        // the first few titles
        QString           imagesDir;           // where covers are looked up, if anywhere
        int               embeddedCovers = 0;  // covers inside the file itself
        QList<ImportNote> notes;
    };

    explicit ImportPreviewDialog(QWidget* parent = nullptr);

    void setPreview(const Preview& preview);

private:
    void buildUi();
    static QString noteText_(const ImportNote& note);
    static QString fieldLabel_(const QString& field);

    QLabel*      m_summaryLabel  = nullptr;
    QLabel*      m_imagesLabel   = nullptr;
    QLabel*      m_existingLabel = nullptr;
    QListWidget* m_titleList     = nullptr;
    QLabel*      m_moreLabel     = nullptr;
    QLabel*      m_notesLabel    = nullptr;
    QListWidget* m_notesList     = nullptr;
};

} // namespace xyz

#include "ImportPreviewDialog.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace xyz {

ImportPreviewDialog::ImportPreviewDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Import Preview"));
    setModal(true);
    buildUi();
}

void ImportPreviewDialog::setPreview(const Preview& preview)
{
    m_summaryLabel->setText(tr("Ready to import %1 movies from %2")
                                .arg(preview.movies).arg(preview.sourceName));

    if (preview.embeddedCovers > 0)
        m_imagesLabel->setText(tr("Cover images: %1 in the file").arg(preview.embeddedCovers));
    else if (!preview.imagesDir.isEmpty())
        m_imagesLabel->setText(tr("Cover images: %1").arg(preview.imagesDir));
    else
        m_imagesLabel->setText(tr("Cover images: none"));

    m_existingLabel->setVisible(preview.existing > 0);
    m_existingLabel->setText(
        tr("%1 of them are already in your library and will be replaced, including "
           "changes you made here. TMDb links and covers saved in the library are kept.")
            .arg(preview.existing));

    m_titleList->clear();
    m_titleList->addItems(preview.sampleTitles);
    const int more = preview.movies - int(preview.sampleTitles.size());
    m_moreLabel->setText(tr("…and %1 more").arg(more));
    m_moreLabel->setVisible(more > 0);

    m_notesList->clear();
    for (const ImportNote& note : preview.notes) m_notesList->addItem(noteText_(note));
    m_notesLabel->setVisible(!preview.notes.isEmpty());
    m_notesList->setVisible(!preview.notes.isEmpty());
}

QString ImportPreviewDialog::noteText_(const ImportNote& note)
{
    const QString field = fieldLabel_(note.field);
    switch (note.kind) {
    case ImportNote::Kind::UnknownCode:
        return tr("%1: unknown code %2, left empty (titles: %3)")
            .arg(field, note.values.join(QStringLiteral(", "))).arg(note.titles);
    case ImportNote::Kind::UnknownField:
        return tr("%1: contains data that cannot be read yet (titles: %2)")
            .arg(field).arg(note.titles);
    case ImportNote::Kind::Unverified:
        return tr("%1: imported, but please check the result (titles: %2)")
            .arg(field).arg(note.titles);
    case ImportNote::Kind::CoversUnreadable:
        return tr("The covers in the file could not be read and are not imported.");
    }
    return field;
}

// The importer names fields by stable English keys; anything not listed here,
// such as an unknown field number, is shown as it is.
QString ImportPreviewDialog::fieldLabel_(const QString& field)
{
    static const char* const kLabels[] = {
        QT_TR_NOOP("Audio channels"), QT_TR_NOOP("Audio format"), QT_TR_NOOP("Audio language"),
        QT_TR_NOOP("Blu-ray region"), QT_TR_NOOP("Borrower's last name"), QT_TR_NOOP("Case type"),
        QT_TR_NOOP("Cast entry"), QT_TR_NOOP("Collection type"), QT_TR_NOOP("Count as"),
        QT_TR_NOOP("Country"), QT_TR_NOOP("Crew entry"), QT_TR_NOOP("Crew role"),
        QT_TR_NOOP("Dual-sided"), QT_TR_NOOP("Event type"), QT_TR_NOOP("Genre"),
        QT_TR_NOOP("Genre 4/5"), QT_TR_NOOP("History entry"), QT_TR_NOOP("Locality"),
        QT_TR_NOOP("Media type"), QT_TR_NOOP("Purchase currency"), QT_TR_NOOP("Purchase price"),
        QT_TR_NOOP("Rating"), QT_TR_NOOP("Rating system"), QT_TR_NOOP("Review"),
        QT_TR_NOOP("SRP currency"), QT_TR_NOOP("Subtitle language"), QT_TR_NOOP("Video standard"),
    };
    if (field.startsWith(QLatin1String("0x"))) return tr("DVD Profiler field %1").arg(field);
    for (const char* label : kLabels)
        if (field == QLatin1String(label)) return tr(label);
    return field;
}

void ImportPreviewDialog::buildUi()
{
    auto* root = new QVBoxLayout(this);

    m_summaryLabel = new QLabel(this);
    QFont summaryFont = m_summaryLabel->font();
    summaryFont.setPointSize(12);
    m_summaryLabel->setFont(summaryFont);
    m_summaryLabel->setWordWrap(true);
    root->addWidget(m_summaryLabel);

    m_imagesLabel = new QLabel(this);
    m_imagesLabel->setWordWrap(true);
    root->addWidget(m_imagesLabel);

    m_existingLabel = new QLabel(this);
    m_existingLabel->setWordWrap(true);
    root->addWidget(m_existingLabel);

    root->addSpacing(8);

    m_titleList = new QListWidget(this);
    m_titleList->setSelectionMode(QAbstractItemView::NoSelection);
    root->addWidget(m_titleList, 2);

    m_moreLabel = new QLabel(this);
    QFont moreFont = m_moreLabel->font();
    moreFont.setItalic(true);
    m_moreLabel->setFont(moreFont);
    root->addWidget(m_moreLabel);

    m_notesLabel = new QLabel(tr("Please note:"), this);
    root->addWidget(m_notesLabel);
    m_notesList = new QListWidget(this);
    m_notesList->setSelectionMode(QAbstractItemView::NoSelection);
    m_notesList->setWordWrap(true);
    root->addWidget(m_notesList, 1);

    root->addSpacing(8);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    auto* importBtn = buttons->addButton(tr("Import"), QDialogButtonBox::AcceptRole);
    importBtn->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    resize(520, 480);
}

} // namespace xyz

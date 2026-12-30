#include "ui/RestoreDialog.h"

#include "ui/Theme.h"

#include <QDialogButtonBox>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

namespace xyz {
namespace {

QLabel* plainLabel(const QString& text)
{
    auto* label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

} // namespace

RestoreDialog::RestoreDialog(const QString& fileName, const BackupManifest& manifest,
                             int currentTitles, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Restore Backup"));
    setModal(true);
    setMinimumWidth(460);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 16);
    root->setSpacing(14);

    auto* heading = plainLabel(tr("Replace your library with this backup?"));
    QFont font = heading->font();
    font.setPointSizeF(font.pointSizeF() * 1.25);
    font.setWeight(QFont::DemiBold);
    heading->setFont(font);
    root->addWidget(heading);

    const QLocale locale;
    auto* card = new QFrame;
    card->setObjectName(QStringLiteral("card"));
    auto* grid = new QGridLayout(card);
    grid->setContentsMargins(16, 14, 16, 14);
    grid->setHorizontalSpacing(18);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(1, 1);
    const auto addRow = [&](const QString& name, const QString& value) {
        const int row = grid->rowCount();
        auto* label = new QLabel(name);
        label->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::current().text2.name()));
        grid->addWidget(label, row, 0, Qt::AlignTop);
        grid->addWidget(plainLabel(value), row, 1);
    };
    addRow(tr("File"), fileName);
    addRow(tr("Created"), manifest.created.isValid()
                              ? locale.toString(manifest.created.toLocalTime(), QLocale::ShortFormat)
                              : tr("unknown"));
    addRow(tr("Version"), manifest.appVersion);
    addRow(tr("Titles"), tr("%1 in the backup, %2 in your library now")
                             .arg(locale.toString(manifest.titles), locale.toString(currentTitles)));
    addRow(tr("Covers"), locale.toString(manifest.covers));
    root->addWidget(card);

    QString consequence = tr("Afterwards your library is exactly as it was when the backup was made. "
                             "Titles and changes added since then are gone.");
    if (currentTitles > 0)
        consequence += QStringLiteral("\n\n")
                     + tr("Your current library is saved first, to the \"backups\" folder next to it. "
                          "Only the last three of these copies are kept.");
    root->addWidget(plainLabel(consequence));
    root->addStretch();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* restore = buttons->addButton(tr("Restore"), QDialogButtonBox::AcceptRole);
    restore->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

} // namespace xyz

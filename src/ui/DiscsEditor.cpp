#include "DiscsEditor.h"

#include "FormCard.h"
#include "IconFactory.h"
#include "Theme.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>

namespace xyz {

DiscsEditor::DiscsEditor(const QList<Disc>& discs, QWidget* parent)
    : QWidget(parent)
{
    for (const Disc& d : discs) m_entries.append({d, false});
    buildUi_();
    for (int i = 0; i < m_entries.size(); ++i) {
        m_list->addItem(QString());
        updateItem_(i);
    }
    if (m_entries.isEmpty()) showEntry_(-1);
    else                     m_list->setCurrentRow(0);
}

QList<Disc> DiscsEditor::discs() const
{
    QList<Disc> out;
    for (const Entry& e : m_entries) {
        Disc d = e.disc;
        if (e.sideBRemoved) {
            d.descriptionSideB.clear();
            d.labelSideB.clear();
            d.discIdSideB.clear();
            d.dualLayeredSideB = false;
        }
        out << d;
    }
    return out;
}

// Imported discs can carry side B data without the flag; never hide that.
bool DiscsEditor::hasSideB_(const Entry& e)
{
    const Disc& d = e.disc;
    return d.dualSided
        || (!e.sideBRemoved && (d.dualLayeredSideB || !d.descriptionSideB.isEmpty()
                                || !d.labelSideB.isEmpty() || !d.discIdSideB.isEmpty()));
}

void DiscsEditor::buildUi_()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    auto* listCard = new FormCard(QStringLiteral("disc"), tr("Discs"));
    root->addWidget(listCard);
    m_list = new QListWidget;
    m_list->setFixedHeight(150);
    listCard->body()->addWidget(m_list);

    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(6);
    const auto icon = [](const char* name) {
        return IconFactory::icon(QLatin1String(name), Theme::current().text2, 16);
    };
    auto* add = new QPushButton(icon("add"), tr("Add disc"));
    m_remove = new QPushButton(icon("trash"), tr("Remove disc"));
    m_up     = new QPushButton(tr("Move up"));
    m_down   = new QPushButton(tr("Move down"));
    for (QPushButton* b : {add, m_remove, m_up, m_down}) {
        b->setAutoDefault(false);     // Enter in the form must not trigger them
        buttons->addWidget(b);
    }
    buttons->addStretch();
    listCard->body()->addLayout(buttons);

    auto* formCard = new FormCard(QStringLiteral("edit"), tr("Disc details"));
    root->addWidget(formCard);
    m_form = new QWidget;
    m_rows = new QFormLayout(m_form);
    m_rows->setContentsMargins(0, 0, 0, 0);
    m_rows->setHorizontalSpacing(14);
    m_rows->setVerticalSpacing(10);
    m_rows->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

    m_descriptionA = new QLineEdit;
    m_labelA       = new QLineEdit;
    m_idA          = new QLineEdit;
    m_dualLayeredA = new QCheckBox(tr("Dual-layered"));
    m_dualSided    = new QCheckBox(tr("Dual-sided"));
    m_rows->addRow(tr("Content"), m_descriptionA);
    m_rows->addRow(tr("Label"), m_labelA);
    m_rows->addRow(tr("Disc ID"), m_idA);
    m_rows->addRow(QString(), m_dualLayeredA);
    m_rows->addRow(QString(), m_dualSided);

    m_descriptionB = new QLineEdit;
    m_labelB       = new QLineEdit;
    m_idB          = new QLineEdit;
    m_dualLayeredB = new QCheckBox(tr("Side B is dual-layered"));
    m_rows->addRow(tr("Content (side B)"), m_descriptionB);
    m_rows->addRow(tr("Label (side B)"), m_labelB);
    m_rows->addRow(tr("Disc ID (side B)"), m_idB);
    m_rows->addRow(QString(), m_dualLayeredB);

    m_location = new QLineEdit;
    m_slot     = new QLineEdit;
    m_rows->addRow(tr("Location"), m_location);
    m_rows->addRow(tr("Slot"), m_slot);
    formCard->body()->addWidget(m_form);
    for (int row = 0; row < m_rows->rowCount(); ++row)
        if (auto* item = m_rows->itemAt(row, QFormLayout::LabelRole))
            item->widget()->setObjectName(QStringLiteral("fieldLabel"));

    connect(m_list, &QListWidget::currentRowChanged, this, &DiscsEditor::showEntry_);
    connect(add, &QPushButton::clicked, this, &DiscsEditor::add_);
    connect(m_remove, &QPushButton::clicked, this, &DiscsEditor::remove_);
    connect(m_up, &QPushButton::clicked, this, [this] { move_(-1); });
    connect(m_down, &QPushButton::clicked, this, [this] { move_(+1); });
    for (QLineEdit* e : {m_descriptionA, m_labelA, m_idA, m_descriptionB, m_labelB, m_idB,
                         m_location, m_slot})
        connect(e, &QLineEdit::textEdited, this, &DiscsEditor::storeEntry_);
    for (QCheckBox* c : {m_dualLayeredA, m_dualLayeredB})
        connect(c, &QCheckBox::toggled, this, &DiscsEditor::storeEntry_);
    connect(m_dualSided, &QCheckBox::toggled, this, [this](bool on) {
        const int row = m_list->currentRow();
        if (m_loading || row < 0) return;
        m_entries[row].sideBRemoved = !on;
        storeEntry_();
        setSideBVisible_(hasSideB_(m_entries[row]));
    });
}

void DiscsEditor::showEntry_(int row)
{
    m_loading = true;
    const bool  valid = row >= 0 && row < m_entries.size();
    const Entry entry = valid ? m_entries[row] : Entry();
    const Disc& d     = entry.disc;
    m_descriptionA->setText(d.descriptionSideA);
    m_labelA->setText(d.labelSideA);
    m_idA->setText(groupedDiscId(d.discIdSideA));
    m_dualLayeredA->setChecked(d.dualLayeredSideA);
    m_dualSided->setChecked(d.dualSided);
    m_descriptionB->setText(d.descriptionSideB);
    m_labelB->setText(d.labelSideB);
    m_idB->setText(groupedDiscId(d.discIdSideB));
    m_dualLayeredB->setChecked(d.dualLayeredSideB);
    m_location->setText(d.location);
    m_slot->setText(d.slot);
    setSideBVisible_(valid && hasSideB_(entry));
    m_form->setEnabled(valid);
    m_loading = false;
    updateButtons_();
}

void DiscsEditor::storeEntry_()
{
    const int row = m_list->currentRow();
    if (m_loading || row < 0) return;
    Disc& d = m_entries[row].disc;
    d.descriptionSideA = m_descriptionA->text().trimmed();
    d.labelSideA       = m_labelA->text().trimmed();
    d.discIdSideA      = normalizedDiscId(m_idA->text());
    d.dualLayeredSideA = m_dualLayeredA->isChecked();
    d.dualSided        = m_dualSided->isChecked();
    d.descriptionSideB = m_descriptionB->text().trimmed();
    d.labelSideB       = m_labelB->text().trimmed();
    d.discIdSideB      = normalizedDiscId(m_idB->text());
    d.dualLayeredSideB = m_dualLayeredB->isChecked();
    d.location         = m_location->text().trimmed();
    d.slot             = m_slot->text().trimmed();
    updateItem_(row);
}

void DiscsEditor::updateItem_(int row)
{
    const QString content = m_entries[row].disc.descriptionSideA;
    QString text = tr("Disc %1").arg(row + 1);
    if (!content.isEmpty()) text += QStringLiteral(" · ") + content;
    m_list->item(row)->setText(text);
}

void DiscsEditor::setSideBVisible_(bool visible)
{
    for (QWidget* w : std::initializer_list<QWidget*>{m_descriptionB, m_labelB, m_idB, m_dualLayeredB})
        m_rows->setRowVisible(w, visible);
}

void DiscsEditor::updateButtons_()
{
    const int row = m_list->currentRow();
    m_remove->setEnabled(row >= 0);
    m_up->setEnabled(row > 0);
    m_down->setEnabled(row >= 0 && row < m_entries.size() - 1);
}

void DiscsEditor::add_()
{
    m_entries.append(Entry());
    m_list->addItem(QString());
    const int row = int(m_entries.size()) - 1;
    updateItem_(row);
    m_list->setCurrentRow(row);
    m_descriptionA->setFocus();
}

void DiscsEditor::remove_()
{
    const int row = m_list->currentRow();
    if (row < 0) return;
    {
        // takeItem() moves the selection while list and entries are out of step.
        const QSignalBlocker block(m_list);
        m_entries.removeAt(row);
        delete m_list->takeItem(row);
        m_list->setCurrentRow(std::min(row, int(m_entries.size()) - 1));
    }
    for (int i = row; i < m_entries.size(); ++i) updateItem_(i);
    showEntry_(m_list->currentRow());
}

void DiscsEditor::move_(int offset)
{
    const int from = m_list->currentRow();
    const int to   = from + offset;
    if (from < 0 || to < 0 || to >= m_entries.size()) return;
    m_entries.swapItemsAt(from, to);
    updateItem_(from);
    updateItem_(to);
    m_list->setCurrentRow(to);
}

} // namespace xyz

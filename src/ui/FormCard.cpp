#include "FormCard.h"

#include "IconFactory.h"
#include "Theme.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

namespace xyz {

FormCard::FormCard(const QString& icon, const QString& title, QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("card"));

    m_body = new QVBoxLayout(this);
    m_body->setContentsMargins(16, 12, 16, 16);
    m_body->setSpacing(12);

    auto* head = new QHBoxLayout;
    head->setSpacing(8);
    auto* image = new QLabel;
    image->setPixmap(IconFactory::pixmap(icon, Theme::current().accent, 16, 1.8, devicePixelRatioF()));
    auto* text = new QLabel(title);
    text->setObjectName(QStringLiteral("cardTitle"));
    head->addWidget(image);
    head->addWidget(text);
    head->addStretch();
    m_body->addLayout(head);
}

void FormCard::addField(const QString& label, QWidget* field, int span)
{
    if (!m_grid) {
        m_grid = new QGridLayout;
        m_grid->setHorizontalSpacing(14);
        m_grid->setVerticalSpacing(5);
        for (int c = 0; c < kColumns; ++c) m_grid->setColumnStretch(c, 1);
        m_body->addLayout(m_grid);
    }
    if (m_column + span > kColumns) {
        m_column = 0;
        m_row += 3;
    }
    if (m_column == 0 && m_row > 0) m_grid->setRowMinimumHeight(m_row - 1, 4);   // gap

    auto* caption = new QLabel(label);
    caption->setObjectName(QStringLiteral("fieldLabel"));
    caption->setBuddy(field);
    m_grid->addWidget(caption, m_row, m_column, 1, span);
    m_grid->addWidget(field, m_row + 1, m_column, 1, span);
    m_column += span;
}

} // namespace xyz

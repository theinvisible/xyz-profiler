#pragma once

#include <QFrame>

class QGridLayout;
class QVBoxLayout;

namespace xyz {

// Titled panel that groups related fields of a form. Fields stand in a grid of
// six columns with their label above. Styled via "#card" in DarkFusionStyle.
class FormCard : public QFrame {
    Q_OBJECT

public:
    static constexpr int kColumns = 6;

    FormCard(const QString& icon, const QString& title, QWidget* parent = nullptr);

    // Placed after the previous field, on a new row where it no longer fits.
    void addField(const QString& label, QWidget* field, int span = kColumns);

    // For content that is not a field; sits below the fields.
    QVBoxLayout* body() const { return m_body; }

private:
    QVBoxLayout* m_body   = nullptr;
    QGridLayout* m_grid   = nullptr;   // created with the first field
    int          m_row    = 0;
    int          m_column = 0;
};

} // namespace xyz

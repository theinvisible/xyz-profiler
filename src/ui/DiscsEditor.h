#pragma once

#include "domain/Disc.h"

#include <QList>
#include <QWidget>

class QCheckBox;
class QFormLayout;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace xyz {

// Editor for the discs of one title: the list on top, the selected disc in a
// form below. Works on its own copy; read the result with discs().
class DiscsEditor : public QWidget {
    Q_OBJECT

public:
    explicit DiscsEditor(const QList<Disc>& discs, QWidget* parent = nullptr);

    QList<Disc> discs() const;

private:
    struct Entry {
        Disc disc;
        // Set when the user unticked "dual-sided". Side B is only cleared on
        // the way out, so ticking the box again brings its data back.
        bool sideBRemoved = false;
    };

    void buildUi_();
    void showEntry_(int row);     // list selection -> form
    void storeEntry_();           // form -> entry
    void updateItem_(int row);    // list caption
    void updateButtons_();
    void setSideBVisible_(bool visible);
    void add_();
    void remove_();
    void move_(int offset);
    static bool hasSideB_(const Entry& entry);

    QList<Entry> m_entries;
    bool         m_loading = false;   // the form is being filled, not edited

    QListWidget* m_list   = nullptr;
    QPushButton* m_remove = nullptr;
    QPushButton* m_up     = nullptr;
    QPushButton* m_down   = nullptr;

    QWidget*     m_form        = nullptr;
    QFormLayout* m_rows        = nullptr;
    QLineEdit* m_descriptionA  = nullptr;
    QLineEdit* m_labelA        = nullptr;
    QLineEdit* m_idA           = nullptr;
    QCheckBox* m_dualLayeredA  = nullptr;
    QCheckBox* m_dualSided     = nullptr;
    QLineEdit* m_descriptionB  = nullptr;
    QLineEdit* m_labelB        = nullptr;
    QLineEdit* m_idB           = nullptr;
    QCheckBox* m_dualLayeredB  = nullptr;
    QLineEdit* m_location      = nullptr;
    QLineEdit* m_slot          = nullptr;
};

} // namespace xyz

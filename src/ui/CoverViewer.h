#pragma once

#include <QPixmap>
#include <QWidget>
#include <functional>

class QLabel;

namespace xyz {

// Large view of a cover on top of the current window. A click or Esc closes it.
//
// A Qt::Popup rather than a dialog, because the detail pane also lives inside
// the calendar's MoviePopover: a modal dialog opened from a popup does not get
// the mouse, while popups nest.
class CoverViewer : public QWidget {
    Q_OBJECT

public:
    // Makes `label` open the large view on click. `fullImage` is asked for the
    // image at that moment; a null pixmap means there is nothing to enlarge.
    static void attach(QLabel* label, std::function<QPixmap()> fullImage);
    // Call when the label's image changes, so cursor and tooltip tell whether
    // a click does anything.
    static void setEnlargeable(QLabel* label, bool enlargeable);

    // Opens centred on the screen of `owner`; deletes itself when closed.
    static CoverViewer* open(const QPixmap& image, QWidget* owner);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    CoverViewer(const QPixmap& image, QWidget* owner);

    QPixmap m_image;   // scaled to the window, in device pixels
};

} // namespace xyz

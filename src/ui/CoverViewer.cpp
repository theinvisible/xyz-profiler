#include "CoverViewer.h"

#include "Theme.h"

#include <QGuiApplication>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>

namespace xyz {
namespace {

// Scans are often only 500 px wide. Up to this factor they still look better
// large than sharp.
constexpr qreal kMaxUpscale = 2.0;
constexpr qreal kMaxScreenShare = 0.9;

// Turns press + release on the label into a click. The press matters: closing
// a popup over the label leaves it with a lone release.
class ClickFilter : public QObject {
public:
    ClickFilter(QLabel* label, std::function<QPixmap()> fullImage)
        : QObject(label), m_label(label), m_fullImage(std::move(fullImage))
    {
        label->installEventFilter(this);
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::MouseButtonPress) {
            m_pressed = static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton;
            return m_pressed;
        }
        if (event->type() == QEvent::MouseButtonRelease && m_pressed) {
            m_pressed = false;
            const auto* mouse = static_cast<QMouseEvent*>(event);
            if (m_label->rect().contains(mouse->position().toPoint())) {
                const QPixmap image = m_fullImage();
                if (!image.isNull()) CoverViewer::open(image, m_label);
            }
            return true;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QLabel*                  m_label;
    std::function<QPixmap()> m_fullImage;
    bool                     m_pressed = false;
};

} // namespace

void CoverViewer::attach(QLabel* label, std::function<QPixmap()> fullImage)
{
    new ClickFilter(label, std::move(fullImage));
}

void CoverViewer::setEnlargeable(QLabel* label, bool enlargeable)
{
    label->setCursor(enlargeable ? Qt::PointingHandCursor : Qt::ArrowCursor);
    label->setToolTip(enlargeable ? tr("Click to enlarge") : QString());
}

CoverViewer* CoverViewer::open(const QPixmap& image, QWidget* owner)
{
    auto* viewer = new CoverViewer(image, owner);
    viewer->show();
    return viewer;
}

CoverViewer::CoverViewer(const QPixmap& image, QWidget* owner)
    : QWidget(owner, Qt::Popup | Qt::FramelessWindowHint)
{
    setAttribute(Qt::WA_DeleteOnClose);
    // A click beside the image only closes it; it must not reach what is below.
    setAttribute(Qt::WA_NoMouseReplay);
    setCursor(Qt::PointingHandCursor);

    const QScreen* screen = owner->screen() ? owner->screen() : QGuiApplication::primaryScreen();
    const QRect available = screen->availableGeometry();
    const qreal dpr       = screen->devicePixelRatio();

    const QSizeF limit   = QSizeF(available.size()) * dpr * kMaxScreenShare;
    const QSizeF largest = QSizeF(image.size()) * kMaxUpscale;
    const QSize  target  = image.size().scaled(limit.boundedTo(largest).toSize(), Qt::KeepAspectRatio);
    m_image = image.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_image.setDevicePixelRatio(dpr);

    const QSize size = m_image.deviceIndependentSize().toSize() + QSize(2, 2);   // border
    resize(size);
    move(available.center() - QPoint(size.width() / 2, size.height() / 2));
}

void CoverViewer::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), Theme::current().borderStrong);
    p.drawPixmap(1, 1, m_image);
}

void CoverViewer::mouseReleaseEvent(QMouseEvent*)
{
    close();
}

} // namespace xyz

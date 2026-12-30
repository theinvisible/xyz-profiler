#include "StarRating.h"

#include "IconFactory.h"
#include "Theme.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>

namespace xyz {
namespace {

constexpr int kStar   = 22;
constexpr int kGap    = 4;
constexpr int kStep   = kStar + kGap;
constexpr int kStars  = 5 * kStep;
constexpr int kMargin = 2;    // room for the focus frame
constexpr int kHeight = 32;

} // namespace

StarRating::StarRating(int value, QWidget* parent)
    : QWidget(parent), m_value(std::clamp(value, 0, 10))
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void StarRating::setValue(int value)
{
    value = std::clamp(value, 0, 10);
    if (value == m_value) return;
    m_value = value;
    update();
    emit valueChanged(value);
}

QSize StarRating::sizeHint() const
{
    const int text = std::max(fontMetrics().horizontalAdvance(text_(0)),
                              fontMetrics().horizontalAdvance(text_(10)));
    return {kMargin + kStars + 6 + text + kMargin, kHeight};
}

QString StarRating::text_(int value) const
{
    return value > 0 ? QStringLiteral("%1/10").arg(value) : tr("Unrated");
}

int StarRating::valueAt_(const QPointF& pos) const
{
    const qreal x = pos.x() - kMargin;
    if (x < 0 || x >= kStars || !rect().contains(pos.toPoint())) return 0;
    return std::min(10, int(x / (kStep / 2.0)) + 1);
}

void StarRating::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    const Palette& pal   = Theme::current();
    const qreal    dpr   = devicePixelRatioF();
    const int      shown = m_hover > 0 ? m_hover : m_value;
    const int      top   = (height() - kStar) / 2;

    const QPixmap on  = IconFactory::pixmap(QStringLiteral("star"), Theme::starOn(), kStar, 1.0, dpr);
    const QPixmap off = IconFactory::pixmap(QStringLiteral("star"), Theme::starOff(), kStar, 1.0, dpr);
    for (int i = 0; i < 5; ++i) {
        const int x      = kMargin + i * kStep;
        const int halves = std::clamp(shown - 2 * i, 0, 2);
        p.drawPixmap(x, top, halves == 2 ? on : off);
        if (halves == 1) {
            p.save();
            p.setClipRect(x, top, kStar / 2, kStar);
            p.drawPixmap(x, top, on);
            p.restore();
        }
    }

    p.setPen(shown > 0 ? pal.text : pal.text3);
    p.drawText(QRect(kMargin + kStars + 6, 0, width() - kStars - 6 - kMargin, height()),
               Qt::AlignVCenter | Qt::AlignLeft, text_(shown));

    if (hasFocus()) {
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(pal.accent);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(0.5, 0.5, sizeHint().width() - 1, height() - 1), 6, 6);
    }
}

void StarRating::mouseMoveEvent(QMouseEvent* event)
{
    const int hover = valueAt_(event->position());
    if (hover == m_hover) return;
    m_hover = hover;
    update();
}

void StarRating::mousePressEvent(QMouseEvent* event)
{
    const int clicked = valueAt_(event->position());
    if (event->button() != Qt::LeftButton || clicked == 0) return;
    m_hover = 0;    // show the result, not the preview
    setValue(clicked == m_value ? 0 : clicked);
    update();
}

void StarRating::leaveEvent(QEvent*)
{
    m_hover = 0;
    update();
}

void StarRating::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Right:
    case Qt::Key_Up:        setValue(m_value + 1); break;
    case Qt::Key_Left:
    case Qt::Key_Down:      setValue(m_value - 1); break;
    case Qt::Key_End:       setValue(10); break;
    case Qt::Key_Home:
    case Qt::Key_Delete:
    case Qt::Key_Backspace: setValue(0); break;
    default:                QWidget::keyPressEvent(event);
    }
}

} // namespace xyz

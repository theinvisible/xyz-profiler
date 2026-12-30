#pragma once

#include <QWidget>

namespace xyz {

// Editable rating from 0 (unrated) to 10, shown as five stars with halves.
// A click sets the value, a click on the current value clears it. Arrow keys,
// Home/End and Delete work too.
class StarRating : public QWidget {
    Q_OBJECT

public:
    explicit StarRating(int value = 0, QWidget* parent = nullptr);

    int  value() const { return m_value; }
    void setValue(int value);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

signals:
    void valueChanged(int value);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    int     valueAt_(const QPointF& pos) const;   // 0 = not over the stars
    QString text_(int value) const;

    int m_value = 0;
    int m_hover = 0;
};

} // namespace xyz

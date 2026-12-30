#include "ui/StarRating.h"

#include <QApplication>
#include <QSignalSpy>
#include <QTest>

using xyz::StarRating;

class TestStarRating : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        m_rating = std::make_unique<StarRating>();
        m_rating->resize(m_rating->sizeHint());
        m_rating->show();
    }

    void clicksSetHalfStars()
    {
        click(1);
        QCOMPARE(m_rating->value(), 1);
        click(7);
        QCOMPARE(m_rating->value(), 7);
        click(10);
        QCOMPARE(m_rating->value(), 10);
    }

    void clickOnCurrentValueClears()
    {
        click(6);
        click(6);
        QCOMPARE(m_rating->value(), 0);
    }

    void clickBesideTheStarsDoesNothing()
    {
        m_rating->setValue(4);
        QTest::mouseClick(m_rating.get(), Qt::LeftButton, {}, QPoint(m_rating->width() - 3, 16));
        QTest::mouseClick(m_rating.get(), Qt::RightButton, {}, position(8));
        QCOMPARE(m_rating->value(), 4);
    }

    void keyboard()
    {
        QTest::keyClick(m_rating.get(), Qt::Key_Left);
        QCOMPARE(m_rating->value(), 0);
        QTest::keyClick(m_rating.get(), Qt::Key_Right);
        QTest::keyClick(m_rating.get(), Qt::Key_Up);
        QCOMPARE(m_rating->value(), 2);
        QTest::keyClick(m_rating.get(), Qt::Key_End);
        QTest::keyClick(m_rating.get(), Qt::Key_Right);
        QCOMPARE(m_rating->value(), 10);
        QTest::keyClick(m_rating.get(), Qt::Key_Delete);
        QCOMPARE(m_rating->value(), 0);
    }

    void signalOnlyOnChange()
    {
        QSignalSpy spy(m_rating.get(), &StarRating::valueChanged);
        m_rating->setValue(5);
        m_rating->setValue(5);
        m_rating->setValue(99);
        QCOMPARE(spy.count(), 2);
        QCOMPARE(m_rating->value(), 10);
    }

private:
    // Middle of the half star that stands for `value`: 26 px per star.
    static QPoint position(int value) { return {2 + (value - 1) * 13 + 6, 16}; }
    void click(int value) { QTest::mouseClick(m_rating.get(), Qt::LeftButton, {}, position(value)); }

    std::unique_ptr<StarRating> m_rating;
};

int main(int argc, char* argv[])
{
#ifndef Q_OS_WIN
    // See test_discs_editor.cpp.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    TestStarRating test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_star_rating.moc"

#include "ui/CoverViewer.h"

#include <QApplication>
#include <QLabel>
#include <QPointer>
#include <QScreen>
#include <QTest>

using xyz::CoverViewer;

namespace {

QPixmap image(int w, int h)
{
    QPixmap p(w, h);
    p.fill(Qt::red);
    return p;
}

CoverViewer* openViewer() { return qobject_cast<CoverViewer*>(QApplication::activePopupWidget()); }

} // namespace

class TestCoverViewer : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        m_label = std::make_unique<QLabel>();
        m_label->resize(100, 150);
        CoverViewer::attach(m_label.get(), [this] { return m_image; });
        m_label->show();
    }
    void cleanup()
    {
        if (auto* v = openViewer()) v->close();
        m_label.reset();
    }

    void clickOpensAndClickCloses()
    {
        m_image = image(500, 580);
        QTest::mouseClick(m_label.get(), Qt::LeftButton);
        QPointer<CoverViewer> viewer = openViewer();
        QVERIFY(viewer);
        QVERIFY(viewer->width() > m_label->width());
        QTest::mouseClick(viewer.data(), Qt::LeftButton);
        QVERIFY(!openViewer());
        QTRY_VERIFY(!viewer);       // deletes itself
    }

    void escapeCloses()
    {
        m_image = image(500, 580);
        QTest::mouseClick(m_label.get(), Qt::LeftButton);
        QVERIFY(openViewer());
        QTest::keyClick(openViewer(), Qt::Key_Escape);
        QVERIFY(!openViewer());
    }

    void withoutImageNothingOpens()
    {
        m_image = QPixmap();
        QTest::mouseClick(m_label.get(), Qt::LeftButton);
        QVERIFY(!openViewer());
    }

    // What the label sees when a popup above it was closed by a click.
    void loneReleaseDoesNotOpen()
    {
        m_image = image(500, 580);
        QTest::mouseRelease(m_label.get(), Qt::LeftButton);
        QVERIFY(!openViewer());
        QTest::mouseClick(m_label.get(), Qt::RightButton);
        QVERIFY(!openViewer());
    }

    void hugeImagesFitTheScreen()
    {
        m_image = image(6000, 9000);
        QTest::mouseClick(m_label.get(), Qt::LeftButton);
        QVERIFY(openViewer());
        const QRect screen = openViewer()->screen()->availableGeometry();
        QVERIFY(openViewer()->width() <= screen.width());
        QVERIFY(openViewer()->height() <= screen.height());
        // Aspect ratio survives (2:3, give or take rounding and the border).
        QVERIFY(qAbs(openViewer()->width() * 3 - openViewer()->height() * 2) <= 12);
    }

private:
    std::unique_ptr<QLabel> m_label;
    QPixmap                 m_image;
};

int main(int argc, char* argv[])
{
#ifndef Q_OS_WIN
    // See test_discs_editor.cpp.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    TestCoverViewer test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_cover_viewer.moc"

#include "ui/TmdbPreviewDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QPushButton>
#include <QTest>

using namespace xyz;

class TestTmdbPreviewDialog : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        m_dialog = std::make_unique<TmdbPreviewDialog>(
            QList<TmdbChange>{
                {TmdbField::Title, QStringLiteral("Old"), QStringLiteral("New")},
                {TmdbField::Overview, {}, QStringLiteral("<b>text</b>")},
                {TmdbField::Poster, {}, QStringLiteral("/x.jpg")}},
            QPixmap(), nullptr);
        m_checks = m_dialog->findChildren<QCheckBox*>();
        QCOMPARE(m_checks.size(), 3);
    }

    void everythingIsSelectedAtFirst()
    {
        QCOMPARE(m_dialog->selectedFields(),
                 (QList<TmdbField>{TmdbField::Title, TmdbField::Overview, TmdbField::Poster}));
        QVERIFY(button("Apply")->isEnabled());
    }

    void uncheckedFieldsAreLeftOut()
    {
        m_checks.at(1)->click();
        QCOMPARE(m_dialog->selectedFields(),
                 (QList<TmdbField>{TmdbField::Title, TmdbField::Poster}));
        m_checks.at(1)->click();
        QCOMPARE(m_dialog->selectedFields().size(), 3);
    }

    void allAndNone()
    {
        button("None")->click();
        QVERIFY(m_dialog->selectedFields().isEmpty());
        QVERIFY(!button("Apply")->isEnabled());
        button("All")->click();
        QCOMPARE(m_dialog->selectedFields().size(), 3);
        QVERIFY(button("Apply")->isEnabled());
    }

    void applyAcceptsAndCancelRejects()
    {
        m_dialog->open();
        button("Apply")->click();
        QCOMPARE(m_dialog->result(), int(QDialog::Accepted));
        m_dialog->open();
        QTest::keyClick(m_dialog.get(), Qt::Key_Escape);
        QCOMPARE(m_dialog->result(), int(QDialog::Rejected));
    }

private:
    QPushButton* button(const char* text) const
    {
        for (auto* b : m_dialog->findChildren<QPushButton*>())
            if (b->text() == QLatin1String(text)) return b;
        qFatal("no button %s", text);
        return nullptr;   // MSVC does not see that qFatal() never returns
    }

    std::unique_ptr<TmdbPreviewDialog> m_dialog;
    QList<QCheckBox*>                  m_checks;
};

int main(int argc, char* argv[])
{
#ifndef Q_OS_WIN
    // See test_discs_editor.cpp.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    TestTmdbPreviewDialog test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_tmdb_preview_dialog.moc"

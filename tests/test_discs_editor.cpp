#include "ui/DiscsEditor.h"

#include <QApplication>
#include <QCheckBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTest>

using namespace xyz;

namespace {

Disc disc(const QString& content)
{
    Disc d;
    d.descriptionSideA = content;
    return d;
}

QStringList contents(const DiscsEditor& e)
{
    QStringList out;
    for (const Disc& d : e.discs()) out << d.descriptionSideA;
    return out;
}

template <typename W> W* byText(const DiscsEditor& e, const QString& text)
{
    for (W* w : e.findChildren<W*>())
        if (w->text() == text) return w;
    return nullptr;
}

QLineEdit* field(const DiscsEditor& e, const QString& label)
{
    for (QFormLayout* f : e.findChildren<QFormLayout*>())
        for (int r = 0; r < f->rowCount(); ++r) {
            auto* item = f->itemAt(r, QFormLayout::LabelRole);
            auto* l = item ? qobject_cast<QLabel*>(item->widget()) : nullptr;
            if (l && l->text() == label)
                return qobject_cast<QLineEdit*>(f->itemAt(r, QFormLayout::FieldRole)->widget());
        }
    return nullptr;
}

void type(QLineEdit* edit, const QString& text)
{
    edit->selectAll();
    QTest::keyClick(edit, Qt::Key_Delete);
    QTest::keyClicks(edit, text);
}

const QString A = QStringLiteral("A"), B = QStringLiteral("B"), C = QStringLiteral("C");

} // namespace

class TestDiscsEditor : public QObject {
    Q_OBJECT

private slots:
    void untouchedDiscsStayAsTheyAre()
    {
        Disc full = disc(QStringLiteral("Feature"));
        full.descriptionSideB = QStringLiteral("Bonus");    // without the dual-sided flag
        full.discIdSideA      = QStringLiteral("0419554C75970651");
        full.discIdSideB      = QStringLiteral("odd id");
        full.labelSideA       = QStringLiteral("LABEL");
        full.dualLayeredSideA = true;
        full.location         = QStringLiteral("Shelf");
        full.slot             = QStringLiteral("7");
        DiscsEditor e({full, disc(B)});
        e.findChild<QListWidget*>()->setCurrentRow(1);
        e.findChild<QListWidget*>()->setCurrentRow(0);

        const Disc out = e.discs().first();
        QCOMPARE(e.discs().size(), 2);
        QCOMPARE(out.descriptionSideB, full.descriptionSideB);
        QCOMPARE(out.discIdSideA, full.discIdSideA);
        QCOMPARE(out.discIdSideB, full.discIdSideB);
        QCOMPARE(out.labelSideA, full.labelSideA);
        QCOMPARE(out.location, full.location);
        QCOMPARE(out.slot, full.slot);
        QVERIFY(out.dualLayeredSideA && !out.dualSided);
    }

    void editsOnlyTheSelectedDisc()
    {
        DiscsEditor e({disc(A), disc(B)});
        auto* list = e.findChild<QListWidget*>();
        list->setCurrentRow(1);
        type(field(e, QStringLiteral("Content")), QStringLiteral("Bonus"));
        type(field(e, QStringLiteral("Disc ID")), QStringLiteral("26fa-ee45-d81a-48aa"));
        type(field(e, QStringLiteral("Slot")), QStringLiteral("12"));
        QCOMPARE(contents(e), QStringList({A, QStringLiteral("Bonus")}));
        QCOMPARE(e.discs()[1].discIdSideA, QStringLiteral("26FAEE45D81A48AA"));
        QCOMPARE(e.discs()[1].slot, QStringLiteral("12"));
        QVERIFY(e.discs()[0].slot.isEmpty());
        QVERIFY(list->item(1)->text().endsWith(QStringLiteral("Bonus")));
    }

    void addsRemovesAndMoves()
    {
        DiscsEditor e({disc(A), disc(B), disc(C)});
        auto* list = e.findChild<QListWidget*>();
        byText<QPushButton>(e, QStringLiteral("Move down"))->click();
        QCOMPARE(contents(e), QStringList({B, A, C}));
        QCOMPARE(list->currentRow(), 1);
        byText<QPushButton>(e, QStringLiteral("Remove disc"))->click();
        QCOMPARE(contents(e), QStringList({B, C}));
        // The form follows the selection after a removal.
        QCOMPARE(field(e, QStringLiteral("Content"))->text(), C);

        byText<QPushButton>(e, QStringLiteral("Add disc"))->click();
        type(field(e, QStringLiteral("Content")), QStringLiteral("New"));
        QCOMPARE(contents(e), QStringList({B, C, QStringLiteral("New")}));
        for (int i = 0; i < 3; ++i) byText<QPushButton>(e, QStringLiteral("Remove disc"))->click();
        QVERIFY(e.discs().isEmpty());
        QVERIFY(!byText<QPushButton>(e, QStringLiteral("Remove disc"))->isEnabled());
        QVERIFY(!field(e, QStringLiteral("Content"))->isEnabled());

        byText<QPushButton>(e, QStringLiteral("Add disc"))->click();
        QCOMPARE(e.discs().size(), 1);
    }

    void untickingDualSidedDropsSideBUntilTickedAgain()
    {
        Disc d = disc(A);
        d.dualSided        = true;
        d.descriptionSideB = QStringLiteral("Bonus");
        DiscsEditor e({d});
        auto* dualSided = byText<QCheckBox>(e, QStringLiteral("Dual-sided"));
        dualSided->setChecked(false);
        QVERIFY(e.discs().first().descriptionSideB.isEmpty());
        QVERIFY(!e.discs().first().dualSided);
        dualSided->setChecked(true);
        QCOMPARE(e.discs().first().descriptionSideB, QStringLiteral("Bonus"));
    }
};

int main(int argc, char* argv[])
{
#ifndef Q_OS_WIN
    // Linux CI and package builds have no display. On Windows the native
    // platform always works, and windeployqt ships no other plugin.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    QApplication app(argc, argv);
    TestDiscsEditor test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_discs_editor.moc"

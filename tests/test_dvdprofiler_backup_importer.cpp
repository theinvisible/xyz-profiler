#include "importers/ImporterFactory.h"
#include "importers/dvdprofiler/DvdProfilerBackupImporter.h"

#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>
#include <QtEndian>

using xyz::DvdProfilerBackupImporter;
using xyz::Importer;
using xyz::ImportNote;
using xyz::Movie;

namespace {

// Builds .dpb files from scratch, so the tests need no real collection. All
// strings are raw windows-1252 bytes; \xff is DP4's part separator.
class BackupBuilder {
public:
    using Fields = QList<std::pair<quint16, QByteArray>>;

    static QByteArray u16(quint16 v) { v = qToLittleEndian(v); return {reinterpret_cast<char*>(&v), 2}; }
    static QByteArray u32(quint32 v) { v = qToLittleEndian(v); return {reinterpret_cast<char*>(&v), 4}; }
    static QByteArray str(const QByteArray& s) { return u16(quint16(s.size())) + s; }

    void add(const QByteArray& id, const QByteArray& title, const Fields& fields = {},
             const QByteArray& front = {}, const QByteArray& back = {},
             const QByteArray& mediaType = "4")
    {
        ++m_count;
        m_titles += str(title);
        m_records += u16(1) + str(id) + u16(0x85) + str(mediaType) + u16(0x01) + str(title);
        for (const auto& [tag, value] : fields) m_records += u16(tag) + str(value);
        m_records += u16(0);
        m_images += image(front) + image(back);
    }

    QByteArray payload(bool withImages = true) const
    {
        // The middle section is opaque to the importer. This one contains bytes
        // that look like the start of a record.
        const QByteArray middle = u32(7) + u16(1) + str("decoy") + u16(0x85) + str("4") + u32(0xFFFF);
        return m_titles + middle + m_records + (withImages ? m_images : QByteArray());
    }
    QByteArray file(const QByteArray& payload) const
    {
        const QByteArray header = u32(0) + u32(0x15) + QByteArray(8, '\x40') + u32(m_count)
                                + QByteArray(10, '\x01');
        return header + qCompress(payload).sliced(4);   // drop Qt's size prefix
    }
    QByteArray file() const { return file(payload()); }

private:
    static QByteArray image(const QByteArray& bytes)
    {
        return bytes.isEmpty() ? QByteArray(1, '\0') : QByteArray(1, '\x01') + u32(bytes.size()) + bytes;
    }
    quint32    m_count = 0;
    QByteArray m_titles, m_records, m_images;
};

Importer::Result import(const BackupBuilder& b) { return DvdProfilerBackupImporter().importData(b.file()); }

Movie importOne(const QByteArray& id, const BackupBuilder::Fields& fields,
                const QByteArray& mediaType = "4")
{
    BackupBuilder b;
    b.add(id, "Title", fields, {}, {}, mediaType);
    const auto r = import(b);
    return r.ok && r.movies.size() == 1 ? r.movies.first() : Movie();
}

const ImportNote* findNote(const QList<ImportNote>& notes, const QString& field)
{
    for (const auto& n : notes)
        if (n.field == field) return &n;
    return nullptr;
}

} // namespace

class TestDvdProfilerBackupImporter : public QObject {
    Q_OBJECT

private slots:
    void readsBasicFields()
    {
        const Movie m = importOne("4013549274180.5", {
            {0x75, "Original"}, {0x3a, "Special Edition"}, {0x02, "2009"}, {0x03, "11/27/2009"},
            {0x04, "93"}, {0x0a, "6"}, {0x0b, "17"}, {0x0c, "0"}, {0x81, "0"}, {0xa4, "5"},
            {0xa5, "-1"}, {0x0e, "11"}, {0x91, "16"}, {0x92, "0"}, {0x93, "2"}, {0x13, "1.85"},
            {0x63, "1"}, {0xa8, "8"}, {0xa9, "1"}, {0x37, "29.90"}, {0x64, "10"},
            {0x2e, "08/09/2012"}, {0x2f, "13:29:00"}, {0x1b, "True"}, {0x1c, "False"},
            {0x2c, "\x80uro \x96\r\nM\xf6rder"}, {0x41, "134"}, {0x48, "01/14/2010"}, {0x69, "True"}});

        QCOMPARE(m.idMetadata.base, QStringLiteral("4013549274180"));
        QCOMPARE(m.idMetadata.localityDescription, QStringLiteral("Germany"));
        QCOMPARE(m.idMetadata.type, QStringLiteral("UPCEAN"));
        QCOMPARE(m.upc, QStringLiteral("4-013549-274180"));
        QCOMPARE(m.originalTitle, QStringLiteral("Original"));
        QCOMPARE(m.releaseDate, QDate(2009, 11, 27));
        QCOMPARE(m.runningTimeMinutes, 93);
        QCOMPARE(m.genres, QStringList({QStringLiteral("Comedy"), QStringLiteral("Romance")}));
        QCOMPARE(m.countriesOfOrigin, QStringList({QStringLiteral("United States"), QStringLiteral("Germany")}));
        QCOMPARE(m.caseType, QStringLiteral("HD Slim"));
        QCOMPARE(m.rating.value, QStringLiteral("FSK-16"));
        QCOMPARE(m.regions, QStringList{QStringLiteral("B")});
        QCOMPARE(m.videoFormat.videoStandard, QStringLiteral("PAL"));
        QCOMPARE(m.srp.value, QStringLiteral("29.9"));
        QCOMPARE(m.srp.denominationType, QStringLiteral("EUR"));
        QCOMPARE(m.profileTimestamp, QDateTime(QDate(2012, 8, 9), QTime(13, 29), QTimeZone::UTC));
        QCOMPARE(m.features, QStringList{QStringLiteral("SceneAccess")});
        QCOMPARE(m.overview, QString::fromUtf8("€uro –\nMörder"));    // windows-1252, not Latin-1
        QCOMPARE(m.membership.type, QStringLiteral("Owned"));
        QCOMPARE(m.lockedFields, QStringList{QStringLiteral("SRP")});
    }

    void decodesIds_data()
    {
        QTest::addColumn<QByteArray>("id");
        QTest::addColumn<QString>("base");
        QTest::addColumn<int>("variant");
        QTest::addColumn<QString>("upc");
        QTest::newRow("us upc")       << QByteArray("043396359901") << "043396359901" << 0 << "043396-359901";
        QTest::newRow("disc id")      << QByteArray("I2D617DB2D5474DAB.5") << "I2D617DB2D5474DAB" << 0
                                      << "Disc ID: 2D61-7DB2-D547-4DAB";
        QTest::newRow("disc variant") << QByteArray("VV5LGNRCML8T6QB02.5") << "I2D617DB2D5474DAB" << 2
                                      << "Disc ID: 2D61-7DB2-D547-4DAB";
        QTest::newRow("upc variant")  << QByteArray("VDA18OI0CN6T80001.5") << "5051890197375" << 1
                                      << "5-051890-197375";
    }
    void decodesIds()
    {
        QFETCH(QByteArray, id);
        const Movie m = importOne(id, {});
        QCOMPARE(m.id, QString::fromLatin1(id));
        QTEST(m.idMetadata.base, "base");
        QTEST(m.idMetadata.variantNum, "variant");
        QTEST(m.upc, "upc");
    }

    void readsCastWithQuotesAndHeadings()
    {
        const Movie m = importOne("1.5", {
            {0x9d, "135"},
            {0x2d, "Brian\"~Astro~\"Bradley\"Voice of \"Mother\"\xff""1974\xff""Astro \"B\"\xffYNN"},
            {0x2d, "\"\"\"\xff""0\xff""Deutsche Stimmen\xffNNN"},
            {0x2d, "\"\"\"\xff""0\xffGroup\xffNNN"},
            {0x2d, "Ann\"\"Lee\"\xff""0\xff\xffNYN"},
            {0x2d, "\"\"\"\xff""0\xff\xffNNN"}});
        QCOMPARE(m.actors.size(), 5);
        QCOMPARE(m.actors[0].middleName, QStringLiteral("\"Astro\""));
        QCOMPARE(m.actors[0].lastName, QStringLiteral("Bradley"));
        QCOMPARE(m.actors[0].role, QStringLiteral("Voice of \"Mother\""));
        QCOMPARE(m.actors[0].creditedAs, QStringLiteral("Astro \"B\""));
        QCOMPARE(m.actors[0].birthYear, 1974);
        QVERIFY(m.actors[0].voice && !m.actors[0].uncredited && !m.actors[0].isDivider());
        QCOMPARE(m.actors[1].dividerType, QStringLiteral("Episode"));
        QCOMPARE(m.actors[1].role, QStringLiteral("Deutsche Stimmen"));
        QVERIFY(m.actors[1].creditedAs.isEmpty());
        QCOMPARE(m.actors[2].dividerType, QStringLiteral("Group"));
        QVERIFY(m.actors[3].uncredited);
        QCOMPARE(m.actors[4].dividerType, QStringLiteral("EndDiv"));
    }

    void readsCrew()
    {
        const Movie m = importOne("1.5", {
            {0x9e, "3"},
            {0x6b, "\"\"7\"255\"\xff""0\xffRIOT\xff"},
            {0x6b, "Lara\"Shapiro\"1\"2\"~DJ~\xff""1960\xff\xff"}});
        QCOMPARE(m.credits.size(), 2);
        QCOMPARE(m.credits[0].dividerType, QStringLiteral("Group"));
        QCOMPARE(m.credits[0].role, QStringLiteral("RIOT"));
        QCOMPARE(m.credits[0].creditType, QStringLiteral("Art"));
        QCOMPARE(m.credits[1].middleName, QStringLiteral("\"DJ\""));
        QCOMPARE(m.credits[1].creditType, QStringLiteral("Writing"));
        QCOMPARE(m.credits[1].role, QStringLiteral("Writer"));
        QCOMPARE(m.credits[1].birthYear, 1960);
    }

    void readsMediaAudioDiscsAndLoan()
    {
        const Movie m = importOne("1.5", {
            {0xb2, "3"}, {0x62, "GEI"},
            {0x99, "9;10;7"}, {0x99, "0;0;0"}, {0x99, "1;12;0"},
            {0x87, "7;Feature0;16;0419554C759706510;5;LABEL0;YNY5;Shelf2;A1"},
            {0x40, "2.5"}, {0x40, "3.5"}, {0x40, "2.5"}, {0x40, "3.5"},
            {0x4b, "David"}, {0x8b, ""}, {0x4d, "01/20/2025"}, {0x96, "\"\""},
            {0x68, "David\"\"0\"01/18/2025\"19:09:49"}}, "12");
        QCOMPARE(m.format, QStringLiteral("UHD"));      // the best disc names the set
        QCOMPARE(m.mediaTypes, QStringList({QStringLiteral("BluRay"), QStringLiteral("UHD")}));
        QVERIFY(m.videoFormat.hdr10 && m.videoFormat.dolbyVision);
        QCOMPARE(m.subtitles, QStringList({QStringLiteral("English"), QStringLiteral("German"),
                                           QStringLiteral("Italian")}));
        QCOMPARE(m.audioTracks.size(), 2);
        QCOMPARE(m.audioTracks[0].format, QStringLiteral("DTS-HD Master Audio"));
        QVERIFY(m.audioTracks[1].channels.isEmpty());
        QCOMPARE(m.discs.size(), 1);
        QCOMPARE(m.discs[0].descriptionSideA, QStringLiteral("Feature"));
        QCOMPARE(m.discs[0].discIdSideA, QStringLiteral("0419554C75970651"));
        QCOMPARE(m.discs[0].labelSideA, QStringLiteral("LABEL"));
        QVERIFY(m.discs[0].dualLayeredSideA && !m.discs[0].dualSided);
        QCOMPARE(m.discs[0].location, QStringLiteral("Shelf"));
        QCOMPARE(m.discs[0].slot, QStringLiteral("A1"));
        QVERIFY(m.boxSet.isParent);
        QCOMPARE(m.boxSet.childIds, QStringList({QStringLiteral("2.5"), QStringLiteral("3.5")}));
        QVERIFY(m.loan.loaned);
        QCOMPARE(m.loan.due, QDate(2025, 1, 20));
        QCOMPARE(m.events.size(), 1);
        QCOMPARE(m.events[0].type, QStringLiteral("Borrowed"));
    }

    void assignsCoversByPosition()
    {
        BackupBuilder b;
        b.add("1.5", "One", {}, "front1", "back1");
        b.add("2.5", "Two");
        b.add("3.5", "Three", {}, {}, "back3");
        const auto r = import(b);
        QVERIFY2(r.ok, qPrintable(r.errorString));
        QCOMPARE(r.covers.size(), 2);
        QCOMPARE(r.covers[QStringLiteral("1.5")].front, QByteArray("front1"));
        QCOMPARE(r.covers[QStringLiteral("1.5")].back, QByteArray("back1"));
        QVERIFY(r.covers[QStringLiteral("3.5")].front.isEmpty());
        QCOMPARE(r.covers[QStringLiteral("3.5")].back, QByteArray("back3"));
        QVERIFY(r.notes.isEmpty());
    }

    void dropsAllCoversWhenTheSectionDoesNotAddUp()
    {
        BackupBuilder b;
        b.add("1.5", "One", {}, "front1", "back1");
        for (const QByteArray& payload : {b.payload() + "x", b.payload().chopped(2)}) {
            const auto r = DvdProfilerBackupImporter().importData(b.file(payload));
            QVERIFY(r.ok);
            QCOMPARE(r.movies.size(), 1);
            QVERIFY(r.covers.isEmpty());
            QCOMPARE(r.notes.size(), 1);
            QCOMPARE(r.notes[0].kind, ImportNote::Kind::CoversUnreadable);
        }
    }

    void acceptsBackupWithoutImages()
    {
        BackupBuilder b;
        b.add("1.5", "One");
        const auto r = DvdProfilerBackupImporter().importData(b.file(b.payload(false)));
        QVERIFY(r.ok);
        QVERIFY(r.covers.isEmpty() && r.notes.isEmpty());
    }

    // Nothing may get lost silently.
    void reportsWhatItCannotInterpret()
    {
        BackupBuilder b;
        b.add("1.5", "One", {{0x0a, "77"}, {0x46, "some text"}, {0x5c, "False"}});
        b.add("2.5", "Two", {{0x0a, "77"}, {0x0b, "78"}, {0x42, "8"}});
        const auto r = import(b);
        const auto* genre = findNote(r.notes, QStringLiteral("Genre"));
        QVERIFY(genre);
        QCOMPARE(genre->kind, ImportNote::Kind::UnknownCode);
        QCOMPARE(genre->values, QStringList({QStringLiteral("77"), QStringLiteral("78")}));
        QCOMPARE(genre->titles, 2);
        const auto* field = findNote(r.notes, QStringLiteral("0x46"));
        QVERIFY(field);
        QCOMPARE(field->kind, ImportNote::Kind::UnknownField);
        const auto* review = findNote(r.notes, QStringLiteral("Review"));
        QVERIFY(review);
        QCOMPARE(review->kind, ImportNote::Kind::Unverified);
        QCOMPARE(r.movies[1].review.film, 8);
        QVERIFY(!findNote(r.notes, QStringLiteral("0x5c")));
    }

    void rejectsDamagedFiles()
    {
        BackupBuilder b;
        b.add("1.5", "One", {{0x2c, QByteArray(500, 'x')}});
        const QByteArray good = b.file();
        QVERIFY(!DvdProfilerBackupImporter().importData({}).ok);
        QVERIFY(!DvdProfilerBackupImporter().importData("<?xml version=\"1.0\"?><Collection></Collection>").ok);
        QVERIFY(!DvdProfilerBackupImporter().importData(good.first(good.size() / 2)).ok);
        // Truncated inside the record.
        QVERIFY(!DvdProfilerBackupImporter().importData(b.file(b.payload(false).chopped(40))).ok);
    }

    void factoryLooksAtContent()
    {
        BackupBuilder b;
        b.add("1.5", "One");
        QTemporaryDir dir;
        const auto write = [&dir](const QString& name, const QByteArray& data) {
            QFile f(dir.filePath(name));
            return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() ? f.fileName() : QString();
        };
        const QString backup = write(QStringLiteral("backup.bin"), b.file());
        const QString xml    = write(QStringLiteral("Collection.xml"), "<Collection></Collection>");
        QCOMPARE(xyz::createImporterFor(backup, {})->id(), QStringLiteral("dvdprofiler-backup"));
        QCOMPARE(xyz::createImporterFor(xml, {})->id(), QStringLiteral("dvdprofiler-xml"));
        QCOMPARE(xyz::createImporterFor(backup, {})->importFile(backup).movies.size(), 1);
    }
};

QTEST_GUILESS_MAIN(TestDvdProfilerBackupImporter)
#include "test_dvdprofiler_backup_importer.moc"

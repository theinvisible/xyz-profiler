#include "backup/TarArchive.h"
#include "backup/ZstdStream.h"

#include <QBuffer>
#include <QRandomGenerator>
#include <QTest>

using namespace xyz;

namespace {

using Files = QList<std::pair<QString, QByteArray>>;

QByteArray randomBytes(qsizetype size)
{
    QByteArray data(size, Qt::Uninitialized);
    QRandomGenerator rng(1);   // the same bytes on every run
    for (char& c : data) c = char(rng.bounded(256));
    return data;
}

QByteArray compress(const QByteArray& content)
{
    QBuffer out;
    out.open(QIODevice::WriteOnly);
    ZstdWriter writer(out);
    return writer.write(content.constData(), content.size()) && writer.finish() ? out.data() : QByteArray();
}

QByteArray pack(const Files& files)
{
    QBuffer out;
    out.open(QIODevice::WriteOnly);
    ZstdWriter stream(out);
    TarWriter  tar(stream);
    for (const auto& [name, content] : files)
        if (!tar.add(name, content)) return {};
    return tar.finish() ? out.data() : QByteArray();
}

// False if reading fails anywhere.
bool unpack(const QByteArray& data, Files& files)
{
    QBuffer in;
    in.setData(data);
    in.open(QIODevice::ReadOnly);
    ZstdReader stream(in);
    TarReader  tar(stream);
    TarReader::Entry entry;
    for (;;) {
        const auto next = tar.next(entry);
        if (next == TarReader::Next::Error) return false;
        if (next == TarReader::Next::End) return true;
        QByteArray content;
        if (!tar.readAll(content, 1 << 30)) return false;
        files.append({entry.name, content});
    }
}

} // namespace

class TestZstdTar : public QObject {
    Q_OBJECT

private slots:
    void streamRoundTrip_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("small") << QByteArray("hello");
        QTest::newRow("compressible") << QByteArray(3'000'000, 'x');
        QTest::newRow("random") << randomBytes(3'000'000);
    }
    void streamRoundTrip()
    {
        QFETCH(QByteArray, content);
        QByteArray packed = compress(content);
        QVERIFY(ZstdReader::looksLikeZstd(packed));
        QBuffer in(&packed);
        in.open(QIODevice::ReadOnly);
        ZstdReader reader(in);
        // Odd pieces, so that they never line up with the blocks inside.
        QByteArray result, piece(7919, Qt::Uninitialized);
        for (qint64 n = 1; n > 0;) {
            n = reader.read(piece.data(), piece.size());
            QVERIFY2(n >= 0, qPrintable(reader.errorString()));
            result.append(piece.constData(), n);
        }
        QCOMPARE(result, content);
    }

    void archiveRoundTrip()
    {
        const Files files = {{QStringLiteral("manifest.json"), "{}"},
                             {QStringLiteral("empty"), {}},
                             {QStringLiteral("covers/block.jpg"), QByteArray(512, 'b')},
                             {QStringLiteral("covers/big.jpg"), randomBytes(1'000'001)},
                             {QStringLiteral("covers/") + QString(93, u'n'), "long name"}};
        Files result;
        QVERIFY(unpack(pack(files), result));
        QCOMPARE(result, files);
    }

    void skipsWhatIsNotRead()
    {
        QBuffer in;
        in.setData(pack({{QStringLiteral("a"), randomBytes(700'000)}, {QStringLiteral("b"), "second"}}));
        in.open(QIODevice::ReadOnly);
        ZstdReader stream(in);
        TarReader  tar(stream);
        TarReader::Entry entry;
        QCOMPARE(tar.next(entry), TarReader::Next::Entry);
        QCOMPARE(tar.next(entry), TarReader::Next::Entry);
        QCOMPARE(entry.name, QStringLiteral("b"));
        QCOMPARE(tar.next(entry), TarReader::Next::End);
    }

    void refusesNamesThatDoNotFit()
    {
        QVERIFY(pack({{QString(101, u'n'), "x"}}).isEmpty());
        QVERIFY(pack({{QString(), "x"}}).isEmpty());
    }

    void everyTruncationIsNoticed()
    {
        const QByteArray whole = pack({{QStringLiteral("a"), randomBytes(2000)}, {QStringLiteral("b"), "x"}});
        for (qsizetype size = 0; size < whole.size(); ++size) {
            Files files;
            QVERIFY2(!unpack(whole.left(size), files), qPrintable(QString::number(size)));
        }
    }

    void everyChangedByteIsNoticed()
    {
        const Files original = {{QStringLiteral("a"), randomBytes(2000)}, {QStringLiteral("b"), "x"}};
        const QByteArray whole = pack(original);
        for (qsizetype i = 0; i < whole.size(); ++i) {
            QByteArray damaged = whole;
            damaged[i] = char(damaged[i] ^ 0x10);
            Files files;
            // A few header bits have no meaning; then the content must be right.
            if (unpack(damaged, files)) QVERIFY2(files == original, qPrintable(QString::number(i)));
        }
    }

    void appendedDataIsNoticed()
    {
        const QByteArray whole = pack({{QStringLiteral("a"), "x"}});
        Files files;
        QVERIFY(!unpack(whole + "more", files));
        QVERIFY(!unpack(whole + whole, files));
    }

    void otherContentIsNoticed()
    {
        Files files;
        QVERIFY(!unpack({}, files));
        QVERIFY(!unpack(QByteArray("PK\x03\x04 something else"), files));
        QVERIFY(!unpack(compress(QByteArray(2048, 'x')), files));   // zstd, but no tar
        QVERIFY(!unpack(compress({}), files));
    }

    void stopsWhenAsked()
    {
        QBuffer source;
        source.setData(randomBytes(2'000'000));
        source.open(QIODevice::ReadOnly);
        QBuffer out;
        out.open(QIODevice::WriteOnly);
        ZstdWriter stream(out);
        TarWriter  tar(stream);
        int calls = 0;
        QVERIFY(!tar.add(QStringLiteral("a"), source, source.size(), [&](qint64) { return ++calls < 2; }));
        QCOMPARE(calls, 2);
    }

    void sourceShorterThanAnnounced()
    {
        QBuffer source;
        source.setData("short");
        source.open(QIODevice::ReadOnly);
        QBuffer out;
        out.open(QIODevice::WriteOnly);
        ZstdWriter stream(out);
        TarWriter  tar(stream);
        QVERIFY(!tar.add(QStringLiteral("a"), source, 100));
        QVERIFY(!tar.errorString().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestZstdTar)
#include "test_zstd_tar.moc"

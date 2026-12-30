#include "DvdProfilerBackupImporter.h"

#include "DvdProfilerBackupTables.h"
#include "domain/MediaFormat.h"

#include <QByteArray>
#include <QFile>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QTimeZone>
#include <QtEndian>

#include <algorithm>
#include <optional>

// File layout (all integers little endian, strings = u16 length + windows-1252)
//
//   u32 0 | u32 version | f64 creation time | u32 title count | u8 flags[10]
//   zlib stream up to the end of the file, containing:
//     title count x string            "Title: Edition", in record order
//     media types, users, cast/crew name tables, report and layout files,
//     plug-in settings                all irrelevant here
//     title count x record            u16 1, string id, {u16 tag, string value}*, u16 0
//     title count x 2 x image         u8 present [, u32 size, bytes]   front, back
//
// The irrelevant part in the middle varies with the user's DP4 setup, so it is
// not parsed. Instead the start of the records is searched: a position from
// which exactly `title count` well-formed records follow is unambiguous.
//
// Record values are all text: numbers in decimal, "True"/"False", dates as
// MM/DD/YYYY and times as HH:MM:SS (UTC). A tag may repeat (cast, crew, discs).

namespace xyz {
namespace {

constexpr qsizetype kHeaderSize      = 30;
constexpr qsizetype kTitleCountPos   = 16;
constexpr quint32   kMaxTitles       = 1'000'000;
constexpr quint16   kFirstRecordTag  = 0x85;    // every record opens with the media type
constexpr int       kMaxIdLength     = 64;

// Cast, crew and history entries pack several parts into one value: names are
// separated by double quotes, what follows them by 0xFF. A double quote inside a
// name is therefore written as "~"; roles and credited names keep theirs.
constexpr QChar kSep{0x00FF};

// ---------------------------------------------------------------------------
// Low-level reading
// ---------------------------------------------------------------------------

// Qt only decodes windows-1252 when built with ICU, which the Windows binaries
// are not. It is Latin-1 except for this block.
QString decodeCp1252(const char* data, qsizetype size)
{
    static constexpr char16_t kHigh[32] = {
        0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
        0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
    };
    QString out = QString::fromLatin1(data, size);
    for (QChar& c : out)
        if (c.unicode() >= 0x80 && c.unicode() < 0xA0) c = QChar(kHigh[c.unicode() - 0x80]);
    return out;
}

// Bounds-checked cursor. After the first read past the end, `ok` stays false
// and every further read returns an empty value.
class Reader {
public:
    explicit Reader(const QByteArray& data, qsizetype pos = 0) : m_data(data), m_pos(pos) {}

    bool      ok()    const { return m_ok; }
    qsizetype pos()   const { return m_pos; }
    bool      atEnd() const { return m_pos == m_data.size(); }

    quint8  u8()  { return readInt<quint8>(); }
    quint16 u16() { return readInt<quint16>(); }
    quint32 u32() { return readInt<quint32>(); }

    QByteArrayView bytes(qsizetype size)
    {
        if (!take(size)) return {};
        return QByteArrayView(m_data).sliced(m_pos - size, size);
    }
    QByteArrayView rawString() { return bytes(u16()); }
    QString string()
    {
        const QByteArrayView raw = rawString();
        // Line ends as the XML parser delivers them.
        return decodeCp1252(raw.data(), raw.size()).replace(QLatin1String("\r\n"), QLatin1String("\n"));
    }

private:
    bool take(qsizetype size)
    {
        if (!m_ok || size > m_data.size() - m_pos) { m_ok = false; return false; }
        m_pos += size;
        return true;
    }
    template <typename T> T readInt()
    {
        if (!take(sizeof(T))) return 0;
        return qFromLittleEndian<T>(m_data.constData() + m_pos - sizeof(T));
    }

    const QByteArray& m_data;
    qsizetype         m_pos;
    bool              m_ok = true;
};

// Skips one record; false if there is no well-formed record at the cursor.
bool skipRecord(Reader& r)
{
    if (r.u16() != 1) return false;
    const auto id = r.rawString();
    if (!r.ok() || id.isEmpty() || id.size() > kMaxIdLength) return false;
    if (r.u16() != kFirstRecordTag) return false;
    do {
        r.rawString();
    } while (r.ok() && r.u16() != 0);
    return r.ok();
}

// `firstTitle` is the first entry of the title list ("Title: Edition"); it
// guards against a chance match in collections of only a few titles.
std::optional<qsizetype> findRecords(const QByteArray& data, qsizetype from, quint32 count,
                                     QByteArrayView firstTitle)
{
    for (qsizetype pos = data.indexOf(QByteArrayView("\x01\x00", 2), from); pos >= 0;
         pos = data.indexOf(QByteArrayView("\x01\x00", 2), pos + 1)) {
        Reader first(data, pos);
        if (!skipRecord(first)) continue;

        Reader fields(data, pos);
        fields.u16();
        fields.rawString();
        QByteArrayView title;
        while (const quint16 tag = fields.u16()) {
            const auto value = fields.rawString();
            if (tag == 0x01) { title = value; break; }
        }
        if (title.isEmpty() || !firstTitle.startsWith(title)) continue;

        Reader all(data, pos);
        quint32 n = 0;
        while (n < count && skipRecord(all)) ++n;
        if (n == count) return pos;
    }
    return std::nullopt;
}

// Splits "12;Main Feature0;16;…" style values: a decimal length, a semicolon,
// then that many characters.
class CountedParts {
public:
    explicit CountedParts(QStringView text) : m_text(text) {}
    QString next()
    {
        const qsizetype sep = m_text.indexOf(u';');
        bool ok = false;
        const int size = sep > 0 ? m_text.first(sep).toInt(&ok) : 0;
        if (!ok || size < 0 || size > m_text.size() - sep - 1) { m_text = {}; return {}; }
        const QString part = m_text.sliced(sep + 1, size).toString();
        m_text = m_text.sliced(sep + 1 + size);
        return part;
    }
    QStringView take(qsizetype size)
    {
        const QStringView part = m_text.first(std::min(size, m_text.size()));
        m_text = m_text.sliced(part.size());
        return part;
    }

private:
    QStringView m_text;
};

// ---------------------------------------------------------------------------
// Notes
// ---------------------------------------------------------------------------

class Notes {
public:
    void beginTitle() { ++m_title; }
    void add(ImportNote::Kind kind, const QString& field, const QString& value = {})
    {
        Entry& e = m_entries[{int(kind), field}];
        if (!value.isEmpty()) e.values.insert(value);
        if (e.lastTitle != m_title) { e.lastTitle = m_title; ++e.titles; }
    }
    void unknownCode(const QString& field, int code)
    {
        add(ImportNote::Kind::UnknownCode, field, QString::number(code));
    }
    void unverified(const QString& field) { add(ImportNote::Kind::Unverified, field); }

    QList<ImportNote> toList() const
    {
        QList<ImportNote> out;
        for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
            QStringList values(it->values.cbegin(), it->values.cend());
            values.sort();
            out.append({ImportNote::Kind(it.key().first), it.key().second, values, it->titles});
        }
        return out;
    }

private:
    struct Entry { QSet<QString> values; int titles = 0; int lastTitle = -1; };
    QMap<std::pair<int, QString>, Entry> m_entries;
    int m_title = 0;
};

// ---------------------------------------------------------------------------
// Record -> Movie
// ---------------------------------------------------------------------------

class RecordMapper {
public:
    RecordMapper(QString id, QList<std::pair<quint16, QString>> fields, Notes& notes)
        : m_fields(std::move(fields)), m_notes(notes)
    {
        m_movie.id = std::move(id);
    }

    Movie map()
    {
        mapIdentity();
        mapRelease();
        mapClassification();
        mapVideo();
        mapFeatures();
        mapAudioAndSubtitles();
        mapPeople();
        mapDiscs();
        mapBoxSet();
        mapUserData();
        mapLoan();
        reportUnmapped();
        return std::move(m_movie);
    }

private:
    // ---- Field access. Every tag that is read counts as handled. ------------
    QString text(quint16 tag)
    {
        m_handled.insert(tag);
        for (const auto& [t, value] : std::as_const(m_fields))
            if (t == tag) return value;
        return {};
    }
    QStringList texts(quint16 tag)
    {
        m_handled.insert(tag);
        QStringList out;
        for (const auto& [t, value] : std::as_const(m_fields))
            if (t == tag) out << value;
        return out;
    }
    int  number(quint16 tag, int fallback = 0)
    {
        bool ok = false;
        const int n = text(tag).toInt(&ok);
        return ok ? n : fallback;
    }
    bool flag(quint16 tag) { return text(tag) == u"True"; }
    static QDate parseDate(const QString& s) { return QDate::fromString(s, QStringLiteral("MM/dd/yyyy")); }
    static QDateTime parseTimestamp(const QString& date, const QString& time)
    {
        const QDate d = parseDate(date);
        const QTime t = QTime::fromString(time, QStringLiteral("HH:mm:ss"));
        return d.isValid() && t.isValid() ? QDateTime(d, t, QTimeZone::UTC) : QDateTime();
    }

    // Table lookup that reports codes without a known meaning.
    QString named(const QString& field, int code, QString (*lookup)(int))
    {
        const QString name = lookup(code);
        if (name.isEmpty()) m_notes.unknownCode(field, code);
        return name;
    }

    // ---- Sections -----------------------------------------------------------
    void mapIdentity()
    {
        // "<base>.<locality>"; without a suffix the release is from the US.
        const qsizetype dot = m_movie.id.lastIndexOf(u'.');
        const QString   key = dot < 0 ? m_movie.id : m_movie.id.first(dot);
        IdMetadata&     meta = m_movie.idMetadata;
        meta.localityId          = dot < 0 ? 0 : m_movie.id.sliced(dot + 1).toInt();
        meta.localityDescription = named(QStringLiteral("Locality"), meta.localityId, dpb::localityName);
        meta.base                = key;
        if (key.startsWith(u'V')) decodeVariantId(key);

        if (meta.base.startsWith(u'I') && meta.base.size() == 17) {
            meta.type   = QStringLiteral("DiscID");
            m_movie.upc = QStringLiteral("Disc ID: %1-%2-%3-%4")
                .arg(meta.base.sliced(1, 4), meta.base.sliced(5, 4),
                     meta.base.sliced(9, 4), meta.base.sliced(13, 4));
        } else if (!meta.base.isEmpty()
                   && std::all_of(meta.base.cbegin(), meta.base.cend(),
                                  [](QChar c) { return c >= u'0' && c <= u'9'; })) {
            meta.type = QStringLiteral("UPCEAN");
            if (meta.base.size() == 13)
                m_movie.upc = meta.base.first(1) + u'-' + meta.base.sliced(1, 6) + u'-' + meta.base.sliced(7);
            else if (meta.base.size() == 12)
                m_movie.upc = meta.base.first(6) + u'-' + meta.base.sliced(6);
            else
                m_movie.upc = meta.base;
        }

        m_movie.title         = text(0x01);
        m_movie.distTrait     = text(0x3a);
        m_movie.originalTitle = text(0x75);
        m_movie.sortTitle     = text(0x66);
    }

    // Variants of a release ("V" + 14 characters + 2-digit variant number) pack
    // the original id in base 32: 5 bits length, then 4 bits per digit. Length
    // 31 marks a 16-digit disc id, whose last digit is right-aligned.
    void decodeVariantId(const QString& key)
    {
        if (key.size() != 17) return;
        QList<bool> bits;
        int lastChunk = 0;
        for (const QChar c : key.sliced(1, 14)) {
            const int v = c.isDigit() ? c.unicode() - u'0'
                        : c >= u'A' && c <= u'V' ? c.unicode() - u'A' + 10 : -1;
            if (v < 0) return;
            for (int b = 4; b >= 0; --b) bits << bool(v >> b & 1);
            lastChunk = v;
        }
        const auto chunk = [&bits](int from, int size) {
            int v = 0;
            for (int i = 0; i < size; ++i) v = v << 1 | int(bits[from + i]);
            return v;
        };
        const int  length = chunk(0, 5);
        const bool discId = length == 31;
        const int  digits = discId ? 16 : length;
        if (digits > 16) return;

        QString base = discId ? QStringLiteral("I") : QString();
        for (int i = 0; i < digits; ++i) {
            const int v = i == 15 ? lastChunk & 0xF : chunk(5 + 4 * i, 4);
            base += QString::number(v, 16).toUpper();
        }
        m_movie.idMetadata.base       = base;
        m_movie.idMetadata.variantNum = key.last(2).toInt();
    }

    void mapRelease()
    {
        m_movie.productionYear     = number(0x02);
        m_movie.releaseDate        = parseDate(text(0x03));
        m_movie.runningTimeMinutes = number(0x04);
        m_movie.overview           = text(0x2c);
        m_movie.easterEggs         = text(0x5b);
        m_movie.profileTimestamp   = parseTimestamp(text(0x2e), text(0x2f));
        m_movie.lastEdited         = parseTimestamp(text(0x5a), text(0x89));

        appendNonEmpty(m_movie.studios, {text(0x06), text(0x07), text(0x08)});
        appendNonEmpty(m_movie.mediaCompanies, texts(0x8c));
        for (const quint16 tag : {0x81, 0xa4, 0xa5}) {
            const int code = number(tag, -1);
            if (code < 0) continue;
            appendNonEmpty(m_movie.countriesOfOrigin,
                           {named(QStringLiteral("Country"), code, dpb::localityName)});
        }
    }

    void mapClassification()
    {
        for (const quint16 tag : {0x0a, 0x0b, 0x0c, 0x8d, 0x8e}) {
            const int code = number(tag);
            if (code == 0) continue;
            if (tag >= 0x8d) m_notes.unverified(QStringLiteral("Genre 4/5"));
            appendNonEmpty(m_movie.genres, {named(QStringLiteral("Genre"), code, dpb::genreName)});
        }

        RatingInfo& rating = m_movie.rating;
        const int system = number(0x90);
        if (system != 0) m_notes.unverified(QStringLiteral("Rating system"));
        rating.age     = number(0x91);
        rating.variant = number(0x92);
        rating.details = text(0x94);
        rating.system  = dpb::ratingSystemName(m_movie.idMetadata.localityId, system);
        rating.value   = dpb::ratingName(m_movie.idMetadata.localityId, system,
                                         rating.age, rating.variant);
        if (rating.value.isEmpty() && (rating.age != 0 || rating.variant != 0)) {
            m_notes.add(ImportNote::Kind::UnknownCode, QStringLiteral("Rating"),
                        QStringLiteral("%1/%2/%3/%4").arg(m_movie.idMetadata.localityId)
                            .arg(system).arg(rating.age).arg(rating.variant));
        }

        if (const int code = number(0x0e))
            m_movie.caseType = named(QStringLiteral("Case type"), code, dpb::caseTypeName);
        m_movie.caseSlipCover = flag(0x8a);

        // Media types are a bit set; like in the XML import, the first one is the
        // primary format.
        const int media = number(0x85);
        const char* const names[] = {"DVD", "HDDVD", "BluRay", "UltraHD"};
        for (int bit = 0; bit < 4; ++bit) {
            if (media & 1 << bit)
                m_movie.mediaTypes << canonicalMediaFormat(QString::fromLatin1(names[bit]));
        }
        if (!m_movie.mediaTypes.isEmpty()) m_movie.format = m_movie.mediaTypes.first();
        if (media == 0 || media > 0xF) m_notes.unknownCode(QStringLiteral("Media type"), media);

        if (const int code = number(0x93)) {
            if      (code == 2) m_movie.regions << QStringLiteral("B");
            else if (code == 4) m_movie.regions << QStringLiteral("A") << QStringLiteral("B");
            else                m_notes.unknownCode(QStringLiteral("Blu-ray region"), code);
        }
        appendNonEmpty(m_movie.regions, texts(0x60));
    }

    void mapVideo()
    {
        VideoFormat& v = m_movie.videoFormat;
        v.aspectRatio     = text(0x13);
        v.letterBox       = flag(0x15);
        v.panAndScan      = flag(0x16);
        v.fullFrame       = flag(0x17);
        v.enhancedFor16x9 = flag(0x18);
        v.dualSided       = flag(0x19);
        v.dualLayered     = flag(0x1a);
        if (v.dualSided) m_notes.unverified(QStringLiteral("Dual-sided"));

        switch (const int standard = number(0x63)) {
        case 0:  v.videoStandard = QStringLiteral("NTSC"); break;
        case 1:  v.videoStandard = QStringLiteral("PAL");  break;
        default: m_notes.unknownCode(QStringLiteral("Video standard"), standard);
        }

        const int color = number(0xa8);
        if      (color & 8)  v.colorMode = QStringLiteral("Color");
        else if (color & 16) v.colorMode = QStringLiteral("BlackAndWhite");
        else if (color & 32) v.colorMode = QStringLiteral("Colorized");
        else if (color & 64) v.colorMode = QStringLiteral("Mixed");

        const int dims = number(0xa9);
        if      (dims & 1) v.dimensions = QStringLiteral("2D");
        else if (dims & 2) v.dimensions = QStringLiteral("3DAnaglyph");
        else if (dims & 4) v.dimensions = QStringLiteral("3DBluRay");

        const int range = number(0xb2);
        v.hdr10       = range & 1;
        v.dolbyVision = range & 2;
    }

    void mapFeatures()
    {
        // In the order of the XML export.
        static constexpr struct { quint16 tag; const char* name; } kFeatures[] = {
            {0x1b, "SceneAccess"}, {0x1c, "Commentary"}, {0x1d, "Trailer"},
            {0x6d, "PhotoGallery"}, {0x1e, "DeletedScenes"}, {0x1f, "MakingOf"},
            {0x20, "ProductionNotes"}, {0x21, "Game"}, {0x38, "DVDROMContent"},
            {0x39, "MultiAngle"}, {0x3b, "MusicVideos"}, {0x82, "Interviews"},
            {0x83, "StoryboardComparisons"}, {0x84, "Outtakes"},
            {0x5d, "ClosedCaptioned"}, {0x5e, "THXCertified"}, {0x97, "PIP"},
            {0x98, "BDLive"}, {0xa1, "BonusTrailers"}, {0xa2, "DigitalCopy"},
            {0xad, "DBOX"}, {0xae, "CineChat"}, {0xb0, "PlayAll"}, {0xaf, "MovieIQ"},
        };
        for (const auto& f : kFeatures) {
            if (!flag(f.tag)) continue;
            m_movie.features << QString::fromLatin1(f.name);
            if (f.tag == 0xae || f.tag == 0xb0) m_notes.unverified(m_movie.features.last());
        }
        m_movie.otherFeatures = text(0x22);
    }

    void mapAudioAndSubtitles()
    {
        for (const QString& value : texts(0x99)) {      // "content;format;channels"
            const QStringList codes = value.split(u';');
            if (codes.size() != 3 || value == u"0;0;0") continue;
            const auto name = [&](int part, const QString& field, QString (*lookup)(int)) {
                const int code = codes[part].toInt();
                return code == 0 ? QString() : named(field, code, lookup);
            };
            AudioTrack track;
            track.content  = name(0, QStringLiteral("Audio language"), dpb::audioContentName);
            track.format   = name(1, QStringLiteral("Audio format"), dpb::audioFormatName);
            track.channels = name(2, QStringLiteral("Audio channels"), dpb::audioChannelsName);
            m_movie.audioTracks << track;
        }

        QString letters = text(0x62);
        std::sort(letters.begin(), letters.end());
        for (const QChar c : std::as_const(letters)) {
            const QString name = dpb::subtitleName(c);
            if (name.isEmpty())
                m_notes.add(ImportNote::Kind::UnknownCode, QStringLiteral("Subtitle language"), QString(c));
            else
                m_movie.subtitles << name;
        }
    }

    static QString unquote(QString s) { return s.replace(u'~', u'"'); }

    // Cuts `count` 0xFF-separated parts off the end. Starting at the back keeps
    // a genuine "ÿ" in a name or role intact.
    static QStringList cutFromEnd(QString& s, int count)
    {
        QStringList parts;
        for (int i = 0; i < count; ++i) {
            const qsizetype sep = s.lastIndexOf(kSep);
            if (sep < 0) return {};
            parts.prepend(s.sliced(sep + 1));
            s.truncate(sep);
        }
        return parts;
    }

    // Splits at the first `count` quotes; later quotes belong to the last part.
    static QStringList splitAtQuotes(const QString& s, int count)
    {
        QStringList parts;
        qsizetype from = 0;
        for (int i = 0; i < count; ++i) {
            const qsizetype quote = s.indexOf(u'"', from);
            if (quote < 0) return {};
            parts << s.sliced(from, quote - from);
            from = quote + 1;
        }
        parts << s.sliced(from);
        return parts;
    }

    void mapPeople()
    {
        // One character per heading, in list order.
        const QString castDividers = text(0x9d);
        const QString crewDividers = text(0x9e);
        int nextCastDivider = 0;
        int nextCrewDivider = 0;

        for (QString value : texts(0x2d)) {
            // first"middle"last"role <FF> birth year <FF> credited as <FF> VUP
            const QStringList tail = cutFromEnd(value, 3);
            const QStringList head = splitAtQuotes(value, 3);
            if (tail.isEmpty() || head.isEmpty()) {
                m_notes.add(ImportNote::Kind::UnknownField, QStringLiteral("Cast entry"));
                continue;
            }
            Person p;
            p.firstName  = unquote(head[0]);
            p.middleName = unquote(head[1]);
            p.lastName   = unquote(head[2]);
            p.role       = head[3];
            p.birthYear  = tail[0].toInt();
            p.creditedAs = tail[1];
            p.voice      = tail[2].size() > 0 && tail[2][0] == u'Y';
            p.uncredited = tail[2].size() > 1 && tail[2][1] == u'Y';
            p.puppeteer  = tail[2].size() > 2 && tail[2][2] == u'Y';
            if (isNameless(p)) p = divider(p.creditedAs, castDividers, nextCastDivider++);
            m_movie.actors << p;
        }

        for (QString value : texts(0x6b)) {
            // first"last"type"subtype"middle <FF> birth year <FF> credited as <FF>
            const QStringList tail = cutFromEnd(value, 3);
            const QStringList head = splitAtQuotes(value, 4);
            if (tail.isEmpty() || head.isEmpty()) {
                m_notes.add(ImportNote::Kind::UnknownField, QStringLiteral("Crew entry"));
                continue;
            }
            Person p;
            p.firstName  = unquote(head[0]);
            p.middleName = unquote(head[4]);
            p.lastName   = unquote(head[1]);
            p.birthYear  = tail[0].toInt();
            p.creditedAs = tail[1];
            if (isNameless(p)) {
                p = divider(p.creditedAs, crewDividers, nextCrewDivider++);
                p.creditType = dpb::creditRole(head[2].toInt(), 0).type;
                m_movie.credits << p;
                continue;
            }
            const auto role = dpb::creditRole(head[2].toInt(), head[3].toInt());
            p.creditType = role.type;
            p.role       = role.subtype;
            if (role.type.isEmpty())
                m_notes.add(ImportNote::Kind::UnknownCode, QStringLiteral("Crew role"),
                            head[2] + u'/' + head[3]);
            m_movie.credits << p;
        }
    }

    // Headings ("Deutsche Stimmen") are entries without a name; the caption
    // takes the place of the credited name.
    static bool isNameless(const Person& p)
    {
        return p.firstName.isEmpty() && p.middleName.isEmpty() && p.lastName.isEmpty();
    }
    static Person divider(const QString& caption, const QString& kinds, int index)
    {
        const QChar kind = index < kinds.size() ? kinds[index] : QChar();
        Person p;
        p.role        = caption;
        p.dividerType = kind == u'1' ? QStringLiteral("Episode")
                      : kind == u'5' || caption.isEmpty() ? QStringLiteral("EndDiv")
                                                         : QStringLiteral("Group");
        return p;
    }

    void mapDiscs()
    {
        for (const QString& value : texts(0x87)) {
            CountedParts parts(value);
            Disc d;
            d.descriptionSideA = parts.next();
            d.descriptionSideB = parts.next();
            d.discIdSideA      = parts.next();
            d.discIdSideB      = parts.next();
            d.labelSideA       = parts.next();
            d.labelSideB       = parts.next();
            // Layers of side A and B; the third flag is "Y" on every
            // single-sided reference disc.
            const QStringView flags = parts.take(3);
            if (flags.size() == 3) {
                d.dualLayeredSideA = flags[0] == u'Y';
                d.dualLayeredSideB = flags[1] == u'Y';
                d.dualSided        = flags[2] == u'N';
                if (d.dualSided) m_notes.unverified(QStringLiteral("Dual-sided"));
            }
            d.location = parts.next();
            d.slot     = parts.next();
            m_movie.discs << d;
        }
    }

    void mapBoxSet()
    {
        for (const QString& parent : texts(0x3f))
            if (!parent.isEmpty()) m_movie.boxSet.parentId = parent;
        // The list of contents is written twice.
        appendNonEmpty(m_movie.boxSet.childIds, texts(0x40));
        m_movie.boxSet.childIds.removeDuplicates();
        m_movie.boxSet.isParent = !m_movie.boxSet.childIds.isEmpty();
    }

    MonetaryAmount amount(quint16 valueTag, quint16 currencyTag, const QString& field)
    {
        MonetaryAmount out;
        QString value = text(valueTag);
        if (value.contains(u'.')) {     // "30.00" -> "30", as in the XML export
            while (value.endsWith(u'0')) value.chop(1);
            if (value.endsWith(u'.')) value.chop(1);
        }
        out.value = value;
        const int  code     = number(currencyTag);
        const auto currency = dpb::currency(code);
        out.denominationType        = currency.type;
        out.denominationDescription = currency.description;
        if (currency.type.isEmpty() && !value.isEmpty() && value != u"0")
            m_notes.unknownCode(field, code);
        return out;
    }

    void mapUserData()
    {
        m_movie.collectionNumber = number(0x41);
        m_movie.srp              = amount(0x37, 0x64, QStringLiteral("SRP currency"));
        m_movie.purchase.price   = amount(0x47, 0x65, QStringLiteral("Purchase currency"));
        if (!m_movie.purchase.price.value.isEmpty() && m_movie.purchase.price.value != u"0")
            m_notes.unverified(QStringLiteral("Purchase price"));
        m_movie.purchase.date    = parseDate(text(0x48));

        // Collection types as in the plug-in interface: 1 owned, 2 ordered,
        // 3 wish list, 4+ user-defined.
        const int type = number(0x4a, 1);
        if (type != 1) m_notes.unverified(QStringLiteral("Collection type"));
        m_movie.membership.type = type == 1 ? QStringLiteral("Owned")
                                : type == 2 ? QStringLiteral("Ordered")
                                : type == 3 ? QStringLiteral("Wishlist")
                                            : QStringLiteral("Custom %1").arg(type - 3);
        m_movie.membership.isPartOfOwnedCollection = type != 2 && type != 3;
        if (type > 3) m_notes.unknownCode(QStringLiteral("Collection type"), type);

        m_movie.countAs = number(0x9c, 1);
        if (m_movie.countAs != 1) m_notes.unverified(QStringLiteral("Count as"));

        m_movie.review.film   = number(0x42);
        m_movie.review.video  = number(0x43);
        m_movie.review.audio  = number(0x44);
        m_movie.review.extras = number(0x45);
        const Review& r = m_movie.review;
        if (r.film || r.video || r.audio || r.extras) m_notes.unverified(QStringLiteral("Review"));

        if (flag(0x69)) m_movie.lockedFields << QStringLiteral("SRP");
        m_movie.mediaBanners.front = bannerMode(number(0x9f));
        m_movie.mediaBanners.back  = bannerMode(number(0xa0));
    }

    static QString bannerMode(int code)
    {
        return code == 2 ? QStringLiteral("Automatic")
             : code == 1 ? QStringLiteral("Off") : QStringLiteral("On");
    }

    void mapLoan()
    {
        // 0x8b (the borrower's last name) is only written for lent titles.
        m_movie.loan.loaned = !texts(0x8b).isEmpty();
        if (m_movie.loan.loaned) {
            m_movie.loan.userFirstName = text(0x4b);
            m_movie.loan.userLastName  = text(0x8b);
            m_movie.loan.due           = parseDate(text(0x4d));
            if (!m_movie.loan.userLastName.isEmpty())
                m_notes.unverified(QStringLiteral("Borrower's last name"));
        }
        for (const QString& value : texts(0x68)) {      // first"last"type"date"time
            const QStringList parts = value.split(u'"');
            if (parts.size() < 5) {
                m_notes.add(ImportNote::Kind::UnknownField, QStringLiteral("History entry"));
                continue;
            }
            Event e;
            e.userFirstName = unquote(parts[0]);
            e.userLastName  = unquote(parts[1]);
            switch (const int type = parts[2].toInt()) {
            case 0:  e.type = QStringLiteral("Borrowed"); break;
            case 1:  e.type = QStringLiteral("Returned"); break;
            case 2:  e.type = QStringLiteral("Watched");  break;
            default: m_notes.unknownCode(QStringLiteral("Event type"), type);
            }
            e.timestamp = parseTimestamp(parts[3], parts[4]);
            if (parts.size() > 5)
                m_notes.add(ImportNote::Kind::UnknownField, QStringLiteral("History entry"));
            m_movie.events << e;
        }
    }

    // Everything not read above. Fields known to be derived or internal are
    // skipped; for the others any value besides the one an untouched field has
    // means that the user entered something we do not understand.
    void reportUnmapped()
    {
        static const QSet<quint16> kInternal = {
            0x31, 0x32,         // disc id checksums
            0x34, 0xb1,         // DP4 build and record version
            0x4e, 0x4f,         // internal timestamp
            0x5f,               // DVD region 0 (free); the XML export omits it too
            0x61,               // sort title without its leading article
        };
        static const QHash<quint16, QString> kDefaults = {
            {0x6e, QStringLiteral("True")},
            {0x96, QStringLiteral("\"\"")},
            {0xa6, QString(kSep)},
        };
        for (const auto& [tag, value] : std::as_const(m_fields)) {
            if (m_handled.contains(tag) || kInternal.contains(tag)) continue;
            const auto known = kDefaults.constFind(tag);
            const bool untouched = known != kDefaults.cend()
                ? value == *known
                : value.isEmpty() || value == u"0" || value == u"0.00" || value == u"False";
            if (!untouched)
                m_notes.add(ImportNote::Kind::UnknownField,
                            QStringLiteral("0x%1").arg(tag, 2, 16, QLatin1Char('0')));
        }
    }

    static void appendNonEmpty(QStringList& out, const QStringList& values)
    {
        for (const QString& v : values)
            if (!v.isEmpty()) out << v;
    }

    QList<std::pair<quint16, QString>> m_fields;
    Notes&                             m_notes;
    QSet<quint16>                      m_handled;
    Movie                              m_movie;
};

Movie readRecord(Reader& r, Notes& notes)
{
    r.u16();
    QString id = r.string();
    QList<std::pair<quint16, QString>> fields;
    while (const quint16 tag = r.u16()) fields.emplaceBack(tag, r.string());
    return RecordMapper(std::move(id), std::move(fields), notes).map();
}

// Images carry no title id, only their position. If the section does not end
// exactly at the end of the data, the assignment cannot be trusted — then no
// cover at all is better than covers on the wrong titles.
bool readCovers(Reader& r, const QList<Movie>& movies, QHash<QString, EmbeddedCover>& covers)
{
    if (r.atEnd()) return true;     // backup without images
    const auto image = [&r]() -> QByteArray {
        const quint8 present = r.u8();
        return present == 1 ? r.bytes(r.u32()).toByteArray() : QByteArray();
    };
    for (const Movie& m : movies) {
        EmbeddedCover cover;
        cover.front = image();
        cover.back  = image();
        if (!r.ok()) break;
        if (!cover.front.isEmpty() || !cover.back.isEmpty()) covers.insert(m.id, cover);
    }
    if (r.ok() && r.atEnd()) return true;
    covers.clear();
    return false;
}

Importer::Result failure(const QString& message)
{
    Importer::Result r;
    r.ok = false;
    r.errorString = message;
    return r;
}

} // namespace

bool DvdProfilerBackupImporter::looksLikeBackup(const QByteArray& head)
{
    if (head.size() <= kHeaderSize + 2) return false;
    const auto cmf = quint8(head[kHeaderSize]);
    const auto flg = quint8(head[kHeaderSize + 1]);
    return qFromLittleEndian<quint32>(head.constData()) == 0
        && (cmf & 0x0F) == 8 && (cmf * 256 + flg) % 31 == 0;    // zlib header
}

Importer::Result DvdProfilerBackupImporter::importData(const QByteArray& file)
{
    if (!looksLikeBackup(file))
        return failure(QStringLiteral("Not a DVD Profiler backup, or an unsupported version"));

    const auto count = qFromLittleEndian<quint32>(file.constData() + kTitleCountPos);
    if (count == 0 || count > kMaxTitles)
        return failure(QStringLiteral("The backup contains no titles"));

    QByteArray data;
    {
        // qUncompress() expects the unpacked size in front of the stream. It is
        // only a first guess for the buffer; most of a backup is JPEG data.
        const qsizetype packedSize = file.size() - kHeaderSize;
        QByteArray packed(qsizetype(4) + packedSize, Qt::Uninitialized);
        const qsizetype guess = packedSize + packedSize / 8 + 65536;
        qToBigEndian<quint32>(quint32(std::min<qsizetype>(guess, 0x7FFFFFFF)), packed.data());
        std::copy_n(file.constData() + kHeaderSize, packedSize, packed.data() + 4);
        data = qUncompress(packed);
    }
    if (data.isEmpty())
        return failure(QStringLiteral("The backup is damaged (cannot be unpacked)"));

    Reader titles(data);
    const QByteArrayView firstTitle = titles.rawString();
    for (quint32 i = 1; i < count && titles.ok(); ++i) titles.rawString();
    const auto start = titles.ok() ? findRecords(data, titles.pos(), count, firstTitle) : std::nullopt;
    if (!start)
        return failure(QStringLiteral("No title records found in the backup"));

    Result result;
    Notes  notes;
    Reader records(data, *start);
    result.movies.reserve(count);
    for (quint32 i = 0; i < count; ++i) {
        notes.beginTitle();
        result.movies << readRecord(records, notes);
    }
    result.notes = notes.toList();
    if (!readCovers(records, result.movies, result.covers))
        result.notes.prepend({ImportNote::Kind::CoversUnreadable, {}, {}, int(count)});
    return result;
}

Importer::Result DvdProfilerBackupImporter::importFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return failure(QStringLiteral("Cannot open %1: %2").arg(path, f.errorString()));
    return importData(f.readAll());
}

} // namespace xyz

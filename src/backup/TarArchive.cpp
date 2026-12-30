#include "TarArchive.h"

#include "ZstdStream.h"

#include <QDateTime>
#include <QIODevice>

#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

namespace xyz {
namespace {

constexpr qint64 kBlock  = 512;
constexpr qint64 kChunk  = 256 * 1024;
constexpr qint64 kMaxSize = 077777777777;   // eleven octal digits

using Block = std::array<char, kBlock>;

// Offsets and lengths of the header fields used here (POSIX ustar).
struct Field { int offset; int length; };
constexpr Field kName{0, 100}, kMode{100, 8}, kUid{108, 8}, kGid{116, 8}, kSize{124, 12},
    kMtime{136, 12}, kChecksum{148, 8}, kType{156, 1}, kMagic{257, 8}, kPrefix{345, 155};

void putOctal(Block& block, Field field, qint64 value)
{
    const QByteArray digits = QByteArray::number(value, 8).rightJustified(field.length - 1, '0');
    std::memcpy(block.data() + field.offset, digits.constData(), size_t(field.length - 1));
}

qint64 octal(const Block& block, Field field)
{
    QByteArray text(block.data() + field.offset, field.length);
    if (const auto end = text.indexOf('\0'); end >= 0) text.truncate(end);
    bool ok = false;
    const qint64 value = text.trimmed().toLongLong(&ok, 8);
    return ok ? value : -1;
}

QByteArray text(const Block& block, Field field)
{
    const char* start = block.data() + field.offset;
    return QByteArray(start, qsizetype(qstrnlen(start, size_t(field.length))));
}

// Sum of all header bytes, with the checksum field itself counted as spaces.
qint64 checksum(const Block& block)
{
    qint64 sum = 0;
    for (int i = 0; i < kBlock; ++i) {
        const bool own = i >= kChecksum.offset && i < kChecksum.offset + kChecksum.length;
        sum += own ? ' ' : static_cast<unsigned char>(block[size_t(i)]);
    }
    return sum;
}

bool isZero(const Block& block)
{
    return std::all_of(block.cbegin(), block.cend(), [](char c) { return c == 0; });
}

qint64 paddingFor(qint64 size)
{
    return (kBlock - size % kBlock) % kBlock;
}

} // namespace

// ---------------------------------------------------------------------------
// TarWriter
// ---------------------------------------------------------------------------

QString TarWriter::errorString() const
{
    return m_errorString.isEmpty() ? m_out.errorString() : m_errorString;
}

bool TarWriter::header_(const QString& name, qint64 size)
{
    const QByteArray raw = name.toUtf8();
    if (raw.isEmpty() || raw.size() > kName.length || size < 0 || size > kMaxSize) {
        m_errorString = QStringLiteral("cannot store %1").arg(name);
        return false;
    }
    Block block{};
    std::memcpy(block.data() + kName.offset, raw.constData(), size_t(raw.size()));
    putOctal(block, kMode, 0644);
    putOctal(block, kUid, 0);
    putOctal(block, kGid, 0);
    putOctal(block, kSize, size);
    putOctal(block, kMtime, QDateTime::currentSecsSinceEpoch());
    block[size_t(kType.offset)] = '0';
    std::memcpy(block.data() + kMagic.offset, "ustar\00000", size_t(kMagic.length));
    // Six digits, NUL, space.
    putOctal(block, {kChecksum.offset, 7}, checksum(block));
    block[size_t(kChecksum.offset + 7)] = ' ';
    return m_out.write(block.data(), kBlock);
}

bool TarWriter::padding_(qint64 size)
{
    const Block zeros{};
    return m_out.write(zeros.data(), paddingFor(size));
}

bool TarWriter::add(const QString& name, const QByteArray& content)
{
    return header_(name, content.size()) && m_out.write(content.constData(), content.size())
        && padding_(content.size());
}

bool TarWriter::add(const QString& name, QIODevice& source, qint64 size, const TarProgress& progress)
{
    if (!header_(name, size)) return false;
    QByteArray buffer(kChunk, Qt::Uninitialized);
    for (qint64 left = size; left > 0;) {
        const qint64 n = source.read(buffer.data(), std::min(left, kChunk));
        if (n <= 0) {
            m_errorString = n < 0 ? source.errorString()
                                  : QStringLiteral("%1 became shorter while it was read").arg(name);
            return false;
        }
        if (!m_out.write(buffer.constData(), n)) return false;
        left -= n;
        if (progress && !progress(n)) return false;
    }
    return padding_(size);
}

bool TarWriter::finish()
{
    const Block zeros{};
    return m_out.write(zeros.data(), kBlock) && m_out.write(zeros.data(), kBlock) && m_out.finish();
}

// ---------------------------------------------------------------------------
// TarReader
// ---------------------------------------------------------------------------

QString TarReader::errorString() const
{
    return m_errorString.isEmpty() ? m_in.errorString() : m_errorString;
}

TarReader::Next TarReader::fail_(const QString& message)
{
    if (m_in.errorString().isEmpty()) m_errorString = message;
    return Next::Error;
}

bool TarReader::readExactly_(char* data, qint64 size)
{
    if (m_in.read(data, size) == size) return true;
    fail_(QStringLiteral("unexpected end of archive"));
    return false;
}

bool TarReader::skipPadding_()
{
    Block block;
    const qint64 size = std::exchange(m_padding, 0);
    return size == 0 || readExactly_(block.data(), size);
}

TarReader::Next TarReader::next(Entry& entry)
{
    if (!errorString().isEmpty()) return Next::Error;
    if (copyTo(nullptr) != Copy::Done) return Next::Error;

    Block block;
    if (!readExactly_(block.data(), kBlock)) return Next::Error;
    if (isZero(block)) return finish_();

    const char type = block[size_t(kType.offset)];
    entry.size = octal(block, kSize);
    if (octal(block, kChecksum) != checksum(block) || entry.size < 0 || (type != '0' && type != '\0'))
        return fail_(QStringLiteral("invalid entry in archive"));

    const QByteArray prefix = text(block, kPrefix);
    const QByteArray name   = text(block, kName);
    entry.name = QString::fromUtf8(prefix.isEmpty() ? name : prefix + '/' + name);
    m_left    = entry.size;
    m_padding = paddingFor(entry.size);
    return Next::Entry;
}

// Reads on to the very end: only then is the checksum of the stream verified.
TarReader::Next TarReader::finish_()
{
    Block block;
    for (;;) {
        block.fill(0);
        const qint64 n = m_in.read(block.data(), kBlock);
        if (n < 0) return Next::Error;
        if (!isZero(block)) return fail_(QStringLiteral("unexpected data after the archive"));
        if (n < kBlock) return Next::End;
    }
}

TarReader::Copy TarReader::copyTo(QIODevice* target, const TarProgress& progress)
{
    QByteArray buffer(std::min(m_left, kChunk), Qt::Uninitialized);
    while (m_left > 0) {
        const qint64 n = std::min(m_left, kChunk);
        if (!readExactly_(buffer.data(), n)) return Copy::ReadError;
        m_left -= n;
        if (target && target->write(buffer.constData(), n) != n) return Copy::WriteError;
        if (progress && !progress(n)) return Copy::Stopped;
    }
    return skipPadding_() ? Copy::Done : Copy::ReadError;
}

bool TarReader::readAll(QByteArray& content, qint64 limit)
{
    if (m_left > limit) {
        fail_(QStringLiteral("entry too large"));
        return false;
    }
    content.resize(m_left);
    if (!readExactly_(content.data(), m_left)) return false;
    m_left = 0;
    return skipPadding_();
}

} // namespace xyz

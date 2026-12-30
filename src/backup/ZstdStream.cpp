#include "ZstdStream.h"

#include <QIODevice>

#include <zstd.h>

namespace xyz {
namespace {

// Covers are JPEGs and hardly shrink at any level; the database gains a little
// from a higher one, at little cost because it is small.
constexpr int kLevel = 9;

} // namespace

// ---------------------------------------------------------------------------
// ZstdWriter
// ---------------------------------------------------------------------------

ZstdWriter::ZstdWriter(QIODevice& out)
    : m_out(out), m_context(ZSTD_createCCtx()), m_buffer(qsizetype(ZSTD_CStreamOutSize()), Qt::Uninitialized)
{
    if (!m_context) return;
    ZSTD_CCtx_setParameter(m_context, ZSTD_c_compressionLevel, kLevel);
    ZSTD_CCtx_setParameter(m_context, ZSTD_c_checksumFlag, 1);
}

ZstdWriter::~ZstdWriter()
{
    ZSTD_freeCCtx(m_context);
}

bool ZstdWriter::write(const char* data, qint64 size)
{
    return run_(data, size, false);
}

bool ZstdWriter::finish()
{
    return run_(nullptr, 0, true);
}

bool ZstdWriter::run_(const char* data, qint64 size, bool end)
{
    if (!m_context) {
        m_errorString = QStringLiteral("out of memory");
        return false;
    }
    ZSTD_inBuffer in{data, size_t(size), 0};
    for (;;) {
        ZSTD_outBuffer out{m_buffer.data(), size_t(m_buffer.size()), 0};
        const size_t left = ZSTD_compressStream2(m_context, &out, &in, end ? ZSTD_e_end : ZSTD_e_continue);
        if (ZSTD_isError(left)) {
            m_errorString = QString::fromLatin1(ZSTD_getErrorName(left));
            return false;
        }
        if (m_out.write(m_buffer.constData(), qint64(out.pos)) != qint64(out.pos)) {
            m_errorString = m_out.errorString();
            return false;
        }
        if (end ? left == 0 : in.pos == in.size) return true;
    }
}

// ---------------------------------------------------------------------------
// ZstdReader
// ---------------------------------------------------------------------------

ZstdReader::ZstdReader(QIODevice& in)
    : m_in(in), m_context(ZSTD_createDCtx()), m_buffer(qsizetype(ZSTD_DStreamInSize()), Qt::Uninitialized)
{}

ZstdReader::~ZstdReader()
{
    ZSTD_freeDCtx(m_context);
}

bool ZstdReader::looksLikeZstd(const QByteArray& head)
{
    return head.startsWith(QByteArrayLiteral("\x28\xb5\x2f\xfd"));
}

qint64 ZstdReader::fail_(const QString& message)
{
    m_errorString = message;
    return -1;
}

qint64 ZstdReader::read(char* data, qint64 size)
{
    if (!m_errorString.isEmpty()) return -1;
    if (!m_context) return fail_(QStringLiteral("out of memory"));

    ZSTD_outBuffer out{data, size_t(size), 0};
    while (out.pos < out.size) {
        if (m_consumed == m_available) {
            m_consumed  = 0;
            m_available = m_in.read(m_buffer.data(), m_buffer.size());
            if (m_available < 0) return fail_(m_in.errorString());
        }
        if (m_frameDone) {
            if (m_available > 0) return fail_(QStringLiteral("unexpected data at the end"));
            break;
        }
        const bool atEnd = m_available == 0;

        ZSTD_inBuffer in{m_buffer.constData(), size_t(m_available), size_t(m_consumed)};
        const size_t before = out.pos;
        const size_t left = ZSTD_decompressStream(m_context, &out, &in);
        if (ZSTD_isError(left)) return fail_(QString::fromLatin1(ZSTD_getErrorName(left)));
        m_consumed  = qint64(in.pos);
        m_frameDone = left == 0;
        // No input left, yet the frame is not complete and nothing is pending.
        if (atEnd && !m_frameDone && out.pos == before)
            return fail_(QStringLiteral("unexpected end of file"));
    }
    return qint64(out.pos);
}

} // namespace xyz

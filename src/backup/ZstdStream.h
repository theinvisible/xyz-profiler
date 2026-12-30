#pragma once

#include <QByteArray>
#include <QString>

class QIODevice;
struct ZSTD_CCtx_s;
struct ZSTD_DCtx_s;

namespace xyz {

// Compresses into a device, block by block. The frame carries a checksum over
// the content, which ZstdReader verifies.
class ZstdWriter {
public:
    explicit ZstdWriter(QIODevice& out);
    ~ZstdWriter();
    ZstdWriter(const ZstdWriter&)            = delete;
    ZstdWriter& operator=(const ZstdWriter&) = delete;

    bool write(const char* data, qint64 size);
    // Ends the frame. Without it the output is incomplete.
    bool finish();

    QString errorString() const { return m_errorString; }

private:
    bool run_(const char* data, qint64 size, bool end);

    QIODevice&   m_out;
    ZSTD_CCtx_s* m_context;
    QByteArray   m_buffer;
    QString      m_errorString;
};

// Unpacks a single frame from a device, block by block.
class ZstdReader {
public:
    explicit ZstdReader(QIODevice& in);
    ~ZstdReader();
    ZstdReader(const ZstdReader&)            = delete;
    ZstdReader& operator=(const ZstdReader&) = delete;

    static bool looksLikeZstd(const QByteArray& head);

    // Number of bytes read; less than `size` only at the end of the content.
    // -1 if the data is damaged, cut off, or followed by something else.
    qint64 read(char* data, qint64 size);

    QString errorString() const { return m_errorString; }

private:
    qint64 fail_(const QString& message);

    QIODevice&   m_in;
    ZSTD_DCtx_s* m_context;
    QByteArray   m_buffer;
    qint64       m_available = 0;   // valid bytes in m_buffer
    qint64       m_consumed  = 0;   // of these, already decompressed
    bool         m_frameDone = false;
    QString      m_errorString;
};

} // namespace xyz

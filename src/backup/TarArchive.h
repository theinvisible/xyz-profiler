#pragma once

#include <QByteArray>
#include <QString>
#include <functional>

class QIODevice;

namespace xyz {

class ZstdReader;
class ZstdWriter;

// Called with the number of content bytes just processed; false to stop.
using TarProgress = std::function<bool(qint64 bytes)>;

// Writes plain files into a tar archive (ustar), so that a backup can be
// unpacked with standard tools as well.
class TarWriter {
public:
    explicit TarWriter(ZstdWriter& out) : m_out(out) {}

    // `name` is a relative path of at most 100 bytes.
    bool add(const QString& name, const QByteArray& content);
    // Copies exactly `size` bytes from `source`.
    bool add(const QString& name, QIODevice& source, qint64 size, const TarProgress& progress = {});
    bool finish();

    QString errorString() const;

private:
    bool header_(const QString& name, qint64 size);
    bool padding_(qint64 size);

    ZstdWriter& m_out;
    QString     m_errorString;
};

// Reads such an archive front to back. Anything but plain files is an error.
class TarReader {
public:
    struct Entry {
        QString name;   // as stored: check it before using it as a path
        qint64  size = 0;
    };
    enum class Next { Entry, End, Error };
    enum class Copy { Done, ReadError, WriteError, Stopped };

    explicit TarReader(ZstdReader& in) : m_in(in) {}

    // Moves on to the next file, skipping what was not read of the current
    // one. End is only reported once the whole stream was read and verified.
    Next next(Entry& entry);

    // Content of the current file. An empty target just reads over it.
    Copy copyTo(QIODevice* target, const TarProgress& progress = {});
    // Fails if it is larger than `limit`.
    bool readAll(QByteArray& content, qint64 limit);

    QString errorString() const;

private:
    bool readExactly_(char* data, qint64 size);
    bool skipPadding_();
    Next finish_();
    Next fail_(const QString& message);

    ZstdReader& m_in;
    qint64      m_left    = 0;   // content bytes of the current file still unread
    qint64      m_padding = 0;
    QString     m_errorString;
};

} // namespace xyz

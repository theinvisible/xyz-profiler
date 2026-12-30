#pragma once

#include <QByteArray>

namespace xyz {

// Cover images that came inside an import file rather than as files on disk
// (DVD Profiler backups). Encoded image bytes, usually JPEG; empty = none.
struct EmbeddedCover {
    QByteArray front;
    QByteArray back;
};

} // namespace xyz

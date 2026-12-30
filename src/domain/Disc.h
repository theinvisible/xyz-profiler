#pragma once

#include <QString>
#include <QStringList>

#include <algorithm>

namespace xyz {

// One physical disc inside a release. DVD Profiler 4 models discs with
// distinct side-A / side-B identity because of dual-sided DVDs (flipper
// discs); modern formats only ever populate the side-A fields.
//
// All fields are optional. `dualSided` is the disc-level flag; the per-side
// `dualLayeredSideA/B` flags are about layering, not sides.
struct Disc {
    QString descriptionSideA;
    QString descriptionSideB;
    QString discIdSideA;
    QString discIdSideB;
    QString labelSideA;
    QString labelSideB;
    bool    dualLayeredSideA = false;
    bool    dualLayeredSideB = false;
    bool    dualSided        = false;
    QString location;        // user-managed physical location label
    QString slot;            // user-managed slot label
};

// Disc ids are 16 hex digits, stored without separators. DVD Profiler shows them
// in groups: "0419554C75970651" <-> "0419-554C-7597-0651". Anything else is left
// as it is.
inline QString groupedDiscId(const QString& id)
{
    if (id.size() != 16) return id;
    return QStringList{id.sliced(0, 4), id.sliced(4, 4), id.sliced(8, 4), id.sliced(12, 4)}
        .join(QChar(u'-'));
}

inline QString normalizedDiscId(const QString& text)
{
    QString hex = text.trimmed().toUpper();
    hex.remove(QChar(u'-')).remove(QChar(u' '));
    const bool valid = hex.size() == 16 && std::all_of(hex.cbegin(), hex.cend(), [](QChar c) {
        return (c >= u'0' && c <= u'9') || (c >= u'A' && c <= u'F');
    });
    return valid ? hex : text.trimmed();
}

} // namespace xyz

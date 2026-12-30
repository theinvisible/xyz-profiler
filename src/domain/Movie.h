#pragma once

#include "domain/AudioTrack.h"
#include "domain/BoxSet.h"
#include "domain/Disc.h"
#include "domain/MediaItem.h"
#include "domain/VideoFormat.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace xyz {

// Banner-art automation settings as DP4 ships them on <MediaBanners>.
// Values seen in real exports: "Automatic", "Off". Kept as plain strings
// so unfamiliar values don't get lost.
struct MediaBanners {
    QString front;
    QString back;
};

// A film/series entry. Adds movie-specific fields on top of MediaItem.
//
// `format` holds the primary disc format ("DVD", "BluRay", "UHD", ...) — the
// first `<MediaTypes>` flag the source export marks as True wins.
//
// `features` carries the set of enabled feature names (the DP4 element
// name without the "Feature" prefix — e.g. "SceneAccess", "Commentary",
// "DigitalCopy"). Disabled features are not stored. `otherFeatures` is the
// free-text DP4 field that lives next to the flag block.
struct Movie : MediaItem {
    int               runningTimeMinutes = 0;
    QString           format;
    QStringList       mediaTypes;        // all disc formats in the package; read via allMediaTypes()
    VideoFormat       videoFormat;
    QList<AudioTrack> audioTracks;
    QStringList       subtitles;
    QList<Disc>       discs;
    BoxSet            boxSet;
    QStringList       features;
    QString           otherFeatures;
    MediaBanners      mediaBanners;
    int               tmdbId = 0;        // 0 = not yet matched against TMDb
};

// Every disc format of a release, e.g. {"BluRay", "UHD"} for a combo pack.
//
// `format` stays the one primary format that the UI sorts, badges and edits.
// `mediaTypes` only counts while it still contains it: editing the format
// makes the imported list stale, and then the edit wins.
inline QStringList allMediaTypes(const Movie& m)
{
    if (m.mediaTypes.contains(m.format)) return m.mediaTypes;
    return m.format.isEmpty() ? QStringList() : QStringList{m.format};
}

} // namespace xyz

#pragma once

#include "tmdb/TmdbTypes.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace xyz {

// What TMDb can fill in for a title that already exists.
enum class TmdbField {
    Title, OriginalTitle, SortTitle, Year, Runtime, Genres, Studios, Countries,
    Overview, Poster, Link
};

// One side of the comparison: the edit form, or what TMDb proposes for it.
struct TmdbFieldValues {
    QString     title;
    QString     originalTitle;
    QString     sortTitle;
    int         year = 0;
    int         runtime = 0;           // minutes
    QStringList genres;
    QStringList studios;
    QStringList countries;
    QString     overview;
    QString     posterPath;            // TMDb path, empty for any other cover
    int         tmdbId = 0;
};

// Both sides as text. For Poster these are TMDb paths, not something to show.
struct TmdbChange {
    TmdbField field = TmdbField::Title;
    QString   current;
    QString   proposed;
};

// The details in the form in which the edit dialog holds them.
TmdbFieldValues tmdbProposedValues(const TmdbMovieDetails& details);

// The fields that would really change. Something TMDb does not know never
// replaces an existing value, and the sort title is only filled when empty.
// Lists count as equal regardless of order and case.
QList<TmdbChange> tmdbChanges(const TmdbFieldValues& current,
                              const TmdbFieldValues& proposed);

// All fields that are not part of `changes`.
QList<TmdbField> tmdbUnchangedFields(const QList<TmdbChange>& changes);

} // namespace xyz

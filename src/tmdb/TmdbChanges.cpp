#include "tmdb/TmdbChanges.h"

#include "domain/ListText.h"

#include <algorithm>

namespace xyz {
namespace {

constexpr TmdbField kAllFields[] = {
    TmdbField::Title,   TmdbField::OriginalTitle, TmdbField::SortTitle, TmdbField::Year,
    TmdbField::Runtime, TmdbField::Genres,        TmdbField::Studios,   TmdbField::Countries,
    TmdbField::Overview, TmdbField::Poster,       TmdbField::Link,
};

QString number(int value) { return value > 0 ? QString::number(value) : QString(); }

QStringList comparable(QStringList values)
{
    for (QString& v : values) v = v.trimmed().toCaseFolded();
    values.sort();
    return values;
}

} // namespace

TmdbFieldValues tmdbProposedValues(const TmdbMovieDetails& d)
{
    // Studio names may contain a comma ("Metro-Goldwyn-Mayer, Inc."), which the
    // form's text field splits. Without doing the same here, such a title would
    // be reported as changed forever.
    const auto asInForm = [](const QStringList& values) {
        return splitListText(joinListText(values));
    };

    TmdbFieldValues v;
    v.title         = d.title.trimmed();
    v.originalTitle = d.originalTitle.trimmed();
    v.sortTitle     = v.title;
    v.year          = d.releaseDate.left(4).toInt();
    v.runtime       = d.runtime;
    v.genres        = d.genres;
    v.studios       = asInForm(d.productionCompanies);
    v.countries     = asInForm(d.productionCountries);
    v.overview      = d.overview.trimmed();
    v.posterPath    = d.posterPath;
    v.tmdbId        = d.id;
    return v;
}

QList<TmdbChange> tmdbChanges(const TmdbFieldValues& current,
                              const TmdbFieldValues& proposed)
{
    QList<TmdbChange> out;
    const auto text = [&out](TmdbField field, const QString& from, const QString& to) {
        if (!to.isEmpty() && from.trimmed() != to) out << TmdbChange{field, from.trimmed(), to};
    };
    const auto list = [&out](TmdbField field, const QStringList& from, const QStringList& to) {
        if (!to.isEmpty() && comparable(from) != comparable(to))
            out << TmdbChange{field, joinListText(from), joinListText(to)};
    };

    text(TmdbField::Title, current.title, proposed.title);
    text(TmdbField::OriginalTitle, current.originalTitle, proposed.originalTitle);
    if (current.sortTitle.trimmed().isEmpty())
        text(TmdbField::SortTitle, {}, proposed.sortTitle);
    text(TmdbField::Year, number(current.year), number(proposed.year));
    text(TmdbField::Runtime, number(current.runtime), number(proposed.runtime));
    list(TmdbField::Genres, current.genres, proposed.genres);
    list(TmdbField::Studios, current.studios, proposed.studios);
    list(TmdbField::Countries, current.countries, proposed.countries);
    text(TmdbField::Overview, current.overview, proposed.overview);
    text(TmdbField::Poster, current.posterPath, proposed.posterPath);
    text(TmdbField::Link, number(current.tmdbId), number(proposed.tmdbId));
    return out;
}

QList<TmdbField> tmdbUnchangedFields(const QList<TmdbChange>& changes)
{
    QList<TmdbField> out;
    for (const TmdbField field : kAllFields) {
        const bool changed = std::any_of(changes.cbegin(), changes.cend(),
            [field](const TmdbChange& c) { return c.field == field; });
        if (!changed) out << field;
    }
    return out;
}

} // namespace xyz

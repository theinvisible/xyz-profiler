#pragma once

#include <QString>
#include <QStringView>

// Lookup tables for the numeric codes DVD Profiler 4 writes into .dpb backups.
// The XML export spells these values out; the backup only carries the codes, so
// these functions return the *same spelling as the XML export* to keep both
// import paths interchangeable.
//
// An empty result means "code not known" — callers report it instead of
// guessing. Code 0 / "none" is the caller's business, not an unknown code.
namespace xyz::dpb {

QString genreName(int code);
QString caseTypeName(int code);
QString audioContentName(int code);
QString audioFormatName(int code);
QString audioChannelsName(int code);

// Countries of origin and release localities share one numbering.
QString localityName(int code);
QString ratingSystemName(int locality, int system);
// Several ratings of one locality can share an age (Austria: FSK-12 / FSK-14);
// those rows carry all candidates, since the backup cannot tell them apart.
QString ratingName(int locality, int system, int age, int variant);

struct Currency {
    QString type;          // "EUR"
    QString description;   // "Europe (Euro)"
};
Currency currency(int code);

struct CreditRole {
    QString type;      // "Direction"
    QString subtype;   // "Director"
};
CreditRole creditRole(int type, int subtype);

// Subtitles are stored as one letter per language, in no useful order. The XML
// export lists them by letter code, so sort the letters before looking them up.
QString subtitleName(QChar letter);

} // namespace xyz::dpb

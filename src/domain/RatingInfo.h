#pragma once

#include <QString>

namespace xyz {

// Age/content rating shipped by DP4 as five flat sibling elements.
// Equally applicable to films (MPAA, FSK, BBFC) and games (USK, PEGI).
struct RatingInfo {
    QString system;     // "Film", "Film & Television", "USK", ...
    QString value;      // "R", "FSK-18/KJ", "PG-13", ...
    int     age = 0;    // minimum age in years; 0 = unrated/unknown
    int     variant = 0;
    QString details;    // free-text explanation
};

// Short form for badges: "FSK-12", "PG-13", "18". The system name is only added
// where the value alone says too little — DP4 systems can be as long and as
// generic as "Film & Television".
inline QString ratingLabel(const RatingInfo& r)
{
    if (r.value.isEmpty()) {
        if (r.age <= 0) return {};
        return QStringLiteral("%1+").arg(r.age);
    }
    // Hand-entered pairs such as "FSK" / "12".
    bool numeric = false;
    r.value.toInt(&numeric);
    const bool shortName = !r.system.isEmpty() && r.system.size() <= 5
                        && r.system.compare(QLatin1String("Film"), Qt::CaseInsensitive) != 0;
    return numeric && shortName ? r.system + QChar(u' ') + r.value : r.value;
}

} // namespace xyz

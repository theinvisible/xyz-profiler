#pragma once

#include <QString>
#include <QStringList>

namespace xyz {

// Something the user should know before confirming an import: data the importer
// could not carry over, or carried over without being certain. Structured
// rather than a finished sentence, because the UI does the wording and the
// translation.
struct ImportNote {
    enum class Kind {
        UnknownCode,        // a numeric code without a known meaning; left empty
        UnknownField,       // a source field that has data we cannot interpret
        Unverified,         // imported, but the mapping has never been confirmed
        CoversUnreadable,   // embedded images could not be read
    };

    Kind        kind = Kind::UnknownCode;
    QString     field;       // stable English key, e.g. "Currency" or "0x46"
    QStringList values;      // distinct offending values (UnknownCode only)
    int         titles = 0;  // how many titles are affected
};

} // namespace xyz

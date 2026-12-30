#pragma once

#include <QString>
#include <QStringList>

namespace xyz {

// Lists such as studios and countries are edited as one comma-separated line.

inline QString joinListText(const QStringList& values)
{
    return values.join(QStringLiteral(", "));
}

// `known` holds names that may contain a comma themselves ("Metro-Goldwyn-Mayer,
// Inc."). Where one of them stands in the text it stays in one piece; without
// that, just opening and saving a title would split it.
inline QStringList splitListText(const QString& text, const QStringList& known = {})
{
    QStringList out;
    qsizetype pos = 0;
    while (pos < text.size()) {
        if (text.at(pos).isSpace() || text.at(pos) == QChar(',')) { ++pos; continue; }

        // The longest known name that ends where an entry can end.
        qsizetype end = -1;
        for (const QString& name : known) {
            const qsizetype stop = pos + name.size();
            if (stop <= end || !name.contains(QChar(','))
                || QStringView(text).mid(pos, name.size()).compare(name, Qt::CaseInsensitive) != 0)
                continue;
            qsizetype next = stop;
            while (next < text.size() && text.at(next).isSpace()) ++next;
            if (next == text.size() || text.at(next) == QChar(',')) end = stop;
        }
        if (end < 0) end = text.indexOf(QChar(','), pos);
        if (end < 0) end = text.size();

        const QString value = text.mid(pos, end - pos).trimmed();
        if (!out.contains(value, Qt::CaseInsensitive)) out << value;
        pos = end;
    }
    return out;
}

} // namespace xyz

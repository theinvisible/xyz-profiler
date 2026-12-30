#pragma once

#include <QString>
#include <QStringList>

namespace xyz {

// Lists such as studios and countries are edited as one comma-separated line.

inline QString joinListText(const QStringList& values)
{
    return values.join(QStringLiteral(", "));
}

inline QStringList splitListText(const QString& text)
{
    QStringList out;
    for (const QString& part : text.split(QChar(','), Qt::SkipEmptyParts)) {
        const QString value = part.trimmed();
        if (!value.isEmpty() && !out.contains(value, Qt::CaseInsensitive))
            out << value;
    }
    return out;
}

} // namespace xyz

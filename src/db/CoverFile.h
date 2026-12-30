#pragma once

#include <QDir>
#include <QRegularExpression>
#include <QString>

namespace xyz {

// Where the library keeps its own cover images: <root>/covers/<id>f.<ext> and
// <id>b.<ext>. Everything in there belongs to the app; covers referenced from
// elsewhere (the DP4 Images folder) do not.
inline QString coversDirectory(const QString& libraryRoot)
{
    return QDir(libraryRoot).filePath(QStringLiteral("covers"));
}

// `side` is 'f' or 'b'. Ids can contain characters that file names cannot
// ("manual:<uuid>").
inline QString coverFilePath(const QString& libraryRoot, const QString& movieId,
                             QChar side, const QString& extension)
{
    static const QRegularExpression unsafe(QStringLiteral("[^A-Za-z0-9_.-]"));
    QString safeId = movieId;
    safeId.replace(unsafe, QStringLiteral("_"));
    return QDir(coversDirectory(libraryRoot))
        .filePath(QStringLiteral("%1%2.%3").arg(safeId, QString(side), extension));
}

} // namespace xyz

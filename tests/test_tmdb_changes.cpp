#include "tmdb/TmdbChanges.h"

#include <QTest>

using namespace xyz;

namespace {

TmdbMovieDetails details()
{
    TmdbMovieDetails d;
    d.id                  = 603;
    d.title               = QStringLiteral("Matrix");
    d.originalTitle       = QStringLiteral("The Matrix");
    d.releaseDate         = QStringLiteral("1999-03-31");
    d.runtime             = 136;
    d.genres              = {QStringLiteral("Action"), QStringLiteral("Science Fiction")};
    d.productionCompanies = {QStringLiteral("Warner Bros. Pictures"),
                             QStringLiteral("Metro-Goldwyn-Mayer, Inc.")};
    d.productionCountries = {QStringLiteral("United States of America")};
    d.overview            = QStringLiteral("Ein Hacker.\nZweite Zeile.");
    d.posterPath          = QStringLiteral("/abc.jpg");
    return d;
}

QList<TmdbField> fields(const QList<TmdbChange>& changes)
{
    QList<TmdbField> out;
    for (const TmdbChange& c : changes) out << c.field;
    return out;
}

} // namespace

class TestTmdbChanges : public QObject {
    Q_OBJECT

private slots:
    void emptyFormTakesEverything()
    {
        const auto changes = tmdbChanges({}, tmdbProposedValues(details()));
        QCOMPARE(changes.size(), 11);
        QVERIFY(tmdbUnchangedFields(changes).isEmpty());
        QCOMPARE(changes.at(3).field, TmdbField::Year);
        QCOMPARE(changes.at(3).current, QString());
        QCOMPARE(changes.at(3).proposed, QStringLiteral("1999"));
    }

    // Also covers the comma inside a studio name, which the form splits.
    void sameValuesAreNoChange()
    {
        const TmdbFieldValues v = tmdbProposedValues(details());
        QVERIFY(tmdbChanges(v, v).isEmpty());
        QCOMPARE(tmdbUnchangedFields({}).size(), 11);
        QCOMPARE(v.studios.size(), 3);
    }

    void eachFieldIsReportedAlone_data()
    {
        QTest::addColumn<int>("field");
        for (const TmdbField f : tmdbUnchangedFields({}))
            QTest::newRow(qPrintable(QString::number(int(f)))) << int(f);
    }
    void eachFieldIsReportedAlone()
    {
        QFETCH(int, field);
        const TmdbFieldValues proposed = tmdbProposedValues(details());
        TmdbFieldValues v = proposed;
        const QString other = QStringLiteral("other");
        switch (static_cast<TmdbField>(field)) {
        case TmdbField::Title:         v.title = other; break;
        case TmdbField::OriginalTitle: v.originalTitle = other; break;
        case TmdbField::SortTitle:     v.sortTitle.clear(); break;
        case TmdbField::Year:          v.year = 2000; break;
        case TmdbField::Runtime:       v.runtime = 1; break;
        case TmdbField::Genres:        v.genres << other; break;
        case TmdbField::Studios:       v.studios.removeLast(); break;
        case TmdbField::Countries:     v.countries = {other}; break;
        case TmdbField::Overview:      v.overview = other; break;
        case TmdbField::Poster:        v.posterPath.clear(); break;
        case TmdbField::Link:          v.tmdbId = 1; break;
        }
        QCOMPARE(fields(tmdbChanges(v, proposed)),
                 QList<TmdbField>{static_cast<TmdbField>(field)});
    }

    // An entry without a German overview must not wipe the one from DVD Profiler.
    void missingTmdbDataNeverReplaces()
    {
        const TmdbFieldValues current = tmdbProposedValues(details());
        TmdbMovieDetails sparse;
        sparse.id = 603;
        QVERIFY(tmdbChanges(current, tmdbProposedValues(sparse)).isEmpty());
    }

    void listsIgnoreOrderAndCase()
    {
        const TmdbFieldValues proposed = tmdbProposedValues(details());
        TmdbFieldValues v = proposed;
        v.genres = {QStringLiteral("science fiction"), QStringLiteral("Action")};
        QVERIFY(tmdbChanges(v, proposed).isEmpty());
    }

    void existingSortTitleStays()
    {
        const TmdbFieldValues proposed = tmdbProposedValues(details());
        TmdbFieldValues v = proposed;
        v.sortTitle = QStringLiteral("Matrix 1");
        QVERIFY(tmdbChanges(v, proposed).isEmpty());
    }

    void surroundingBlanksAreNoChange()
    {
        const TmdbFieldValues proposed = tmdbProposedValues(details());
        TmdbFieldValues v = proposed;
        v.overview += QStringLiteral("\n");
        v.title.prepend(QLatin1Char(' '));
        QVERIFY(tmdbChanges(v, proposed).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestTmdbChanges)
#include "test_tmdb_changes.moc"

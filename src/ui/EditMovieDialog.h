#pragma once

#include "domain/Movie.h"
#include "tmdb/TmdbChanges.h"
#include "tmdb/TmdbTypes.h"

#include <QDialog>
#include <QHash>
#include <QList>
#include <QPixmap>
#include <QString>

class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QVBoxLayout;
class QWidget;

namespace xyz {

class DiscsEditor;
class FlowLayout;
class StarRating;
class TmdbClient;

// Dialog for adding or editing a movie. Constructed from a full Movie copy, so
// unedited fields — cast, box-set membership — are preserved. TMDb is an
// optional prefill source; manual editing and saving works without it.
class EditMovieDialog : public QDialog {
    Q_OBJECT

public:
    explicit EditMovieDialog(const Movie& movie, QWidget* parent = nullptr);
    EditMovieDialog(const Movie& movie, TmdbClient* tmdb, bool isNew,
                    QWidget* parent = nullptr);

    // The movie with the dialog's edits applied. Valid after exec() == Accepted.
    Movie editedMovie() const { return m_movie; }
    QString tmdbPosterPath() const { return m_tmdbPosterPath; }
    QString selectedFrontCoverPath() const { return m_pendingFrontCoverPath; }
    QString selectedBackCoverPath() const { return m_pendingBackCoverPath; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void buildUi_();
    QWidget* buildHeader_();
    void updateHeader_();
    void showHeaderCover_();
    void buildDetailsTab_(QVBoxLayout* tab);
    void buildContentTab_(QVBoxLayout* tab);
    void buildCoversTab_(QVBoxLayout* tab);
    void buildTmdbUi_(QVBoxLayout* tab);
    void runTmdbSearch_();
    void onTmdbSearchFinished_(quint64 requestId,
                               const QList<TmdbCandidate>& candidates,
                               const QString& error);
    void onTmdbMovieFinished_(const TmdbMovieDetails& details,
                              const QString& error);
    void requestTmdbDetails_(bool preview);
    void updateTmdbButtons_();
    TmdbFieldValues currentTmdbValues_() const;
    void showTmdbPreview_(const TmdbFieldValues& proposed, const QList<TmdbChange>& changes);
    void applyTmdbFields_(const TmdbFieldValues& proposed, const QList<TmdbField>& fields);
    QWidget* makeTmdbResultRow_(const TmdbCandidate& candidate);
    QWidget* makeCoverPanel_(const QString& title, QLabel* preview,
                             QPushButton** chooseButton, QPushButton** clearButton);
    void addGenre_(const QString& genre);
    void rebuildGenreChips_();
    void updateCoverPreview_(QLabel* label, const QString& path);
    void showCover_(QLabel* label, const QPixmap& pix);
    void loadTmdbPosterPreview_(const QString& posterPath);
    void pickCover_(bool front);
    void commit_();   // write widgets back into m_movie, then accept()

    Movie       m_movie;
    TmdbClient* m_tmdb = nullptr;
    bool        m_isNew = false;
    QStringList m_genres;
    QStringList m_knownNames;   // studios, companies, countries; see splitListText()
    QList<TmdbCandidate> m_tmdbCandidates;
    quint64     m_tmdbRequestId = 0;
    int         m_pendingTmdbId = 0;         // details are being loaded for this one
    bool        m_previewPending = false;
    QString     m_tmdbPosterPath;
    QString     m_pendingFrontCoverPath;
    QString     m_pendingBackCoverPath;

    QLabel*         m_headCover   = nullptr;
    QLabel*         m_headTitle   = nullptr;
    QLabel*         m_headFormat  = nullptr;
    QLabel*         m_headAge     = nullptr;
    QLabel*         m_headStatus  = nullptr;
    QLabel*         m_headFacts   = nullptr;

    QLineEdit*      m_title       = nullptr;
    QLineEdit*      m_original    = nullptr;
    QLineEdit*      m_sortTitle   = nullptr;
    QLineEdit*      m_distTrait   = nullptr;
    QSpinBox*       m_year        = nullptr;
    QSpinBox*       m_runtime     = nullptr;
    QComboBox*      m_format      = nullptr;
    QComboBox*      m_status      = nullptr;   // membership: Owned / Wishlist / …
    QLineEdit*      m_ratingSystem = nullptr;
    QLineEdit*      m_ratingValue = nullptr;
    QSpinBox*       m_ratingAge   = nullptr;
    StarRating*     m_rating      = nullptr;   // review.film
    StarRating*     m_ratingVideo = nullptr;
    StarRating*     m_ratingAudio = nullptr;
    StarRating*     m_ratingExtras = nullptr;
    QLineEdit*      m_studios     = nullptr;
    QLineEdit*      m_countries   = nullptr;
    QLineEdit*      m_mediaCompanies = nullptr;
    QLineEdit*      m_location    = nullptr;
    QDateEdit*      m_purchaseDate = nullptr;
    QLineEdit*      m_purchasePlace = nullptr;
    QLineEdit*      m_purchasePrice = nullptr;
    QLineEdit*      m_purchaseCurrency = nullptr;
    QLineEdit*      m_srp         = nullptr;
    QLineEdit*      m_srpCurrency = nullptr;
    QSpinBox*       m_collectionNumber = nullptr;
    QSpinBox*       m_countAs     = nullptr;
    QSpinBox*       m_wishPriority = nullptr;
    QLabel*         m_coverFrontPreview = nullptr;
    QLabel*         m_coverBackPreview = nullptr;
    QHash<const QLabel*, QPixmap> m_fullCovers;   // unscaled, for the large view
    QPushButton*    m_chooseFrontCover = nullptr;
    QPushButton*    m_chooseBackCover = nullptr;
    QPushButton*    m_clearFrontCover = nullptr;
    QPushButton*    m_clearBackCover = nullptr;
    QWidget*        m_genreHost   = nullptr;
    FlowLayout*     m_genreFlow   = nullptr;
    QLineEdit*      m_genreInput  = nullptr;
    QPlainTextEdit* m_overview    = nullptr;
    QPlainTextEdit* m_notes       = nullptr;
    QPlainTextEdit* m_myLinks     = nullptr;
    QTableWidget*   m_customFields = nullptr;
    DiscsEditor*    m_discs       = nullptr;

    QLineEdit*      m_tmdbSearch  = nullptr;
    QListWidget*    m_tmdbResults = nullptr;
    QPushButton*    m_tmdbPreview = nullptr;   // only when editing an existing title
    QPushButton*    m_tmdbApply   = nullptr;
    QLabel*         m_tmdbStatus  = nullptr;
};

} // namespace xyz

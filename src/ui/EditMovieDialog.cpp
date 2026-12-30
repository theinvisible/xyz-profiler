#include "ui/EditMovieDialog.h"

#include "domain/ListText.h"
#include "tmdb/TmdbClient.h"
#include "ui/CoverArt.h"
#include "ui/CoverViewer.h"
#include "ui/DiscsEditor.h"
#include "ui/FlowLayout.h"
#include "ui/FormCard.h"
#include "ui/IconFactory.h"
#include "ui/StarRating.h"
#include "ui/Theme.h"
#include "ui/TmdbPreviewDialog.h"

#include <QComboBox>
#include <QDateEdit>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QPixmap>
#include <QScreen>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QVariant>

#include <functional>

namespace xyz {
namespace {

// Sentinel date meaning "no purchase date" — QDateEdit can't be empty, so the
// minimum date doubles as the unset state and shows specialValueText.
const QDate kNoDate(1900, 1, 1);

QIcon icon(const QString& name)
{
    return IconFactory::icon(name, Theme::current().text2, 16);
}

// One removable genre chip: pill label + "×" button, styled like the detail
// pane's genre chips (MovieDetailWidget::chip).
QWidget* makeChip(const QString& text, QWidget* parent,
                  const std::function<void()>& onRemove)
{
    const Palette& p = Theme::current();
    auto* chip = new QWidget(parent);
    auto* h = new QHBoxLayout(chip);
    h->setContentsMargins(10, 3, 5, 3);
    h->setSpacing(4);
    chip->setStyleSheet(QStringLiteral(
        "QWidget{background:%1;border:1px solid %2;border-radius:11px;}")
        .arg(p.panel3.name(), p.border.name()));

    auto* label = new QLabel(text, chip);
    label->setStyleSheet(QStringLiteral("color:%1;border:none;").arg(p.text2.name()));
    h->addWidget(label);

    auto* del = new QToolButton(chip);
    del->setText(QStringLiteral("×"));
    del->setCursor(Qt::PointingHandCursor);
    del->setStyleSheet(QStringLiteral(
        "QToolButton{border:none;background:transparent;color:%1;"
        "font-weight:bold;padding:0 2px;}"
        "QToolButton:hover{color:%2;}")
        .arg(p.text3.name(), p.text.name()));
    QObject::connect(del, &QToolButton::clicked, chip, onRemove);
    h->addWidget(del);

    return chip;
}

} // namespace

EditMovieDialog::EditMovieDialog(const Movie& movie, QWidget* parent)
    : EditMovieDialog(movie, nullptr, false, parent)
{}

EditMovieDialog::EditMovieDialog(const Movie& movie, TmdbClient* tmdb, bool isNew,
                                 QWidget* parent)
    : QDialog(parent), m_movie(movie), m_tmdb(tmdb), m_isNew(isNew),
      m_genres(movie.genres),
      m_knownNames(movie.studios + movie.mediaCompanies + movie.countriesOfOrigin)
{
    setWindowTitle(isNew ? tr("Add Movie") : tr("Edit Movie"));
    setModal(true);
    resize(QSize(840, 860).boundedTo(this->screen()->availableGeometry().size() - QSize(40, 60)));
    if (m_tmdb) {
        m_tmdbRequestId = static_cast<quint64>(reinterpret_cast<quintptr>(this));
        connect(m_tmdb, &TmdbClient::searchForFinished,
                this, &EditMovieDialog::onTmdbSearchFinished_);
        connect(m_tmdb, &TmdbClient::movieFinished,
                this, &EditMovieDialog::onTmdbMovieFinished_);
    }
    buildUi_();
}

// A line edit passes Enter on after returnPressed, and the dialog would then
// press Save: searching TMDb or adding a genre closed the dialog.
void EditMovieDialog::keyPressEvent(QKeyEvent* event)
{
    const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
    if (enter && ((m_tmdbSearch && m_tmdbSearch->hasFocus()) || m_genreInput->hasFocus())) {
        event->accept();
        return;
    }
    QDialog::keyPressEvent(event);
}

void EditMovieDialog::buildUi_()
{
    setObjectName(QStringLiteral("editDialog"));   // see the style sheet
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(buildHeader_());

    auto* tabs = new QTabWidget(this);
    const auto makeTab = [tabs](const QString& title) {
        auto* scroll = new QScrollArea(tabs);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);

        auto* body = new QWidget(scroll);
        body->setObjectName(QStringLiteral("editBody"));
        auto* layout = new QVBoxLayout(body);
        layout->setContentsMargins(16, 16, 16, 16);
        layout->setSpacing(14);

        scroll->setWidget(body);
        tabs->addTab(scroll, title);
        return layout;
    };

    buildDetailsTab_(makeTab(tr("Details")));
    buildContentTab_(makeTab(tr("Content")));
    auto* discsTab = makeTab(tr("Discs"));
    m_discs = new DiscsEditor(m_movie.discs);
    discsTab->addWidget(m_discs);
    discsTab->addStretch();
    buildCoversTab_(makeTab(tr("Covers")));
    buildTmdbUi_(makeTab(tr("TMDb")));
    root->addWidget(tabs, 1);

    auto* footer = new QFrame;
    footer->setObjectName(QStringLiteral("editFooter"));
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(16, 12, 16, 12);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    if (auto* save = buttons->button(QDialogButtonBox::Save))
        save->setObjectName(QStringLiteral("primary"));
    connect(buttons, &QDialogButtonBox::accepted, this, &EditMovieDialog::commit_);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    footerLayout->addWidget(buttons);
    root->addWidget(footer);

    // The wheel scrolls the form. Without this it would change whatever number
    // or list happens to pass under the pointer.
    const auto guardWheel = [this](QWidget* w) {
        w->setFocusPolicy(Qt::StrongFocus);
        w->installEventFilter(this);
    };
    for (auto* w : findChildren<QAbstractSpinBox*>()) guardWheel(w);
    for (auto* w : findChildren<QComboBox*>()) guardWheel(w);

    for (QLineEdit* e : {m_title, m_distTrait, m_ratingValue})
        connect(e, &QLineEdit::textChanged, this, &EditMovieDialog::updateHeader_);
    for (QSpinBox* e : {m_year, m_runtime, m_ratingAge})
        connect(e, &QSpinBox::valueChanged, this, &EditMovieDialog::updateHeader_);
    for (QComboBox* e : {m_format, m_status})
        connect(e, &QComboBox::currentIndexChanged, this, &EditMovieDialog::updateHeader_);
    updateHeader_();
    // Not in the title of an existing entry: it would be selected as a whole,
    // and the next key pressed would replace it.
    if (m_isNew) m_title->setFocus();
    else         tabs->tabBar()->setFocus();
}

bool EditMovieDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Wheel) {
        const auto* w = qobject_cast<QWidget*>(watched);
        if (w && !w->hasFocus()) {
            event->ignore();     // goes on to the scroll area
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

// Cover, title and key facts, kept in step with the form on every tab.
QWidget* EditMovieDialog::buildHeader_()
{
    auto* header = new QFrame;
    header->setObjectName(QStringLiteral("editHeader"));
    auto* row = new QHBoxLayout(header);
    row->setContentsMargins(16, 14, 16, 10);
    row->setSpacing(14);

    m_headCover = new QLabel;
    m_headCover->setFixedSize(60, 88);
    m_headCover->setAlignment(Qt::AlignCenter);
    CoverViewer::attach(m_headCover, [this] { return m_fullCovers.value(m_coverFrontPreview); });
    row->addWidget(m_headCover);

    auto* text = new QVBoxLayout;
    text->setSpacing(8);
    text->addStretch();
    m_headTitle = new QLabel;
    m_headTitle->setTextFormat(Qt::PlainText);
    m_headTitle->setWordWrap(true);
    QFont f = m_headTitle->font();
    f.setPointSize(16);
    f.setBold(true);
    m_headTitle->setFont(f);
    text->addWidget(m_headTitle);

    auto* facts = new QHBoxLayout;
    facts->setSpacing(8);
    m_headFormat = new QLabel;
    m_headAge    = new QLabel;
    m_headStatus = new QLabel;
    m_headFacts  = new QLabel;
    m_headFacts->setTextFormat(Qt::PlainText);
    m_headFacts->setObjectName(QStringLiteral("fieldLabel"));
    QFont small = m_headFormat->font();
    small.setBold(true);
    small.setPointSizeF(small.pointSizeF() - 1);
    for (QLabel* badge : {m_headFormat, m_headAge, m_headStatus}) {
        badge->setTextFormat(Qt::PlainText);
        badge->setFont(small);
        facts->addWidget(badge);
    }
    facts->addWidget(m_headFacts, 1);
    text->addLayout(facts);
    text->addStretch();
    row->addLayout(text, 1);
    return header;
}

void EditMovieDialog::updateHeader_()
{
    const Palette& pal = Theme::current();
    const auto setBadge = [](QLabel* badge, const QString& label, const QColor& fg,
                             const QColor& bg, const QColor& border) {
        badge->setVisible(!label.isEmpty());
        badge->setText(label);
        badge->setStyleSheet(QStringLiteral(
            "QLabel{color:%1;background:%2;border:1px solid %3;border-radius:4px;padding:1px 6px;}")
            .arg(fg.name(), bg.name(), border.name()));
    };

    const QString title = m_title->text().trimmed();
    m_headTitle->setText(title.isEmpty() ? tr("Untitled") : title);
    m_headTitle->setEnabled(!title.isEmpty());

    const auto format = Theme::formatBadge(m_format->currentData().toString());
    setBadge(m_headFormat, format.label, format.fg, pal.panel2, format.tinted ? format.fg : pal.borderStrong);

    RatingInfo rating = m_movie.rating;
    rating.system = m_ratingSystem->text().trimmed();
    rating.value  = m_ratingValue->text().trimmed();
    rating.age    = m_ratingAge->value();
    const QColor age = Theme::ageColor(rating.age);
    setBadge(m_headAge, ratingLabel(rating), Qt::white, age, age);

    const bool owned = m_status->currentData().toString() == u"Owned";
    setBadge(m_headStatus, owned ? QString() : m_status->currentText(),
             pal.accentFg, pal.accent, pal.accent);

    QStringList facts;
    if (m_year->value() > 0) facts << QString::number(m_year->value());
    if (const int min = m_runtime->value(); min >= 60)
        facts << tr("%1 h %2 min").arg(min / 60).arg(min % 60);
    else if (min > 0)
        facts << tr("%1 min").arg(min);
    if (const QString edition = m_distTrait->text().trimmed(); !edition.isEmpty()) facts << edition;
    m_headFacts->setText(facts.join(QStringLiteral("  ·  ")));

    // The generated placeholder shows the title's colours, so it follows too.
    if (m_fullCovers.value(m_coverFrontPreview).isNull()) showHeaderCover_();
}

void EditMovieDialog::showHeaderCover_()
{
    const QPixmap cover = m_fullCovers.value(m_coverFrontPreview);
    const qreal dpr = devicePixelRatioF();
    CoverViewer::setEnlargeable(m_headCover, !cover.isNull());
    if (cover.isNull()) {
        m_headCover->setPixmap(CoverArt::placeholder(
            m_title->text(), m_year->value(), m_format->currentData().toString(),
            m_headCover->size(), false, dpr));
        return;
    }
    QPixmap scaled = cover.scaled(m_headCover->size() * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    scaled.setDevicePixelRatio(dpr);
    m_headCover->setPixmap(scaled);
}

void EditMovieDialog::buildDetailsTab_(QVBoxLayout* tab)
{
    const auto makeSpin = [](int max, int value, const QString& zeroText) {
        auto* s = new QSpinBox;
        s->setRange(0, max);
        s->setSpecialValueText(zeroText);   // shown at 0
        s->setValue(value);
        return s;
    };

    // ---- Titles ------------------------------------------------------------
    auto* titles = new FormCard(QStringLiteral("edit"), tr("Title and edition"));
    m_title     = new QLineEdit(m_movie.title);
    m_original  = new QLineEdit(m_movie.originalTitle);
    m_sortTitle = new QLineEdit(m_movie.sortTitle);
    m_sortTitle->setPlaceholderText(tr("Defaults to the title when empty"));
    m_distTrait = new QLineEdit(m_movie.distTrait);
    titles->addField(tr("Title"), m_title, 4);
    titles->addField(tr("Edition"), m_distTrait, 2);
    titles->addField(tr("Original title"), m_original, 3);
    titles->addField(tr("Sort title"), m_sortTitle, 3);
    tab->addWidget(titles);

    // ---- Movie -------------------------------------------------------------
    auto* film = new FormCard(QStringLiteral("film"), tr("Movie"));
    m_format = new QComboBox;
    m_format->addItem(tr("DVD"),      QVariant(QStringLiteral("DVD")));
    m_format->addItem(tr("Blu-ray"),  QVariant(QStringLiteral("BluRay")));
    m_format->addItem(tr("Ultra HD"), QVariant(QStringLiteral("UHD")));
    {
        const int idx = m_format->findData(m_movie.format);
        if (idx >= 0) {
            m_format->setCurrentIndex(idx);
        } else if (!m_movie.format.isEmpty()) {
            // Preserve an unrecognised stored format rather than silently
            // changing it to DVD.
            m_format->addItem(m_movie.format, QVariant(m_movie.format));
            m_format->setCurrentIndex(m_format->count() - 1);
        }
    }
    m_year    = makeSpin(2100, m_movie.productionYear, tr("Unknown"));
    m_runtime = makeSpin(99999, m_movie.runningTimeMinutes, tr("Unknown"));   // box sets run long
    m_runtime->setSuffix(tr(" min"));
    m_studios        = new QLineEdit(joinListText(m_movie.studios));
    m_mediaCompanies = new QLineEdit(joinListText(m_movie.mediaCompanies));
    m_countries      = new QLineEdit(joinListText(m_movie.countriesOfOrigin));
    film->addField(tr("Format"), m_format, 2);
    film->addField(tr("Year"), m_year, 2);
    film->addField(tr("Runtime"), m_runtime, 2);
    film->addField(tr("Studios"), m_studios);
    film->addField(tr("Media companies"), m_mediaCompanies, 3);
    film->addField(tr("Countries"), m_countries, 3);
    tab->addWidget(film);

    // ---- Own ratings, on DP4's four axes -------------------------------------
    auto* ratings = new FormCard(QStringLiteral("star"), tr("My rating"));
    m_rating       = new StarRating(m_movie.review.film);
    m_ratingVideo  = new StarRating(m_movie.review.video);
    m_ratingAudio  = new StarRating(m_movie.review.audio);
    m_ratingExtras = new StarRating(m_movie.review.extras);
    ratings->addField(tr("Movie"), m_rating, 3);
    ratings->addField(tr("Video"), m_ratingVideo, 3);
    ratings->addField(tr("Audio"), m_ratingAudio, 3);
    ratings->addField(tr("Extras"), m_ratingExtras, 3);
    tab->addWidget(ratings);

    // ---- Age rating ----------------------------------------------------------
    auto* age = new FormCard(QStringLiteral("user"), tr("Age rating"));
    m_ratingSystem = new QLineEdit(m_movie.rating.system);
    m_ratingValue  = new QLineEdit(m_movie.rating.value);
    m_ratingAge    = makeSpin(99, m_movie.rating.age, tr("Unknown"));
    age->addField(tr("Rating system"), m_ratingSystem, 2);
    age->addField(tr("Rating"), m_ratingValue, 2);
    age->addField(tr("Minimum age"), m_ratingAge, 2);
    tab->addWidget(age);

    // ---- Collection ----------------------------------------------------------
    auto* collection = new FormCard(QStringLiteral("shelf"), tr("Collection"));
    // DP4 keeps wishlist entries in the same collection file, so the status is
    // the only way to tell the two apart after an import.
    m_status = new QComboBox;
    m_status->addItem(tr("Owned"),    QVariant(QStringLiteral("Owned")));
    m_status->addItem(tr("Wishlist"), QVariant(QStringLiteral("Wishlist")));
    {
        const int idx = m_status->findData(m_movie.membership.type);
        if (idx >= 0) {
            m_status->setCurrentIndex(idx);
        } else if (!m_movie.membership.type.isEmpty()) {
            // DP4 has further types ("Order", "For Sale", …) — keep whatever
            // the source shipped instead of silently rewriting it to Owned.
            m_status->addItem(m_movie.membership.type,
                              QVariant(m_movie.membership.type));
            m_status->setCurrentIndex(m_status->count() - 1);
        }
    }
    m_location         = new QLineEdit(m_movie.locationId);
    m_collectionNumber = makeSpin(999999, m_movie.collectionNumber, tr("None"));
    m_countAs          = makeSpin(999, m_movie.countAs, {});
    m_countAs->setToolTip(tr("How many titles this entry counts as in the "
                             "collection total"));
    m_wishPriority     = makeSpin(99, m_movie.wishPriority, tr("None"));
    collection->addField(tr("Status"), m_status, 2);
    collection->addField(tr("Location"), m_location, 4);
    collection->addField(tr("Collection no."), m_collectionNumber, 2);
    collection->addField(tr("Counts as"), m_countAs, 2);
    collection->addField(tr("Wish priority"), m_wishPriority, 2);
    tab->addWidget(collection);

    // ---- Purchase ------------------------------------------------------------
    auto* purchase = new FormCard(QStringLiteral("calendar"), tr("Purchase"));
    m_purchaseDate = new QDateEdit;
    m_purchaseDate->setCalendarPopup(true);
    m_purchaseDate->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));
    m_purchaseDate->setMinimumDate(kNoDate);
    m_purchaseDate->setSpecialValueText(tr("Not set"));   // shown at kNoDate
    m_purchaseDate->setDate(m_movie.purchase.date.isValid()
                                ? m_movie.purchase.date : kNoDate);
    m_purchasePlace = new QLineEdit(m_movie.purchase.place);

    // Amount + currency in one cell. The value stays a string so DP4's
    // locale-dependent bodies ("14.99", "12,99") round-trip untouched.
    const auto makeAmountEditor = [this](const MonetaryAmount& amount,
                                         QLineEdit** value, QLineEdit** currency) {
        auto* host = new QWidget;
        auto* lay = new QHBoxLayout(host);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(6);
        *value = new QLineEdit(amount.value);
        (*value)->setPlaceholderText(tr("Amount"));
        *currency = new QLineEdit(amount.denominationType);
        (*currency)->setPlaceholderText(tr("EUR"));
        (*currency)->setMaximumWidth(70);
        lay->addWidget(*value, 1);
        lay->addWidget(*currency);
        host->setFocusProxy(*value);
        return host;
    };
    purchase->addField(tr("Purchased"), m_purchaseDate, 2);
    purchase->addField(tr("Purchase place"), m_purchasePlace, 4);
    purchase->addField(tr("Price paid"),
                       makeAmountEditor(m_movie.purchase.price, &m_purchasePrice, &m_purchaseCurrency), 3);
    purchase->addField(tr("SRP"), makeAmountEditor(m_movie.srp, &m_srp, &m_srpCurrency), 3);
    tab->addWidget(purchase);
    tab->addStretch();
}

void EditMovieDialog::buildContentTab_(QVBoxLayout* tab)
{
    const auto addText = [tab](const QString& icon, const QString& title, const QString& text,
                               int height) {
        auto* card = new FormCard(icon, title);
        auto* edit = new QPlainTextEdit(text);
        edit->setFixedHeight(height);
        edit->setTabChangesFocus(true);
        card->body()->addWidget(edit);
        tab->addWidget(card);
        return edit;
    };

    // ---- Genres (chip editor) ---------------------------------------------
    auto* genres = new FormCard(QStringLiteral("grid"), tr("Genres"));
    m_genreHost = new QWidget;
    m_genreFlow = new FlowLayout(m_genreHost, 0, 6, 6);
    genres->body()->addWidget(m_genreHost);
    m_genreInput = new QLineEdit;
    m_genreInput->setPlaceholderText(tr("Add a genre and press Enter"));
    connect(m_genreInput, &QLineEdit::returnPressed, this, [this] {
        addGenre_(m_genreInput->text());
        m_genreInput->clear();
    });
    genres->body()->addWidget(m_genreInput);
    tab->addWidget(genres);
    rebuildGenreChips_();

    m_overview = addText(QStringLiteral("film"), tr("Overview"), m_movie.overview, 150);
    m_notes    = addText(QStringLiteral("edit"), tr("Notes"), m_movie.notes, 90);

    // ---- Custom fields -----------------------------------------------------
    // DP4 power users keep a lot in here (watched dates, shelf slots, lending
    // notes). Order is positional in the DB, so the table's row order is the
    // stored order.
    auto* custom = new FormCard(QStringLiteral("list"), tr("Custom fields"));
    m_customFields = new QTableWidget(0, 2);
    m_customFields->setHorizontalHeaderLabels({tr("Name"), tr("Value")});
    m_customFields->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_customFields->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_customFields->verticalHeader()->setVisible(false);
    m_customFields->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_customFields->setFixedHeight(140);
    for (const auto& field : m_movie.customFields) {
        const int row = m_customFields->rowCount();
        m_customFields->insertRow(row);
        m_customFields->setItem(row, 0, new QTableWidgetItem(field.name));
        m_customFields->setItem(row, 1, new QTableWidgetItem(field.value));
    }
    custom->body()->addWidget(m_customFields);

    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(6);
    auto* addField    = new QPushButton(icon(QStringLiteral("add")), tr("Add field"));
    auto* removeField = new QPushButton(icon(QStringLiteral("trash")), tr("Remove field"));
    connect(addField, &QPushButton::clicked, this, [this] {
        const int row = m_customFields->rowCount();
        m_customFields->insertRow(row);
        m_customFields->setItem(row, 0, new QTableWidgetItem);
        m_customFields->setItem(row, 1, new QTableWidgetItem);
        m_customFields->editItem(m_customFields->item(row, 0));
    });
    connect(removeField, &QPushButton::clicked, this, [this] {
        const int row = m_customFields->currentRow();
        if (row >= 0) m_customFields->removeRow(row);
    });
    buttons->addWidget(addField);
    buttons->addWidget(removeField);
    buttons->addStretch();
    custom->body()->addLayout(buttons);
    tab->addWidget(custom);

    // DP4's <MyLinks> is a free-text body of unclear shape, so it is edited
    // and stored verbatim rather than parsed into structured link entries.
    m_myLinks = addText(QStringLiteral("link"), tr("My links"), m_movie.myLinks, 70);
    tab->addStretch();
}

void EditMovieDialog::buildCoversTab_(QVBoxLayout* tab)
{
    m_coverFrontPreview = new QLabel;
    m_coverBackPreview = new QLabel;
    auto* row = new QHBoxLayout;
    row->setSpacing(14);
    row->addWidget(makeCoverPanel_(tr("Front cover"), m_coverFrontPreview,
                                   &m_chooseFrontCover, &m_clearFrontCover));
    row->addWidget(makeCoverPanel_(tr("Back cover"), m_coverBackPreview,
                                   &m_chooseBackCover, &m_clearBackCover));
    tab->addLayout(row);
    tab->addStretch();

    connect(m_chooseFrontCover, &QPushButton::clicked, this,
            [this] { pickCover_(true); });
    connect(m_chooseBackCover, &QPushButton::clicked, this,
            [this] { pickCover_(false); });
    connect(m_clearFrontCover, &QPushButton::clicked, this, [this] {
        m_pendingFrontCoverPath.clear();
        m_tmdbPosterPath.clear();
        m_movie.coverFrontPath.clear();
        updateCoverPreview_(m_coverFrontPreview, {});
    });
    connect(m_clearBackCover, &QPushButton::clicked, this, [this] {
        m_pendingBackCoverPath.clear();
        m_movie.coverBackPath.clear();
        updateCoverPreview_(m_coverBackPreview, {});
    });

    for (QLabel* preview : {m_coverFrontPreview, m_coverBackPreview})
        CoverViewer::attach(preview, [this, preview] { return m_fullCovers.value(preview); });
    updateCoverPreview_(m_coverFrontPreview, m_movie.coverFrontPath);
    updateCoverPreview_(m_coverBackPreview, m_movie.coverBackPath);
}

void EditMovieDialog::buildTmdbUi_(QVBoxLayout* tab)
{
    auto* card = new FormCard(QStringLiteral("search"), tr("Data from TMDb"));
    QVBoxLayout* root = card->body();

    if (!m_tmdb || !m_tmdb->hasApiKey()) {
        auto* label = new QLabel(
            tr("TMDb is not configured. You can still enter and save the title manually."));
        label->setWordWrap(true);
        label->setEnabled(false);
        root->addWidget(label);
        tab->addWidget(card);
        tab->addStretch();
        return;
    }
    tab->addWidget(card, 1);

    auto* searchRow = new QHBoxLayout;
    searchRow->setSpacing(8);
    m_tmdbSearch = new QLineEdit(m_movie.title);
    m_tmdbSearch->setPlaceholderText(tr("Search TMDb by title"));
    auto* searchBtn = new QPushButton(icon(QStringLiteral("search")), tr("Search"));
    connect(searchBtn, &QPushButton::clicked, this, &EditMovieDialog::runTmdbSearch_);
    connect(m_tmdbSearch, &QLineEdit::returnPressed, this, &EditMovieDialog::runTmdbSearch_);
    searchRow->addWidget(m_tmdbSearch, 1);
    searchRow->addWidget(searchBtn);
    root->addLayout(searchRow);

    m_tmdbStatus = new QLabel(tr("Search TMDb to prefill fields and link this title."));
    m_tmdbStatus->setWordWrap(true);
    m_tmdbStatus->setObjectName(QStringLiteral("fieldLabel"));
    root->addWidget(m_tmdbStatus);

    m_tmdbResults = new QListWidget;
    m_tmdbResults->setMinimumHeight(260);
    m_tmdbResults->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tmdbResults->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(m_tmdbResults, &QListWidget::currentItemChanged, this,
            &EditMovieDialog::updateTmdbButtons_);
    root->addWidget(m_tmdbResults, 1);

    auto* actionRow = new QHBoxLayout;
    actionRow->setSpacing(8);
    actionRow->addStretch();
    if (!m_isNew) {
        m_tmdbPreview = new QPushButton(tr("Preview…"));
        m_tmdbPreview->setToolTip(tr("Shows what would change and lets you choose"));
        connect(m_tmdbPreview, &QPushButton::clicked, this, [this] { requestTmdbDetails_(true); });
        actionRow->addWidget(m_tmdbPreview);
    }
    m_tmdbApply = new QPushButton(tr("Apply selected TMDb data"));
    connect(m_tmdbApply, &QPushButton::clicked, this, [this] { requestTmdbDetails_(false); });
    actionRow->addWidget(m_tmdbApply);
    root->addLayout(actionRow);
    updateTmdbButtons_();
}

void EditMovieDialog::updateTmdbButtons_()
{
    const QListWidgetItem* item = m_tmdbResults ? m_tmdbResults->currentItem() : nullptr;
    const bool ready = m_pendingTmdbId <= 0 && item && item->data(Qt::UserRole).toInt() > 0;
    for (QPushButton* button : {m_tmdbPreview, m_tmdbApply})
        if (button) button->setEnabled(ready);
}

void EditMovieDialog::requestTmdbDetails_(bool preview)
{
    if (!m_tmdb || !m_tmdbResults || !m_tmdbResults->currentItem()) return;
    const int tmdbId = m_tmdbResults->currentItem()->data(Qt::UserRole).toInt();
    if (tmdbId <= 0) return;
    m_pendingTmdbId  = tmdbId;
    m_previewPending = preview;
    updateTmdbButtons_();
    if (m_tmdbStatus) m_tmdbStatus->setText(tr("Loading TMDb details..."));
    m_tmdb->getMovie(tmdbId);
}

void EditMovieDialog::runTmdbSearch_()
{
    if (!m_tmdb || !m_tmdbSearch) return;
    const QString title = m_tmdbSearch->text().trimmed();
    if (title.isEmpty()) return;

    m_pendingTmdbId = 0;   // a reply still under way belongs to the old results
    m_tmdbCandidates.clear();
    if (m_tmdbResults) m_tmdbResults->clear();
    updateTmdbButtons_();
    if (m_tmdbStatus) m_tmdbStatus->setText(tr("Searching TMDb..."));
    m_tmdb->searchFor(m_tmdbRequestId, title, m_year ? m_year->value() : 0);
}

void EditMovieDialog::onTmdbSearchFinished_(quint64 requestId,
                                            const QList<TmdbCandidate>& candidates,
                                            const QString& error)
{
    if (requestId != m_tmdbRequestId || !m_tmdbResults) return;
    m_tmdbCandidates = candidates;
    m_tmdbResults->clear();
    updateTmdbButtons_();

    if (!error.isEmpty()) {
        if (m_tmdbStatus) m_tmdbStatus->setText(error);
        return;
    }
    if (candidates.isEmpty()) {
        if (m_tmdbStatus) m_tmdbStatus->setText(tr("No TMDb matches found."));
        return;
    }

    if (m_tmdbStatus) m_tmdbStatus->setText(tr("Select a match, then apply it."));
    for (const auto& c : candidates) {
        auto* row = makeTmdbResultRow_(c);
        auto* item = new QListWidgetItem(m_tmdbResults);
        item->setData(Qt::UserRole, c.id);
        item->setSizeHint(row->sizeHint());
        m_tmdbResults->setItemWidget(item, row);
    }
    if (m_tmdbResults->count() > 0)
        m_tmdbResults->setCurrentRow(0);
}

void EditMovieDialog::onTmdbMovieFinished_(const TmdbMovieDetails& details,
                                           const QString& error)
{
    if (m_pendingTmdbId <= 0) return;
    if (error.isEmpty() && details.id != m_pendingTmdbId) return;
    m_pendingTmdbId = 0;
    updateTmdbButtons_();

    if (!error.isEmpty()) {
        if (m_tmdbStatus) m_tmdbStatus->setText(error);
        return;
    }

    TmdbFieldValues proposed = tmdbProposedValues(details);
    if (proposed.posterPath.isEmpty()) {
        for (const auto& c : m_tmdbCandidates)
            if (c.id == details.id) proposed.posterPath = c.posterPath;
    }

    m_knownNames += proposed.studios + proposed.countries;

    const QList<TmdbChange> changes = tmdbChanges(currentTmdbValues_(), proposed);
    if (changes.isEmpty()) {
        if (m_tmdbStatus) m_tmdbStatus->setText(tr("Everything already matches TMDb."));
        return;
    }
    if (m_previewPending) {
        showTmdbPreview_(proposed, changes);
        return;
    }
    QList<TmdbField> fields;
    for (const TmdbChange& change : changes) fields << change.field;
    applyTmdbFields_(proposed, fields);
}

void EditMovieDialog::showTmdbPreview_(const TmdbFieldValues& proposed,
                                       const QList<TmdbChange>& changes)
{
    if (m_tmdbStatus) m_tmdbStatus->setText(tr("Select a match, then apply it."));
    auto* dialog = new TmdbPreviewDialog(changes, m_fullCovers.value(m_coverFrontPreview),
                                         m_tmdb, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog, proposed] {
        applyTmdbFields_(proposed, dialog->selectedFields());
    });
    dialog->open();
}

// What the form holds right now, including edits that are not saved yet.
TmdbFieldValues EditMovieDialog::currentTmdbValues_() const
{
    TmdbFieldValues v;
    v.title         = m_title->text();
    v.originalTitle = m_original->text();
    v.sortTitle     = m_sortTitle->text();
    v.year          = m_year->value();
    v.runtime       = m_runtime->value();
    v.genres        = m_genres;
    v.studios       = splitListText(m_studios->text(), m_knownNames);
    v.countries     = splitListText(m_countries->text(), m_knownNames);
    v.overview      = m_overview->toPlainText();
    v.posterPath    = m_tmdbPosterPath;
    v.tmdbId        = m_movie.tmdbId;
    return v;
}

void EditMovieDialog::applyTmdbFields_(const TmdbFieldValues& v, const QList<TmdbField>& fields)
{
    for (const TmdbField field : fields) {
        switch (field) {
        case TmdbField::Title:         m_title->setText(v.title); break;
        case TmdbField::OriginalTitle: m_original->setText(v.originalTitle); break;
        case TmdbField::SortTitle:     m_sortTitle->setText(v.sortTitle); break;
        case TmdbField::Year:          m_year->setValue(v.year); break;
        case TmdbField::Runtime:       m_runtime->setValue(v.runtime); break;
        case TmdbField::Genres:
            m_genres = v.genres;
            rebuildGenreChips_();
            break;
        case TmdbField::Studios:       m_studios->setText(joinListText(v.studios)); break;
        case TmdbField::Countries:     m_countries->setText(joinListText(v.countries)); break;
        case TmdbField::Overview:      m_overview->setPlainText(v.overview); break;
        case TmdbField::Poster:
            m_tmdbPosterPath = v.posterPath;
            m_pendingFrontCoverPath.clear();   // the last choice counts
            loadTmdbPosterPreview_(v.posterPath);
            break;
        case TmdbField::Link:          m_movie.tmdbId = v.tmdbId; break;
        }
    }
    if (m_tmdbStatus)
        m_tmdbStatus->setText(tr("TMDb data applied. Review the fields before saving."));
}

QWidget* EditMovieDialog::makeTmdbResultRow_(const TmdbCandidate& c)
{
    auto* widget = new QWidget(m_tmdbResults);
    auto* row = new QHBoxLayout(widget);
    row->setContentsMargins(6, 6, 6, 6);
    row->setSpacing(10);

    auto* poster = new QLabel(widget);
    poster->setFixedSize(74, 110);
    poster->setAlignment(Qt::AlignCenter);
    QPixmap placeholder(poster->size());
    placeholder.fill(QColor(70, 70, 70));
    poster->setPixmap(placeholder);
    row->addWidget(poster, 0, Qt::AlignTop);

    auto* text = new QVBoxLayout;
    text->setSpacing(3);

    QString titleText = c.title;
    if (c.year() > 0)
        titleText += QStringLiteral(" (%1)").arg(c.year());
    auto* title = new QLabel(titleText, widget);
    {
        QFont f = title->font();
        f.setPointSize(12);
        f.setBold(true);
        title->setFont(f);
    }
    title->setWordWrap(true);
    text->addWidget(title);

    if (!c.originalTitle.isEmpty() && c.originalTitle != c.title) {
        auto* original = new QLabel(c.originalTitle, widget);
        QFont f = original->font();
        f.setItalic(true);
        original->setFont(f);
        original->setWordWrap(true);
        text->addWidget(original);
    }

    if (!c.overview.isEmpty()) {
        auto* overview = new QLabel(c.overview, widget);
        overview->setWordWrap(true);
        overview->setMaximumHeight(48);
        text->addWidget(overview);
    }

    QStringList meta;
    if (!c.originalLanguage.isEmpty())
        meta << c.originalLanguage.toUpper();
    if (c.voteAverage > 0.0)
        meta << QStringLiteral("★ %1").arg(c.voteAverage, 0, 'f', 1);
    if (c.voteCount > 0)
        meta << tr("%n vote(s)", "", c.voteCount);
    meta << QStringLiteral("TMDb #%1").arg(c.id);

    auto* details = new QLabel(meta.join(QStringLiteral(" · ")), widget);
    details->setEnabled(false);
    text->addWidget(details);
    text->addStretch();
    row->addLayout(text, 1);

    if (!c.posterPath.isEmpty() && m_tmdb && m_tmdb->network()) {
        const QString url = m_tmdb->imageUrl(c.posterPath, QStringLiteral("w185"));
        if (!url.isEmpty()) {
            QPointer<QLabel> guard(poster);
            auto* reply = m_tmdb->network()->get(QNetworkRequest(QUrl(url)));
            connect(reply, &QNetworkReply::finished, this, [reply, guard]() {
                reply->deleteLater();
                if (!guard || reply->error() != QNetworkReply::NoError) return;
                QPixmap pix;
                pix.loadFromData(reply->readAll());
                if (!pix.isNull())
                    guard->setPixmap(pix.scaled(74, 110, Qt::KeepAspectRatio,
                                                Qt::SmoothTransformation));
            });
        }
    }

    return widget;
}

QWidget* EditMovieDialog::makeCoverPanel_(const QString& title, QLabel* preview,
                                          QPushButton** chooseButton,
                                          QPushButton** clearButton)
{
    auto* panel = new FormCard(QStringLiteral("disc"), title);

    preview->setObjectName(QStringLiteral("coverPreview"));
    preview->setFixedSize(280, 380);
    preview->setAlignment(Qt::AlignCenter);
    panel->body()->addWidget(preview, 0, Qt::AlignHCenter);

    *chooseButton = new QPushButton(icon(QStringLiteral("import")), tr("Choose image..."));
    *clearButton  = new QPushButton(icon(QStringLiteral("trash")), tr("Clear"));
    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(6);
    buttons->addWidget(*chooseButton, 1);
    buttons->addWidget(*clearButton);
    panel->body()->addLayout(buttons);
    return panel;
}

void EditMovieDialog::addGenre_(const QString& genre)
{
    const QString g = genre.trimmed();
    if (g.isEmpty()) return;
    // Case-insensitive dedupe so "Action" isn't added twice.
    for (const QString& existing : m_genres)
        if (existing.compare(g, Qt::CaseInsensitive) == 0) return;
    m_genres << g;
    rebuildGenreChips_();
}

void EditMovieDialog::rebuildGenreChips_()
{
    // Clear existing chips.
    while (QLayoutItem* item = m_genreFlow->takeAt(0)) {
        if (QWidget* w = item->widget()) w->deleteLater();
        delete item;
    }
    for (int i = 0; i < m_genres.size(); ++i) {
        const QString g = m_genres.at(i);
        m_genreFlow->addWidget(makeChip(g, m_genreHost, [this, g] {
            m_genres.removeAll(g);
            rebuildGenreChips_();
        }));
    }
    m_genreHost->setVisible(!m_genres.isEmpty());
}

void EditMovieDialog::updateCoverPreview_(QLabel* label, const QString& path)
{
    if (label) showCover_(label, QPixmap(path));
}

void EditMovieDialog::showCover_(QLabel* label, const QPixmap& pix)
{
    m_fullCovers[label] = pix;
    CoverViewer::setEnlargeable(label, !pix.isNull());
    if (pix.isNull()) {
        label->setText(tr("No cover"));
    } else {
        const qreal dpr = devicePixelRatioF();
        QPixmap scaled = pix.scaled((label->size() - QSize(2, 2)) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(dpr);
        label->setPixmap(scaled);
    }
    if (label == m_coverFrontPreview) showHeaderCover_();
}

void EditMovieDialog::loadTmdbPosterPreview_(const QString& posterPath)
{
    if (!m_tmdb || !m_tmdb->network() || posterPath.isEmpty() || !m_coverFrontPreview)
        return;

    const QString url = m_tmdb->imageUrl(posterPath, QStringLiteral("w500"));
    if (url.isEmpty()) return;

    auto* reply = m_tmdb->network()->get(QNetworkRequest(QUrl(url)));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this, [this, reply, posterPath]() {
        // Another cover may have been chosen while this one was loading.
        if (reply->error() != QNetworkReply::NoError || posterPath != m_tmdbPosterPath) return;
        QPixmap pix;
        pix.loadFromData(reply->readAll());
        if (!pix.isNull()) showCover_(m_coverFrontPreview, pix);
    });
}

void EditMovieDialog::pickCover_(bool front)
{
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Select cover image"), {},
        tr("Images (*.jpg *.jpeg *.png *.webp *.bmp);;All files (*.*)"));
    if (file.isEmpty()) return;

    if (front) {
        m_pendingFrontCoverPath = file;
        m_tmdbPosterPath.clear();
        updateCoverPreview_(m_coverFrontPreview, file);
    } else {
        m_pendingBackCoverPath = file;
        updateCoverPreview_(m_coverBackPreview, file);
    }
}

void EditMovieDialog::commit_()
{
    m_movie.title         = m_title->text().trimmed();
    if (m_movie.title.isEmpty()) {
        m_title->setFocus();
        return;
    }
    m_movie.originalTitle = m_original->text().trimmed();
    m_movie.sortTitle     = m_sortTitle->text().trimmed();
    m_movie.distTrait     = m_distTrait->text().trimmed();
    m_movie.productionYear     = m_year->value();
    m_movie.runningTimeMinutes = m_runtime->value();
    m_movie.format        = m_format->currentData().toString();
    m_movie.rating.system = m_ratingSystem->text().trimmed();
    m_movie.rating.value  = m_ratingValue->text().trimmed();
    m_movie.rating.age    = m_ratingAge->value();
    m_movie.review.film   = m_rating->value();
    m_movie.studios       = splitListText(m_studios->text(), m_knownNames);
    m_movie.mediaCompanies = splitListText(m_mediaCompanies->text(), m_knownNames);
    m_movie.countriesOfOrigin = splitListText(m_countries->text(), m_knownNames);
    m_movie.locationId    = m_location->text().trimmed();
    m_movie.purchase.place = m_purchasePlace->text().trimmed();
    m_movie.genres        = m_genres;
    m_movie.overview      = m_overview->toPlainText();
    m_movie.notes         = m_notes->toPlainText();

    m_movie.review.video  = m_ratingVideo->value();
    m_movie.review.audio  = m_ratingAudio->value();
    m_movie.review.extras = m_ratingExtras->value();

    // Rebuild from the table. A row with no name has nothing to key the value
    // on, so it is dropped rather than stored as an unnamed field.
    m_movie.customFields.clear();
    for (int row = 0; row < m_customFields->rowCount(); ++row) {
        const QTableWidgetItem* nameItem  = m_customFields->item(row, 0);
        const QTableWidgetItem* valueItem = m_customFields->item(row, 1);
        const QString name = nameItem ? nameItem->text().trimmed() : QString();
        if (name.isEmpty()) continue;
        CustomField field;
        field.name  = name;
        field.value = valueItem ? valueItem->text() : QString();
        m_movie.customFields << field;
    }

    m_movie.discs = m_discs->discs();

    m_movie.collectionNumber = m_collectionNumber->value();
    m_movie.countAs          = m_countAs->value();
    m_movie.wishPriority     = m_wishPriority->value();
    m_movie.myLinks          = m_myLinks->toPlainText();

    const QDate d = m_purchaseDate->date();
    m_movie.purchase.date = (d == kNoDate) ? QDate() : d;

    // formattedValue is the *source's* locale formatting and goes stale the
    // moment the amount or currency changes. Clear it on edit and let
    // displayAmount() fall back to "value currency" — synthesising a
    // replacement would guess at conventions we don't know.
    const auto applyAmount = [](MonetaryAmount& amount, const QLineEdit* value,
                                const QLineEdit* currency) {
        const QString nextValue    = value->text().trimmed();
        const QString nextCurrency = currency->text().trimmed();
        if (nextValue == amount.value && nextCurrency == amount.denominationType)
            return;
        amount.value            = nextValue;
        amount.denominationType = nextCurrency;
        amount.formattedValue.clear();
        amount.denominationDescription.clear();
    };
    applyAmount(m_movie.purchase.price, m_purchasePrice, m_purchaseCurrency);
    applyAmount(m_movie.srp, m_srp, m_srpCurrency);

    // Only re-derive IsPartOfOwnedCollection when the user actually changed
    // the status — otherwise an imported "Order" entry would silently be
    // reclassified as owned on the next unrelated edit.
    const QString status = m_status->currentData().toString();
    if (status != m_movie.membership.type) {
        m_movie.membership.type = status;
        m_movie.membership.isPartOfOwnedCollection =
            !isWishlistMembership(m_movie.membership);
    }
    if (m_movie.membership.type.isEmpty())
        m_movie.membership.type = QStringLiteral("Owned");
    if (!m_movie.profileTimestamp.isValid())
        m_movie.profileTimestamp = QDateTime::currentDateTime();
    m_movie.lastEdited = QDateTime::currentDateTime();
    accept();
}

} // namespace xyz

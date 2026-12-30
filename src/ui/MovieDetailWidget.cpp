#include "ui/MovieDetailWidget.h"

#include "ui/CoverArt.h"
#include "ui/CoverCache.h"
#include "ui/CoverViewer.h"
#include "ui/FlowLayout.h"
#include "ui/IconFactory.h"
#include "ui/Theme.h"

#include <QDate>
#include <QEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPixmapCache>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStringList>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace xyz {

namespace {

// Normalise a free-text field (overview / notes) for display in a RichText
// QLabel. Source data is inconsistent: some descriptions carry HTML markup
// (<b>, <i>, …), others are plain text. QLabel's default Qt::AutoText decides
// per-string via Qt::mightBeRichText(), which only inspects the start of the
// text — so a <b> in the *middle* of an otherwise plain overview (e.g. "The
// Whale") is shown literally, while another title renders fine. We sidestep
// that heuristic: if the text contains a recognised inline HTML tag, render it
// as-is; otherwise escape it (so a stray "<" stays literal) and turn newlines
// into <br> so plain multi-line text keeps its breaks. The label must be set to
// Qt::RichText for this to take effect.
QString toDisplayHtml(const QString& text)
{
    static const QRegularExpression htmlTag(
        QStringLiteral("</?(b|i|em|strong|u|s|br|p|ul|ol|li|h[1-6]|span|div|a|blockquote|sub|sup)\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    if (htmlTag.match(text).hasMatch())
        return text;   // already HTML — render the tags
    QString escaped = text.toHtmlEscaped();
    escaped.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    return escaped;
}

} // namespace

// ---------------------------------------------------------------------------
// StarBar — paints a 0..5 star rating (xp-stars). No Q_OBJECT (paint-only).
// ---------------------------------------------------------------------------
class StarBar : public QWidget {
public:
    explicit StarBar(int px = 16, QWidget* parent = nullptr)
        : QWidget(parent), m_px(px) {}

    void setValue(int v) { m_value = qBound(0, v, 5); update(); }

    QSize sizeHint() const override
    {
        return { 5 * m_px + 4 * m_gap, m_px };
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const qreal dpr = devicePixelRatioF();
        int x = 0;
        for (int i = 0; i < 5; ++i) {
            const QColor c = (i < m_value) ? Theme::starOn() : Theme::starOff();
            p.drawPixmap(x, 0, IconFactory::pixmap(QStringLiteral("star"), c,
                                                   m_px, 1.0, dpr));
            x += m_px + m_gap;
        }
    }

private:
    int m_px;
    int m_gap = 2;
    int m_value = 0;
};

namespace {

void clearLayout(QLayout* layout)
{
    if (!layout) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* w = item->widget()) w->deleteLater();
        if (QLayout* child = item->layout()) clearLayout(child);
        delete item;
    }
}

QLabel* captionLabel(const QString& text)
{
    auto* l = new QLabel(text.toUpper());
    QFont f = l->font();
    f.setPointSizeF(8.0);
    f.setBold(true);
    l->setFont(f);
    l->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::current().text3.name()));
    return l;
}

// `rich` pins the label to Qt::RichText for values that went through
// toDisplayHtml(); see the free-text note in CLAUDE.md — Qt::AutoText decides
// per string and gets it wrong for text whose first tag follows a newline.
QLabel* valueLabel(const QString& text, bool rich = false)
{
    auto* l = new QLabel(text);
    l->setWordWrap(true);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (rich) l->setTextFormat(Qt::RichText);
    l->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::current().text.name()));
    return l;
}

// "4K UHD", or "Blu-ray + 4K UHD" for a combo pack.
QString mediaTypesLabel(const Movie& m)
{
    QStringList labels;
    for (const QString& type : allMediaTypes(m)) labels << Theme::formatBadge(type).label;
    return labels.join(QStringLiteral(" + "));
}

// Heading inside the cast or crew list; the end of a group is just a line.
QWidget* makeDivider(const Person& divider)
{
    const Palette& pal = Theme::current();
    if (divider.role.isEmpty()) {
        auto* line = new QFrame;
        line->setFixedHeight(1);
        line->setStyleSheet(QStringLiteral("background:%1;border:none;").arg(pal.border.name()));
        return line;
    }
    auto* l = new QLabel(divider.role);
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    l->setContentsMargins(0, 10, 0, 2);
    QFont f = l->font();
    f.setBold(true);
    if (divider.dividerType == u"Episode") f.setPointSizeF(f.pointSizeF() * 1.15);
    l->setFont(f);
    l->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text2.name()));
    return l;
}

QWidget* makeField(const QString& label, const QString& value, bool rich = false)
{
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(3);
    v->addWidget(captionLabel(label));
    v->addWidget(valueLabel(value, rich));
    return w;
}

QLabel* subhead(const QString& text)
{
    auto* l = new QLabel(text.toUpper());
    QFont f = l->font();
    f.setPointSizeF(8.5);
    f.setBold(true);
    l->setFont(f);
    l->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::current().text3.name()));
    return l;
}

QLabel* chip(const QString& text)
{
    const Palette& p = Theme::current();
    auto* l = new QLabel(text);
    l->setStyleSheet(QStringLiteral(
        "QLabel{background:%1;color:%2;border:1px solid %3;"
        "border-radius:11px;padding:3px 10px;}")
        .arg(p.panel3.name(), p.text2.name(), p.border.name()));
    return l;
}

// DP4 writes its event types in English whatever the export's locale, and
// LoanOps keeps writing the same vocabulary. Map the known ones to translated
// labels and pass anything unfamiliar through unchanged.
QString eventTypeLabel(const QString& type)
{
    if (type.compare(QLatin1String("Borrowed"), Qt::CaseInsensitive) == 0)
        return MovieDetailWidget::tr("Lent out");
    if (type.compare(QLatin1String("Returned"), Qt::CaseInsensitive) == 0)
        return MovieDetailWidget::tr("Returned");
    if (type.compare(QLatin1String("Watched"), Qt::CaseInsensitive) == 0)
        return MovieDetailWidget::tr("Watched");
    return type;
}

QLabel* dotSep()
{
    auto* l = new QLabel(QStringLiteral("·"));
    l->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::current().text3.name()));
    return l;
}

} // namespace

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------
MovieDetailWidget::MovieDetailWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("detailPane"));
    // Resizable via the splitter — keep a sane minimum so the cover + text
    // column never collapse. The default width is set through the splitter
    // sizes / persisted splitter state in MainWindow.
    setMinimumWidth(360);
    buildUi_();
    clearSelection();
}

void MovieDetailWidget::buildUi_()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_stack = new QStackedWidget;
    root->addWidget(m_stack);

    // --- Placeholder (page 0) ---------------------------------------------
    {
        auto* ph = new QWidget;
        auto* v  = new QVBoxLayout(ph);
        v->setAlignment(Qt::AlignCenter);
        v->setSpacing(16);

        auto* icon = new QLabel;
        icon->setPixmap(IconFactory::pixmap(QStringLiteral("film"),
                                            Theme::current().text3, 46, 1.1,
                                            devicePixelRatioF()));
        icon->setAlignment(Qt::AlignCenter);
        v->addWidget(icon);

        auto* text = new QLabel(tr("Select a movie from the collection\nto see its details."));
        text->setAlignment(Qt::AlignCenter);
        text->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::current().text3.name()));
        v->addWidget(text);

        m_stack->addWidget(ph);
    }

    // --- Content (page 1) -------------------------------------------------
    auto* content = new QWidget;
    content->setObjectName(QStringLiteral("detailInner"));
    auto* cl = new QVBoxLayout(content);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);

    buildHeader_(cl);

    // Loan banner.
    m_loanBanner = new QFrame;
    auto* lb = new QHBoxLayout(m_loanBanner);
    lb->setContentsMargins(12, 8, 12, 8);
    lb->setSpacing(8);
    m_loanIcon = new QLabel;
    m_loanText = new QLabel;
    lb->addWidget(m_loanIcon);
    lb->addWidget(m_loanText, 1);

    // The wrapper stays visible for every title: the warning frame above only
    // appears while something is lent out, but the action below is how you
    // lend in the first place, so it must be reachable from any title.
    m_loanWrap = new QWidget;
    auto* bw = new QVBoxLayout(m_loanWrap);
    bw->setContentsMargins(16, 0, 16, 5);
    bw->setSpacing(6);
    bw->addWidget(m_loanBanner);

    auto* loanActions = new QHBoxLayout;
    loanActions->setContentsMargins(0, 0, 0, 0);
    m_loanButton = new QPushButton;
    m_loanButton->setCursor(Qt::PointingHandCursor);
    connect(m_loanButton, &QPushButton::clicked, this, [this] {
        if (m_current.loan.loaned) Q_EMIT returnRequested();
        else                       Q_EMIT lendRequested();
    });
    loanActions->addWidget(m_loanButton);
    loanActions->addStretch();
    bw->addLayout(loanActions);

    cl->addWidget(m_loanWrap);

    buildTabs_(cl);

    m_stack->addWidget(content);
}

void MovieDetailWidget::buildHeader_(QVBoxLayout* contentLayout)
{
    auto* head = new QWidget;
    auto* h = new QHBoxLayout(head);
    h->setContentsMargins(16, 12, 16, 10);
    h->setSpacing(14);

    // Cover column: the image plus the flip affordance. A caption link is more
    // discoverable than an overlay icon and costs no per-paint work.
    auto* coverColumn = new QVBoxLayout;
    coverColumn->setSpacing(5);
    m_cover = new QLabel;
    m_cover->setFixedSize(150, 225);
    m_cover->setAlignment(Qt::AlignCenter);
    CoverViewer::attach(m_cover, [this] {
        return QPixmap(m_showingBack ? m_current.coverBackPath : m_current.coverFrontPath);
    });
    coverColumn->addWidget(m_cover);

    m_coverFlip = captionLabel(tr("Show back"));
    m_coverFlip->setAlignment(Qt::AlignHCenter);
    m_coverFlip->setCursor(Qt::PointingHandCursor);
    m_coverFlip->installEventFilter(this);
    m_coverFlip->setVisible(false);
    coverColumn->addWidget(m_coverFlip);
    coverColumn->addStretch();
    h->addLayout(coverColumn);

    auto* main = new QVBoxLayout;
    main->setSpacing(0);

    m_title = new QLabel;
    m_title->setWordWrap(true);
    { QFont f = m_title->font(); f.setPointSize(17); f.setBold(true); m_title->setFont(f); }
    main->addWidget(m_title);

    m_original = new QLabel;
    m_original->setWordWrap(true);
    { QFont f = m_original->font(); f.setItalic(true); m_original->setFont(f); }
    main->addSpacing(3);
    main->addWidget(m_original);

    m_metaRow = new QWidget;
    m_metaLayout = new QHBoxLayout(m_metaRow);
    m_metaLayout->setContentsMargins(0, 0, 0, 0);
    m_metaLayout->setSpacing(8);
    main->addSpacing(10);
    main->addWidget(m_metaRow);

    m_chips = new QWidget;
    new FlowLayout(m_chips, 0, 6, 6);
    main->addSpacing(11);
    main->addWidget(m_chips);

    m_ratingRow = new QWidget;
    auto* rr = new QHBoxLayout(m_ratingRow);
    rr->setContentsMargins(0, 0, 0, 0);
    rr->setSpacing(22);

    m_filmRatingBlock = new QWidget;
    auto* ratingBlock = new QVBoxLayout(m_filmRatingBlock);
    ratingBlock->setContentsMargins(0, 0, 0, 0);
    ratingBlock->setSpacing(4);
    m_stars = new StarBar(16);
    ratingBlock->addWidget(m_stars);
    m_ratingCap = captionLabel(tr("My rating"));
    ratingBlock->addWidget(m_ratingCap);
    rr->addWidget(m_filmRatingBlock);

    // DP4 rates four axes; the film score stays prominent and the technical
    // ones sit beside it, each hidden when unrated.
    m_subRatings = new QWidget;
    auto* sub = new QGridLayout(m_subRatings);
    sub->setContentsMargins(0, 0, 0, 0);
    sub->setHorizontalSpacing(8);
    sub->setVerticalSpacing(2);
    const auto addAxis = [this, sub](const QString& caption, int row,
                                     QLabel** cap, StarBar** bar) {
        *cap = captionLabel(caption);
        *bar = new StarBar(11);
        sub->addWidget(*cap, row, 0);
        sub->addWidget(*bar, row, 1);
    };
    addAxis(tr("Video"),  0, &m_capVideo,  &m_starsVideo);
    addAxis(tr("Audio"),  1, &m_capAudio,  &m_starsAudio);
    addAxis(tr("Extras"), 2, &m_capExtras, &m_starsExtras);
    rr->addWidget(m_subRatings);

    rr->addStretch();
    main->addSpacing(16);
    main->addWidget(m_ratingRow);

    auto* actions = new QHBoxLayout;
    actions->setSpacing(8);
    m_tmdbBtn = new QPushButton(tr("Find on TMDb…"));
    m_tmdbBtn->setObjectName(QStringLiteral("primary"));
    m_tmdbBtn->setCursor(Qt::PointingHandCursor);
    connect(m_tmdbBtn, &QPushButton::clicked, this, &MovieDetailWidget::tmdbSearchRequested);
    actions->addWidget(m_tmdbBtn);
    actions->addStretch();
    main->addSpacing(18);
    main->addLayout(actions);
    main->addStretch();

    h->addLayout(main, 1);
    contentLayout->addWidget(head);
}

void MovieDetailWidget::buildTabs_(QVBoxLayout* contentLayout)
{
    m_tabs = new QTabWidget;
    m_tabs->setDocumentMode(true);

    const auto makePage = [](QVBoxLayout*& outLayout) -> QScrollArea* {
        auto* area = new QScrollArea;
        area->setWidgetResizable(true);
        area->setFrameShape(QFrame::NoFrame);
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto* page = new QWidget;
        outLayout = new QVBoxLayout(page);
        outLayout->setContentsMargins(16, 12, 16, 16);
        outLayout->setSpacing(0);
        area->setWidget(page);
        return area;
    };

    // --- Overview ---------------------------------------------------------
    {
        QVBoxLayout* l = nullptr;
        auto* area = makePage(l);
        m_overviewText = new QLabel;
        m_overviewText->setWordWrap(true);
        m_overviewText->setTextFormat(Qt::RichText);
        m_overviewText->setTextInteractionFlags(Qt::TextSelectableByMouse);
        { QFont f = m_overviewText->font(); f.setPointSizeF(f.pointSizeF() + 0.5); m_overviewText->setFont(f); }
        l->addWidget(m_overviewText);

        auto* facts = new QWidget;
        m_factsGrid = new QGridLayout(facts);
        m_factsGrid->setContentsMargins(0, 0, 0, 0);
        m_factsGrid->setHorizontalSpacing(22);
        m_factsGrid->setVerticalSpacing(16);
        m_factsGrid->setColumnStretch(0, 1);
        m_factsGrid->setColumnStretch(1, 1);
        l->addSpacing(22);
        l->addWidget(facts);

        m_bonusSection = new QWidget;
        auto* bs = new QVBoxLayout(m_bonusSection);
        bs->setContentsMargins(0, 0, 0, 0);
        bs->setSpacing(9);
        bs->addWidget(subhead(tr("Bonus features")));
        auto* bonusItems = new QWidget;
        m_bonusLayout = new QVBoxLayout(bonusItems);
        m_bonusLayout->setContentsMargins(0, 0, 0, 0);
        m_bonusLayout->setSpacing(9);
        bs->addWidget(bonusItems);
        l->addSpacing(8);
        l->addWidget(m_bonusSection);

        l->addStretch();
        m_tabs->addTab(area, tr("Overview"));
    }

    // --- Cast & Crew ------------------------------------------------------
    {
        QVBoxLayout* l = nullptr;
        auto* area = makePage(l);

        m_castSection = new QWidget;
        auto* cs = new QVBoxLayout(m_castSection);
        cs->setContentsMargins(0, 0, 0, 0);
        cs->setSpacing(12);
        cs->addWidget(subhead(tr("Cast")));
        auto* castItems = new QWidget;
        m_castLayout = new QVBoxLayout(castItems);
        m_castLayout->setContentsMargins(0, 0, 0, 0);
        m_castLayout->setSpacing(13);
        cs->addWidget(castItems);
        l->addWidget(m_castSection);

        m_crewSection = new QWidget;
        auto* cw = new QVBoxLayout(m_crewSection);
        cw->setContentsMargins(0, 0, 0, 0);
        cw->setSpacing(0);
        cw->addWidget(subhead(tr("Crew")));
        auto* crewItems = new QWidget;
        m_crewLayout = new QVBoxLayout(crewItems);
        m_crewLayout->setContentsMargins(0, 0, 0, 0);
        m_crewLayout->setSpacing(0);
        cw->addWidget(crewItems);
        l->addSpacing(24);
        l->addWidget(m_crewSection);

        l->addStretch();
        m_tabs->addTab(area, tr("Cast && Crew"));
    }

    // --- Tech -------------------------------------------------------------
    {
        QVBoxLayout* l = nullptr;
        auto* area = makePage(l);
        auto* spec = new QWidget;
        m_specGrid = new QGridLayout(spec);
        m_specGrid->setContentsMargins(0, 0, 0, 0);
        m_specGrid->setHorizontalSpacing(22);
        m_specGrid->setVerticalSpacing(18);
        m_specGrid->setColumnStretch(0, 1);
        m_specGrid->setColumnStretch(1, 1);
        l->addWidget(spec);
        l->addStretch();
        m_tabs->addTab(area, tr("Tech"));
    }

    // --- Discs ------------------------------------------------------------
    {
        QVBoxLayout* l = nullptr;
        auto* area = makePage(l);
        auto* discs = new QWidget;
        m_discsLayout = new QVBoxLayout(discs);
        m_discsLayout->setContentsMargins(0, 0, 0, 0);
        m_discsLayout->setSpacing(12);
        l->addWidget(discs);
        l->addStretch();
        m_tabs->addTab(area, tr("Discs"));
    }

    // --- Notes ------------------------------------------------------------
    {
        QVBoxLayout* l = nullptr;
        auto* area = makePage(l);
        m_notesText = new QLabel;
        m_notesText->setWordWrap(true);
        m_notesText->setTextFormat(Qt::RichText);
        m_notesText->setTextInteractionFlags(Qt::TextSelectableByMouse);
        l->addWidget(m_notesText);
        auto* extra = new QWidget;
        m_notesGrid = new QGridLayout(extra);
        m_notesGrid->setContentsMargins(0, 0, 0, 0);
        m_notesGrid->setHorizontalSpacing(22);
        m_notesGrid->setVerticalSpacing(16);
        m_notesGrid->setColumnStretch(0, 1);
        m_notesGrid->setColumnStretch(1, 1);
        l->addSpacing(20);
        l->addWidget(extra);

        m_customSection = new QWidget;
        auto* cf = new QVBoxLayout(m_customSection);
        cf->setContentsMargins(0, 0, 0, 0);
        cf->setSpacing(12);
        cf->addWidget(subhead(tr("Custom fields")));
        auto* customItems = new QWidget;
        m_customLayout = new QVBoxLayout(customItems);
        m_customLayout->setContentsMargins(0, 0, 0, 0);
        m_customLayout->setSpacing(12);
        cf->addWidget(customItems);
        l->addSpacing(20);
        l->addWidget(m_customSection);

        m_historySection = new QWidget;
        auto* hs = new QVBoxLayout(m_historySection);
        hs->setContentsMargins(0, 0, 0, 0);
        hs->setSpacing(9);
        hs->addWidget(subhead(tr("History")));
        auto* historyItems = new QWidget;
        m_historyLayout = new QVBoxLayout(historyItems);
        m_historyLayout->setContentsMargins(0, 0, 0, 0);
        m_historyLayout->setSpacing(5);
        hs->addWidget(historyItems);
        l->addSpacing(20);
        l->addWidget(m_historySection);

        l->addStretch();
        m_tabs->addTab(area, tr("Notes"));
    }

    // Fill a tab the first time it becomes visible for the current movie.
    connect(m_tabs, &QTabWidget::currentChanged, this,
            [this](int index) { populateTab_(index); });

    contentLayout->addWidget(m_tabs, 1);
}

// ---------------------------------------------------------------------------
// Population
// ---------------------------------------------------------------------------
void MovieDetailWidget::clearSelection()
{
    m_hasMovie = false;
    m_stack->setCurrentIndex(0);
}

void MovieDetailWidget::refreshTheme()
{
    if (m_hasMovie) updateFromMovie(m_current);
}

void MovieDetailWidget::updateFromMovie(const Movie& movie)
{
    m_current = movie;
    m_hasMovie = true;
    m_stack->setCurrentIndex(1);

    setUpdatesEnabled(false);
    populateHeader_(movie);

    // Lazily populate tabs: only rebuild the one the user is looking at; the
    // others are marked stale and filled when switched to. Rebuilding all four
    // (esp. the per-actor Cast & Crew widgets) on every selection change is
    // what made cursor navigation feel sluggish. The current tab is kept
    // across movies rather than reset to Overview.
    for (bool& done : m_tabPopulated) done = false;
    populateTab_(m_tabs ? m_tabs->currentIndex() : TabOverview);
    setUpdatesEnabled(true);
}

void MovieDetailWidget::populateTab_(int index)
{
    if (index < 0 || index >= TabCount || m_tabPopulated[index]) return;
    switch (index) {
    case TabOverview: populateOverview_(m_current); break;
    case TabCast:     populateCast_(m_current);     break;
    case TabTech:     populateTech_(m_current);     break;
    case TabDiscs:    populateDiscs_(m_current);    break;
    case TabNotes:    populateNotes_(m_current);    break;
    default: return;
    }
    m_tabPopulated[index] = true;
}

// Click the cover (or the caption beneath it) to flip between the front and
// back scans. QLabel has no clicked() signal and a whole subclass would be
// overkill for two widgets.
bool MovieDetailWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonRelease
        && watched == m_coverFlip
        && m_hasMovie && !m_current.coverBackPath.isEmpty()) {
        m_showingBack = !m_showingBack;
        applyCover_();
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void MovieDetailWidget::applyCover_()
{
    const Movie& m = m_current;
    const qreal dpr = devicePixelRatioF();
    const bool hasBack = !m.coverBackPath.isEmpty();
    if (!hasBack) m_showingBack = false;

    const QString path = m_showingBack ? m.coverBackPath : m.coverFrontPath;
    // A distinct cache variant per side, so the two never collide on one path
    // and CoverCache::bump() still invalidates both.
    const QString variant = m_showingBack ? QStringLiteral("detailback")
                                          : QStringLiteral("detail");

    QPixmap cover;
    if (!path.isEmpty()) {
        const QString key = CoverCache::key(path, variant);
        if (!QPixmapCache::find(key, &cover)) {
            // The one place that still decodes synchronously: a single image
            // per selection, unlike the delegates' many-per-frame paint paths.
            QPixmap raw(path);
            if (!raw.isNull()) {
                cover = raw.scaled(QSize(150, 225) * dpr, Qt::KeepAspectRatio,
                                   Qt::SmoothTransformation);
                cover.setDevicePixelRatio(dpr);
                QPixmapCache::insert(key, cover);
            }
        }
    }
    CoverViewer::setEnlargeable(m_cover, !cover.isNull());
    if (cover.isNull())
        cover = CoverArt::placeholder(m.title, m.productionYear, m.format,
                                      QSize(150, 225), true, dpr);
    m_cover->setPixmap(cover);

    m_coverFlip->setVisible(hasBack);
    if (hasBack) {
        m_coverFlip->setText(m_showingBack ? tr("Show front") : tr("Show back"));
        m_coverFlip->setStyleSheet(
            QStringLiteral("color:%1;").arg(Theme::current().accent.name()));
    }
}

void MovieDetailWidget::populateHeader_(const Movie& m)
{
    const Palette& pal = Theme::current();
    const qreal dpr = devicePixelRatioF();

    // Cover — always opens on the front when the selection changes.
    m_showingBack = false;
    applyCover_();

    // Title / original.
    m_title->setText(m.title);
    const bool hasOrig = !m.originalTitle.isEmpty() && m.originalTitle != m.title;
    m_original->setVisible(hasOrig);
    if (hasOrig) {
        m_original->setText(m.originalTitle);
        m_original->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text2.name()));
    }

    // Meta line.
    clearLayout(m_metaLayout);
    const auto addMeta = [&](QWidget* w) {
        if (m_metaLayout->count() > 0) m_metaLayout->addWidget(dotSep());
        m_metaLayout->addWidget(w);
    };
    if (m.productionYear > 0) {
        auto* l = new QLabel(QString::number(m.productionYear));
        l->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text2.name()));
        addMeta(l);
    }
    if (m.runningTimeMinutes > 0) {
        const int h = m.runningTimeMinutes / 60, mi = m.runningTimeMinutes % 60;
        const QString rt = h > 0 ? tr("%1 h %2 min").arg(h).arg(mi)
                                 : tr("%1 min").arg(mi);
        auto* l = new QLabel(rt);
        l->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text2.name()));
        addMeta(l);
    }
    if (const QString rating = ratingLabel(m.rating); !rating.isEmpty()) {
        auto* badge = new QLabel(rating);
        badge->setToolTip(m.rating.system);
        QFont f = badge->font(); f.setBold(true); f.setPointSizeF(f.pointSizeF() - 1); badge->setFont(f);
        badge->setStyleSheet(QStringLiteral(
            "QLabel{background:%1;color:white;border-radius:4px;padding:1px 7px;}")
            .arg(Theme::ageColor(m.rating.age).name()));
        addMeta(badge);
    }
    if (!m.countriesOfOrigin.isEmpty()) {
        auto* l = new QLabel(m.countriesOfOrigin.first());
        l->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text2.name()));
        addMeta(l);
    }
    m_metaRow->setVisible(m_metaLayout->count() > 0);

    // Genre chips.
    clearLayout(m_chips->layout());
    for (const QString& g : m.genres)
        m_chips->layout()->addWidget(chip(g));
    m_chips->setVisible(!m.genres.isEmpty());

    // Rating — four axes, each shown only when actually rated.
    const bool hasFilm = m.review.film > 0;
    m_filmRatingBlock->setVisible(hasFilm);
    if (hasFilm) {
        m_stars->setValue(qRound(m.review.film / 2.0));
        m_ratingCap->setText(tr("My rating · %1/10").arg(m.review.film).toUpper());
        m_ratingCap->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text3.name()));
    }

    const auto setAxis = [&pal](QLabel* cap, StarBar* bar, const QString& caption,
                                int value) {
        const bool has = value > 0;
        cap->setVisible(has);
        bar->setVisible(has);
        if (!has) return;
        bar->setValue(qRound(value / 2.0));
        cap->setText(QStringLiteral("%1 · %2/10").arg(caption).arg(value).toUpper());
        cap->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text3.name()));
    };
    setAxis(m_capVideo,  m_starsVideo,  tr("Video"),  m.review.video);
    setAxis(m_capAudio,  m_starsAudio,  tr("Audio"),  m.review.audio);
    setAxis(m_capExtras, m_starsExtras, tr("Extras"), m.review.extras);

    const bool hasSubRatings =
        m.review.video > 0 || m.review.audio > 0 || m.review.extras > 0;
    m_subRatings->setVisible(hasSubRatings);
    m_ratingRow->setVisible(hasFilm || hasSubRatings);

    // TMDb button.
    m_tmdbBtn->setText(m.tmdbId > 0 ? tr("Re-match on TMDb…") : tr("Find on TMDb…"));

    // Loan banner + action.
    m_loanButton->setText(m.loan.loaned ? tr("Take back") : tr("Lend out…"));
    m_loanBanner->setVisible(m.loan.loaned);
    if (m.loan.loaned) {
        const QColor accent = Theme::loanAccent();
        m_loanBanner->setStyleSheet(QStringLiteral(
            "QFrame{background:rgba(%1,%2,%3,0.14);border:1px solid rgba(%1,%2,%3,0.4);"
            "border-radius:6px;}")
            .arg(accent.red()).arg(accent.green()).arg(accent.blue()));
        m_loanIcon->setPixmap(IconFactory::pixmap(QStringLiteral("user"), accent, 14, 1.6, dpr));
        QString name = QStringLiteral("%1 %2").arg(m.loan.userFirstName, m.loan.userLastName).trimmed();
        QString text = name.isEmpty() ? tr("Loaned out") : tr("Loaned to %1").arg(name);
        if (m.loan.due.isValid())
            text += tr(" · due %1").arg(m.loan.due.toString(QStringLiteral("dd MMM yyyy")));
        m_loanText->setText(text);
        m_loanText->setStyleSheet(QStringLiteral("color:%1;font-weight:500;")
            .arg(Theme::isDark() ? QStringLiteral("#e9a94e") : QStringLiteral("#c47b1e")));
    }
}

void MovieDetailWidget::populateOverview_(const Movie& m)
{
    m_overviewText->setVisible(!m.overview.isEmpty());
    m_overviewText->setText(toDisplayHtml(m.overview));
    m_overviewText->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::current().text.name()));

    clearLayout(m_factsGrid);
    int idx = 0;
    const auto addFact = [&](const QString& label, const QString& value) {
        if (value.isEmpty()) return;
        m_factsGrid->addWidget(makeField(label, value), idx / 2, idx % 2);
        ++idx;
    };
    addFact(tr("Studio"), m.studios.join(QStringLiteral(", ")));
    addFact(tr("Format"), mediaTypesLabel(m));
    addFact(tr("Location"), m.locationId);
    QDate added = m.purchase.date.isValid() ? m.purchase.date
                                            : m.profileTimestamp.date();
    addFact(tr("Added"), added.isValid()
                ? added.toString(QStringLiteral("dd MMMM yyyy")) : QString());

    // Bonus features.
    clearLayout(m_bonusLayout);
    QStringList bonus = m.features;
    if (!m.otherFeatures.isEmpty()) bonus << m.otherFeatures;
    for (const QString& b : bonus) {
        auto* row = new QWidget;
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(9);
        auto* icon = new QLabel;
        icon->setPixmap(IconFactory::pixmap(QStringLiteral("check"),
                                            Theme::current().accent, 14, 1.8,
                                            devicePixelRatioF()));
        h->addWidget(icon, 0, Qt::AlignTop);
        h->addWidget(valueLabel(b), 1);
        m_bonusLayout->addWidget(row);
    }
    m_bonusSection->setVisible(!bonus.isEmpty());
}

void MovieDetailWidget::populateCast_(const Movie& m)
{
    const Palette& pal = Theme::current();

    clearLayout(m_castLayout);
    for (const auto& a : m.actors) {
        if (a.isDivider()) { m_castLayout->addWidget(makeDivider(a)); continue; }
        const QString name = QStringLiteral("%1 %2").arg(a.firstName, a.lastName).trimmed();
        auto* row = new QWidget;
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(12);

        // Avatar.
        QString initials;
        for (const QString& part : name.split(QChar(u' '), Qt::SkipEmptyParts)) {
            if (!part.isEmpty()) initials += part.at(0);
            if (initials.size() == 2) break;
        }
        auto* av = new QLabel(initials.toUpper());
        av->setFixedSize(38, 38);
        av->setAlignment(Qt::AlignCenter);
        av->setStyleSheet(QStringLiteral(
            "QLabel{background:%1;color:white;border-radius:19px;font-weight:600;}")
            .arg(Theme::avatarColor(name).name()));
        h->addWidget(av);

        auto* info = new QVBoxLayout;
        info->setSpacing(1);
        auto* nm = new QLabel(name);
        { QFont f = nm->font(); f.setBold(true); nm->setFont(f); }
        nm->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text.name()));
        info->addWidget(nm);
        if (!a.role.isEmpty()) {
            auto* rl = new QLabel(a.role);
            rl->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text2.name()));
            info->addWidget(rl);
        }
        h->addLayout(info, 1);
        m_castLayout->addWidget(row);
    }
    m_castSection->setVisible(!m.actors.isEmpty());

    clearLayout(m_crewLayout);
    for (const auto& c : m.credits) {
        if (c.isDivider()) { m_crewLayout->addWidget(makeDivider(c)); continue; }
        const QString name = QStringLiteral("%1 %2").arg(c.firstName, c.lastName).trimmed();
        QString job = c.creditType;
        if (!c.role.isEmpty() && c.role != c.creditType)
            job = job.isEmpty() ? c.role : job + QStringLiteral(" / ") + c.role;

        auto* row = new QWidget;
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 9, 0, 9);
        auto* jl = new QLabel(job);
        jl->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text2.name()));
        auto* nl = new QLabel(name);
        { QFont f = nl->font(); f.setWeight(QFont::Medium); nl->setFont(f); }
        nl->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text.name()));
        nl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        h->addWidget(jl);
        h->addStretch();
        h->addWidget(nl);

        // Hairline separator.
        row->setStyleSheet(QStringLiteral("border-bottom:1px solid %1;").arg(pal.border.name()));
        m_crewLayout->addWidget(row);
    }
    m_crewSection->setVisible(!m.credits.isEmpty());
}

void MovieDetailWidget::populateTech_(const Movie& m)
{
    clearLayout(m_specGrid);
    int idx = 0;
    const auto addSpec = [&](const QString& label, const QString& value) {
        if (value.isEmpty()) return;
        m_specGrid->addWidget(makeField(label, value), idx / 2, idx % 2);
        ++idx;
    };

    QStringList video;
    if (!m.videoFormat.videoStandard.isEmpty()) video << m.videoFormat.videoStandard;
    if (!m.videoFormat.dimensions.isEmpty())    video << m.videoFormat.dimensions;
    if (m.videoFormat.hdr10)                    video << QStringLiteral("HDR10");
    if (m.videoFormat.dolbyVision)              video << QStringLiteral("Dolby Vision");
    addSpec(tr("Video"), video.join(QStringLiteral(" · ")));
    addSpec(tr("Aspect ratio"), m.videoFormat.aspectRatio);

    QStringList audio;
    for (const auto& t : m.audioTracks) {
        QStringList parts;
        if (!t.content.isEmpty())  parts << t.content;
        if (!t.format.isEmpty())   parts << t.format;
        if (!t.channels.isEmpty()) parts << t.channels;
        audio << parts.join(QStringLiteral(" · "));
    }
    addSpec(tr("Audio"), audio.join(QChar(u'\n')));
    addSpec(tr("Subtitles"), m.subtitles.join(QStringLiteral(", ")));
    addSpec(tr("Regions"), m.regions.join(QStringLiteral(", ")));
    if (!m.discs.isEmpty())
        addSpec(tr("Discs"), (allMediaTypes(m).size() > 1 ? QStringLiteral("%1 (%2)")
                                                         : QStringLiteral("%1 × %2"))
                    .arg(m.discs.size()).arg(mediaTypesLabel(m)));
}

void MovieDetailWidget::populateDiscs_(const Movie& m)
{
    const Palette& pal = Theme::current();
    clearLayout(m_discsLayout);

    if (m.discs.isEmpty()) {
        auto* none = valueLabel(m.boxSet.isParent
            ? tr("The discs are listed with the titles in this box set.")
            : tr("No disc information for this title."));
        none->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text3.name()));
        m_discsLayout->addWidget(none);
        return;
    }

    int number = 0;
    for (const Disc& d : m.discs) {
        auto* card = new QFrame;
        card->setObjectName(QStringLiteral("discCard"));
        card->setStyleSheet(QStringLiteral(
            "QFrame#discCard{border:1px solid %1;border-radius:8px;}").arg(pal.border.name()));
        auto* v = new QVBoxLayout(card);
        v->setContentsMargins(14, 12, 14, 12);
        v->setSpacing(10);

        ++number;
        auto* title = new QLabel(d.descriptionSideA.isEmpty()
            ? tr("Disc %1").arg(number)
            : tr("Disc %1").arg(number) + QStringLiteral(" · ") + d.descriptionSideA);
        title->setTextFormat(Qt::PlainText);
        title->setWordWrap(true);
        { QFont f = title->font(); f.setBold(true); title->setFont(f); }
        title->setStyleSheet(QStringLiteral("color:%1;").arg(pal.text.name()));
        v->addWidget(title);

        auto* grid = new QGridLayout;
        grid->setHorizontalSpacing(22);
        grid->setVerticalSpacing(12);
        grid->setColumnStretch(0, 1);
        grid->setColumnStretch(1, 1);
        int idx = 0;
        const auto addField = [&](const QString& label, const QString& value) {
            if (value.isEmpty()) return;
            grid->addWidget(makeField(label, value), idx / 2, idx % 2, Qt::AlignTop);
            ++idx;
        };
        const auto layers = [](bool dual) { return dual ? tr("Dual-layered") : tr("Single-layered"); };

        // Only flipper discs have a side B worth naming.
        const bool sideB = d.dualSided || d.dualLayeredSideB || !d.descriptionSideB.isEmpty()
                        || !d.discIdSideB.isEmpty() || !d.labelSideB.isEmpty();
        addField(sideB ? tr("Label (side A)")   : tr("Label"),   d.labelSideA);
        addField(sideB ? tr("Disc ID (side A)") : tr("Disc ID"), groupedDiscId(d.discIdSideA));
        addField(sideB ? tr("Layers (side A)")  : tr("Layers"),  layers(d.dualLayeredSideA));
        if (sideB) {
            addField(tr("Content (side B)"), d.descriptionSideB);
            addField(tr("Label (side B)"),   d.labelSideB);
            addField(tr("Disc ID (side B)"), groupedDiscId(d.discIdSideB));
            addField(tr("Layers (side B)"),  layers(d.dualLayeredSideB));
        }
        addField(tr("Location"), d.location);
        addField(tr("Slot"),     d.slot);
        v->addLayout(grid);
        m_discsLayout->addWidget(card);
    }
}

void MovieDetailWidget::populateNotes_(const Movie& m)
{
    // Normalise each part for the RichText label, then join with paragraph
    // breaks so HTML renders and any plain-text newlines are preserved.
    QStringList parts;
    if (!m.notes.isEmpty())      parts << toDisplayHtml(m.notes);
    if (!m.easterEggs.isEmpty()) parts << toDisplayHtml(tr("Easter eggs: ") + m.easterEggs);
    QString notes = parts.join(QStringLiteral("<br><br>"));
    if (notes.isEmpty())
        notes = toDisplayHtml(tr("No notes for this title yet."));
    m_notesText->setText(notes);
    m_notesText->setStyleSheet(QStringLiteral("color:%1;").arg(
        m.notes.isEmpty() && m.easterEggs.isEmpty()
            ? Theme::current().text3.name() : Theme::current().text.name()));

    clearLayout(m_notesGrid);
    int idx = 0;
    const auto addField = [&](const QString& label, const QString& value, bool rich) {
        if (value.isEmpty()) return;
        m_notesGrid->addWidget(makeField(label, value, rich), idx / 2, idx % 2);
        ++idx;
    };
    const auto addFact = [&](const QString& label, const QString& value) {
        addField(label, value, false);
    };
    const auto addRichFact = [&](const QString& label, const QString& html) {
        addField(label, html, true);
    };
    QStringList purchase;
    if (m.purchase.date.isValid())
        purchase << m.purchase.date.toString(QStringLiteral("dd MMM yyyy"));
    const QString paid = displayAmount(m.purchase.price);
    if (!paid.isEmpty())
        purchase << paid;
    if (!m.purchase.place.isEmpty())
        purchase << m.purchase.place;
    addFact(tr("Purchase"), purchase.join(QStringLiteral(" · ")));
    addFact(tr("SRP"), displayAmount(m.srp));
    addFact(tr("Tags"), m.tags.join(QStringLiteral(", ")));

    // DP4 bookkeeping. All imported, none of it reachable before.
    if (m.collectionNumber > 0)
        addFact(tr("Collection no."), QString::number(m.collectionNumber));
    if (m.countAs != 1)
        addFact(tr("Counts as"), QString::number(m.countAs));
    if (isWishlistMembership(m.membership) && m.wishPriority > 0)
        addFact(tr("Wish priority"), QString::number(m.wishPriority));
    if (!m.myLinks.isEmpty())
        addRichFact(tr("My links"), toDisplayHtml(m.myLinks));

    // User-defined DP4 fields. Arbitrary names, so they get their own section
    // rather than being mixed into the fixed facts above.
    clearLayout(m_customLayout);
    for (const auto& field : m.customFields) {
        if (field.name.isEmpty() && field.value.isEmpty()) continue;
        m_customLayout->addWidget(makeField(field.name, field.value));
    }
    m_customSection->setVisible(!m.customFields.isEmpty());

    // Loan history. Imported DP4 events and locally created ones share the
    // same list, so sort by timestamp instead of trusting the stored order.
    clearLayout(m_historyLayout);
    QList<Event> history = m.events;
    std::sort(history.begin(), history.end(), [](const Event& a, const Event& b) {
        return a.timestamp > b.timestamp;   // newest first
    });
    for (const Event& e : history) {
        QStringList parts;
        if (e.timestamp.isValid())
            parts << e.timestamp.toString(QStringLiteral("dd MMM yyyy"));
        if (!e.type.isEmpty())
            parts << eventTypeLabel(e.type);
        const QString name =
            QStringLiteral("%1 %2").arg(e.userFirstName, e.userLastName).trimmed();
        if (!name.isEmpty()) parts << name;
        if (!e.note.isEmpty()) parts << e.note;
        if (parts.isEmpty()) continue;
        // One label per event rather than a field grid: the history can be
        // long, and every extra styled widget costs on each selection change.
        m_historyLayout->addWidget(valueLabel(parts.join(QStringLiteral("  ·  "))));
    }
    m_historySection->setVisible(m_historyLayout->count() > 0);
}

} // namespace xyz

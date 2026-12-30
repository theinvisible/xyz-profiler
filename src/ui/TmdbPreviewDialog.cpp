#include "ui/TmdbPreviewDialog.h"

#include "tmdb/TmdbClient.h"
#include "ui/CoverViewer.h"
#include "ui/Theme.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

namespace xyz {
namespace {

constexpr QSize kCoverSize(120, 180);

QLabel* headerCell(const QString& text)
{
    auto* label = new QLabel(text);
    QFont f = label->font();
    f.setBold(true);
    label->setFont(f);
    return label;
}

} // namespace

TmdbPreviewDialog::TmdbPreviewDialog(const QList<TmdbChange>& changes,
                                     const QPixmap& currentCover,
                                     TmdbClient* tmdb, QWidget* parent)
    : QDialog(parent), m_currentCover(currentCover), m_tmdb(tmdb)
{
    setWindowTitle(tr("Preview of TMDb Data"));
    setModal(true);
    resize(860, 720);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 12);
    root->setSpacing(12);

    auto* top = new QHBoxLayout;
    auto* hint = new QLabel(tr("Uncheck everything that should stay as it is."));
    hint->setWordWrap(true);
    top->addWidget(hint, 1);
    auto* all  = new QPushButton(tr("All"));
    auto* none = new QPushButton(tr("None"));
    for (QPushButton* b : {all, none}) b->setAutoDefault(false);
    connect(all, &QPushButton::clicked, this, [this] { setAllChecked_(true); });
    connect(none, &QPushButton::clicked, this, [this] { setAllChecked_(false); });
    top->addWidget(all);
    top->addWidget(none);
    root->addLayout(top);

    auto* content = new QWidget;
    auto* outer = new QVBoxLayout(content);
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(20);
    grid->setVerticalSpacing(12);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    grid->addWidget(headerCell(tr("Current")), 0, 1);
    grid->addWidget(headerCell(tr("New from TMDb")), 0, 2);
    for (const TmdbChange& change : changes) addRow_(grid, change);
    outer->addLayout(grid);
    outer->addStretch();

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(content);
    root->addWidget(scroll, 1);

    QStringList unchanged;
    for (const TmdbField field : tmdbUnchangedFields(changes)) unchanged << fieldName_(field);
    if (!unchanged.isEmpty()) {
        auto* label = new QLabel(tr("Unchanged or unknown to TMDb: %1")
                                     .arg(unchanged.join(QStringLiteral(", "))));
        label->setWordWrap(true);
        label->setEnabled(false);
        root->addWidget(label);
    }

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    m_apply = buttons->addButton(tr("Apply"), QDialogButtonBox::AcceptRole);
    m_apply->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
    updateApply_();
}

QList<TmdbField> TmdbPreviewDialog::selectedFields() const
{
    QList<TmdbField> out;
    for (const Row& row : m_rows)
        if (row.check->isChecked()) out << row.field;
    return out;
}

void TmdbPreviewDialog::addRow_(QGridLayout* grid, const TmdbChange& change)
{
    const int line = grid->rowCount();

    auto* check = new QCheckBox(fieldName_(change.field));
    check->setChecked(true);
    grid->addWidget(check, line, 0, Qt::AlignTop);

    QLabel* current  = nullptr;
    QLabel* proposed = nullptr;
    if (change.field == TmdbField::Poster) {
        current  = coverCell_();
        proposed = coverCell_();
        CoverViewer::attach(current, [this] { return m_currentCover; });
        CoverViewer::attach(proposed, [this] { return m_newCover; });
        showCover_(current, m_currentCover);
        loadPoster_(proposed, change.proposed);
        grid->addWidget(current, line, 1, Qt::AlignTop | Qt::AlignLeft);
        grid->addWidget(proposed, line, 2, Qt::AlignTop | Qt::AlignLeft);
    } else {
        current  = textCell_(displayText_(change.field, change.current));
        proposed = textCell_(displayText_(change.field, change.proposed));
        grid->addWidget(current, line, 1);
        grid->addWidget(proposed, line, 2);
    }

    // An unchecked row keeps the current value, so fade the new one.
    const auto fade = [](QLabel* cell) {
        auto* effect = new QGraphicsOpacityEffect(cell);
        effect->setOpacity(0.45);
        cell->setGraphicsEffect(effect);
        return effect;
    };
    auto* fadeProposed = fade(proposed);
    fadeProposed->setEnabled(false);
    connect(check, &QCheckBox::toggled, this, [this, fadeProposed](bool on) {
        fadeProposed->setEnabled(!on);
        updateApply_();
    });

    m_rows << Row{change.field, check};
}

QLabel* TmdbPreviewDialog::textCell_(const QString& text)
{
    auto* label = new QLabel(text.isEmpty() ? QStringLiteral("–") : text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    return label;
}

QLabel* TmdbPreviewDialog::coverCell_()
{
    auto* label = new QLabel;
    label->setFixedSize(kCoverSize);
    label->setAlignment(Qt::AlignCenter);
    label->setWordWrap(true);
    label->setStyleSheet(QStringLiteral("QLabel{background:%1;}")
                             .arg(Theme::current().panel2.name()));
    return label;
}

void TmdbPreviewDialog::showCover_(QLabel* cell, const QPixmap& cover)
{
    CoverViewer::setEnlargeable(cell, !cover.isNull());
    if (cover.isNull()) {
        cell->setText(tr("No cover"));
        return;
    }
    const qreal dpr = devicePixelRatioF();
    QPixmap scaled = cover.scaled(kCoverSize * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    scaled.setDevicePixelRatio(dpr);
    cell->setPixmap(scaled);
}

void TmdbPreviewDialog::loadPoster_(QLabel* cell, const QString& posterPath)
{
    if (!m_tmdb || !m_tmdb->network()) return;
    // w500 is what gets saved, so the large view shows the real thing.
    const QUrl url(m_tmdb->imageUrl(posterPath, QStringLiteral("w500")));
    cell->setText(tr("Loading…"));
    auto* reply = m_tmdb->network()->get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this, [this, reply, cell] {
        if (reply->error() != QNetworkReply::NoError
            || !m_newCover.loadFromData(reply->readAll())) {
            cell->setText(tr("Could not load the image"));
            return;
        }
        showCover_(cell, m_newCover);
    });
}

void TmdbPreviewDialog::setAllChecked_(bool checked)
{
    for (const Row& row : m_rows) row.check->setChecked(checked);
}

void TmdbPreviewDialog::updateApply_()
{
    m_apply->setEnabled(!selectedFields().isEmpty());
}

QString TmdbPreviewDialog::fieldName_(TmdbField field)
{
    switch (field) {
    case TmdbField::Title:         return tr("Title");
    case TmdbField::OriginalTitle: return tr("Original title");
    case TmdbField::SortTitle:     return tr("Sort title");
    case TmdbField::Year:          return tr("Year");
    case TmdbField::Runtime:       return tr("Runtime");
    case TmdbField::Genres:        return tr("Genres");
    case TmdbField::Studios:       return tr("Studios");
    case TmdbField::Countries:     return tr("Countries");
    case TmdbField::Overview:      return tr("Overview");
    case TmdbField::Poster:        return tr("Front cover");
    case TmdbField::Link:          return tr("TMDb link");
    }
    return {};
}

QString TmdbPreviewDialog::displayText_(TmdbField field, const QString& value)
{
    if (value.isEmpty()) return {};
    if (field == TmdbField::Runtime) return tr("%1 min").arg(value);
    if (field == TmdbField::Link)    return QStringLiteral("TMDb #%1").arg(value);
    return value;
}

} // namespace xyz

#pragma once

#include "tmdb/TmdbChanges.h"

#include <QDialog>
#include <QList>
#include <QPixmap>

class QCheckBox;
class QGridLayout;
class QLabel;
class QPushButton;

namespace xyz {

class TmdbClient;

// Shows what TMDb data would change in the edit form, current value beside new
// value, with a check box per field. It only collects the choice;
// EditMovieDialog applies it.
class TmdbPreviewDialog : public QDialog {
    Q_OBJECT

public:
    // `tmdb` loads the new poster and may be null.
    TmdbPreviewDialog(const QList<TmdbChange>& changes, const QPixmap& currentCover,
                      TmdbClient* tmdb, QWidget* parent = nullptr);

    QList<TmdbField> selectedFields() const;

private:
    struct Row {
        TmdbField  field;
        QCheckBox* check;
    };

    void addRow_(QGridLayout* grid, const TmdbChange& change);
    QLabel* textCell_(const QString& text);
    QLabel* coverCell_();
    void showCover_(QLabel* cell, const QPixmap& cover);
    void loadPoster_(QLabel* cell, const QString& posterPath);
    void setAllChecked_(bool checked);
    void updateApply_();
    static QString fieldName_(TmdbField field);
    static QString displayText_(TmdbField field, const QString& value);

    QList<Row>   m_rows;
    QPixmap      m_currentCover;
    QPixmap      m_newCover;
    TmdbClient*  m_tmdb  = nullptr;
    QPushButton* m_apply = nullptr;
};

} // namespace xyz

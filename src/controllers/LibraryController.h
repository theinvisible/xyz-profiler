#pragma once

#include "backup/LibraryBackup.h"
#include "domain/EmbeddedCover.h"
#include "domain/Movie.h"
#include "importers/ImportNote.h"
#include "models/MovieListModel.h"
#include "models/MovieSortProxyModel.h"
#include "models/MovieTableModel.h"
#include "models/MovieTreeModel.h"
#include "tmdb/TmdbTypes.h"

#include <QDate>
#include <QFuture>
#include <QFutureWatcher>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>
#include <memory>

namespace xyz {

class Database;
class LibraryRestore;
class MovieRepository;
class TmdbClient;

class LibraryController : public QObject {
    Q_OBJECT

public:
    explicit LibraryController(QObject* parent = nullptr);
    ~LibraryController() override;

    void setTmdbClient(TmdbClient* client);

    // ---- Library state ------------------------------------------------------
    QString libraryPath()   const { return m_libraryPath; }
    bool    libraryOpen()   const;
    int     movieCount()    const;
    // How many of those are on the wishlist rather than owned. Counted over
    // the loaded list, so it follows the active search like movieCount() does.
    int     wishlistCount() const;
    QString statusMessage() const { return m_statusMessage; }

    // ---- Models for views ---------------------------------------------------
    MovieListModel*      listModel()  const { return m_listModel.get(); }
    MovieTableModel*     tableModel() const { return m_tableModel.get(); }
    MovieTreeModel*      treeModel()  const { return m_treeModel.get(); }
    MovieSortProxyModel* sortProxy()  const { return m_sortProxy.get(); }

    // ---- Selection ----------------------------------------------------------
    bool    hasSelection()    const { return !m_selectedId.isEmpty(); }
    QString selectedId()      const { return m_selectedId; }
    const Movie& selectedMovie() const { return m_selected; }

    // ---- Import state -------------------------------------------------------
    bool    importInProgress() const { return m_importInProgress; }
    QString importStage()      const { return m_importStage; }
    int     importCurrent()    const { return m_importCurrent; }
    int     importTotal()      const { return m_importTotal; }

    bool        previewActive()       const { return m_previewActive; }
    int         previewMovieCount()   const { return int(m_preview.movies.size()); }
    QStringList previewSampleTitles() const;
    QString     previewSourceName()   const { return m_previewSourceName; }
    QString     previewImagesDir()    const { return m_previewImagesDir; }
    // Covers contained in the import file itself (DVD Profiler backups).
    int         previewCoverCount()   const;
    // How many of the previewed titles would replace one already in the library.
    int         previewExistingCount() const;
    const QList<ImportNote>& previewNotes() const { return m_preview.notes; }

    // ---- Backup state -------------------------------------------------------
    enum class BackupTask { None, Create, Check, Restore };
    BackupTask backupTask()     const { return m_backupTask; }
    QString    backupStage()    const { return m_backupStage; }
    int        backupProgress() const { return m_backupProgress; }   // 0 to 1000
    // The checked backup, between restoreReady() and commitRestore()/cancelRestore().
    const BackupManifest& restoreManifest() const;
    // Titles in the library itself, whatever a search currently shows.
    int        libraryTitleCount() const;

    // ---- TMDb state ---------------------------------------------------------
    bool    tmdbAvailable()   const { return m_tmdb != nullptr; }
    bool    tmdbSearching()   const { return m_tmdbSearching; }
    QString tmdbSearchError() const { return m_tmdbSearchError; }
    const QList<TmdbCandidate>& tmdbCandidates() const { return m_tmdbCandidates; }

    // ---- Actions ------------------------------------------------------------
    bool openLibrary(const QString& path);

    // Reads a DVD Profiler export or backup (told apart by content) on a worker
    // thread, then waits for commitImport() / cancelImport().
    bool beginImport(const QString& path, const QString& imagesDir = {});
    bool commitImport();
    void cancelImport();
    bool importDvdProfilerXml(const QString& xmlPath, const QString& imagesDir = {});

    // Writes the whole library with its covers into one file, on a worker
    // thread. Ends with backupFinished().
    void beginBackup(const QString& path);
    // Unpacks and checks a backup without changing anything; ends with
    // restoreReady() or restoreFailed(). commitRestore() then replaces the
    // library, after saving the current one to <library>/backups/.
    void beginRestore(const QString& path);
    void commitRestore();
    void cancelRestore();
    // Stops beginBackup() or beginRestore(). commitRestore() cannot be stopped.
    void cancelBackupTask();

    void refresh();
    void search(const QString& query);
    void selectMovie(const QString& id);
    void clearSelection();

    void searchSelectedOnTmdb();
    void pickTmdbMatch(int tmdbId);
    void clearTmdbCandidates();

    // Persist user edits to an existing entry (the edit dialog mutates a copy of
    // the full Movie, so unedited fields — box set, tmdbId, cast — are kept).
    void updateMovie(const Movie& edited);
    // Delete an entry by id (after the UI has confirmed). Refreshes the views.
    void deleteMovie(const QString& id);

    // Lending. Both apply the pure mutations from domain/LoanOps.h to a copy
    // of the movie and go out through updateMovie(), so the loan flags and the
    // appended history entry are persisted in one upsert.
    void lendMovie(const QString& id, const QString& firstName,
                   const QString& lastName, const QDate& due);
    void returnMovie(const QString& id);
    // Create a brand-new collection entry from a TMDb movie (the "add title"
    // flow): fetches full details, inserts, selects it, and downloads the poster.
    // `format` is the disc format the user chose ("DVD" / "BluRay" / "UHD").
    void addMovieFromTmdb(int tmdbId, const QString& format,
                          const QString& posterPath = {});
    void downloadTmdbPosterForMovie(const QString& movieId, const QString& posterPath);
    void importCoverImagesForMovie(const QString& movieId,
                                   const QString& frontSourcePath,
                                   const QString& backSourcePath);

    // Bulk-link many movies to TMDb at once. Writes only the tmdbId of each
    // match on a worker thread (one transaction), then — if downloadPosters —
    // fetches their posters through a throttled queue. Imported metadata is
    // left untouched. See TmdbBulkMatch.
    void applyTmdbMatches(const QList<TmdbBulkMatch>& matches, bool downloadPosters);

    // Bulk-match progress (for a QProgressDialog), valid while
    // bulkMatchInProgress() is true.
    bool    bulkMatchInProgress() const { return m_bulkInProgress; }
    QString bulkMatchStage()      const { return m_bulkStage; }
    int     bulkMatchCurrent()    const { return m_bulkCurrent; }
    int     bulkMatchTotal()      const { return m_bulkTotal; }

signals:
    void libraryChanged();
    void moviesChanged();
    void statusMessageChanged();
    void selectionChanged();
    void importStateChanged();
    void importFinished(int imported, const QString& errorString);
    void tmdbStateChanged();
    void tmdbMatchPicked(const QString& movieId, int tmdbId);
    // Bulk-match lifecycle: state changes drive the progress dialog; finished
    // reports how many links were written.
    void bulkMatchStateChanged();
    void bulkMatchFinished(int matched, const QString& errorString);
    void backupStateChanged();
    // Not emitted if the user cancelled.
    void backupFinished(const LibraryBackup::Result& result);
    void restoreReady();
    void restoreFailed(const QString& errorString);
    // Emitted before the models are reloaded. `writtenCovers` are files whose
    // path may have been cached with other content, or as missing.
    void libraryAboutToReload(const QStringList& writtenCovers);
    void restoreFinished(int titles, const QString& safetyBackupPath);
    // A cover file on disk was replaced in place (same path, new bytes). The UI
    // uses this to invalidate its path-keyed pixmap caches before repainting.
    void coverUpdated(const QString& path);

private:
    void setStatus_(const QString& message);

    struct ParseOutcome {
        QList<Movie>                  movies;
        QHash<QString, EmbeddedCover> covers;
        QList<ImportNote>             notes;
        QString                       errorString;
    };
    struct ImportOutcome {
        int         imported = 0;
        QStringList replacedCovers;
        QString     errorString;
    };
    void onImportProgressChanged_(int current);
    void onImportRangeChanged_(int min, int max);
    void onImportFinished_();
    void setImportStage_(const QString& stage);
    void onParseFinished_();
    void runWriter_(QList<Movie> movies, QHash<QString, EmbeddedCover> covers);
    void downloadTmdbPoster_(const QString& movieId, const QString& posterPath,
                             const std::function<void()>& onDone = {});
    void setMoviesOnBothModels_(QList<Movie> movies);
    static QList<Movie> groupByBoxSet_(QList<Movie> movies);

    // Why a backup or restore cannot start now; empty if it can.
    QString backupBlocker_() const;
    // Runs `work` on a worker thread and `done` back on this one.
    void runBackupTask_(BackupTask task, std::function<void(const BackupProgress&)> work,
                        std::function<void()> done);
    void endBackupTask_();

    void onBulkWriteFinished_();
    void pumpPosterQueue_();   // start downloads up to the in-flight cap

    std::unique_ptr<Database>            m_db;
    std::unique_ptr<MovieRepository>     m_repo;
    std::unique_ptr<MovieListModel>      m_listModel;
    std::unique_ptr<MovieTableModel>     m_tableModel;
    std::unique_ptr<MovieTreeModel>      m_treeModel;
    std::unique_ptr<MovieSortProxyModel> m_sortProxy;

    QString m_libraryPath;
    QString m_libraryRoot;
    QString m_statusMessage;

    Movie   m_selected;
    QString m_selectedId;

    bool                            m_importInProgress = false;
    QString                         m_importStage;
    int                             m_importCurrent = 0;
    int                             m_importTotal   = 0;
    QFutureWatcher<ImportOutcome>   m_importWatcher;
    QFutureWatcher<ParseOutcome>    m_parseWatcher;

    bool                            m_previewActive = false;
    ParseOutcome                    m_preview;
    QString                         m_previewSourceName;
    QString                         m_previewImagesDir;

    TmdbClient*                     m_tmdb = nullptr;
    bool                            m_tmdbSearching = false;
    QString                         m_tmdbSearchError;
    QString                         m_tmdbSearchingForId;
    QList<TmdbCandidate>            m_tmdbCandidates;

    // "Add title" flow: set while a getMovie() fetch for a new entry is in
    // flight, so the shared movieFinished handler knows to create a Movie.
    int                             m_addingTmdbId = 0;
    QString                         m_addingPosterPath;
    QString                         m_addingFormat;

    // Bulk TMDb match: worker-thread DB write + throttled poster downloads.
    bool                            m_bulkInProgress = false;
    QString                         m_bulkStage;
    int                             m_bulkCurrent = 0;
    int                             m_bulkTotal   = 0;
    QFutureWatcher<ImportOutcome>   m_bulkWriteWatcher;   // reuses ImportOutcome
    QList<TmdbBulkMatch>            m_posterQueue;        // pending poster fetches
    int                             m_postersInFlight = 0;

    // Every poster download, queued or not. A reply that belongs to a library
    // which was replaced meanwhile is dropped, see m_libraryGeneration.
    int                             m_activeDownloads = 0;
    int                             m_libraryGeneration = 0;

    BackupTask                         m_backupTask = BackupTask::None;
    QString                            m_backupStage;
    int                                m_backupProgress = 0;
    std::shared_ptr<std::atomic<bool>> m_backupCancel;
    std::function<void()>              m_backupDone;
    QFutureWatcher<void>               m_backupWatcher;
    std::shared_ptr<LibraryRestore>    m_restore;
};

} // namespace xyz

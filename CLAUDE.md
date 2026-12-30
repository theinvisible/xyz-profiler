# XYZ-Profiler

A Qt6/C++ desktop application for managing a personal DVD/Blu-ray/UHD
collection. Built as a replacement for the discontinued **DVD Profiler 4**,
with one-way migration from its `Collection.xml` export or a `.dpb` backup.

Primary target: **Windows** (where Profiler 4 ran). Linux is a co-equal
target — Qt6 makes that essentially free as long as we stay platform-neutral.

## Stack

- **Qt 6.5+**, C++20, CMake (≥ 3.21)
- **UI: Qt Widgets** (Fusion style with dark/light/system QPalette +
  stylesheet). Migrated from QML — Widgets are a better fit for this
  data-heavy desktop app (QTableView, QHeaderView, QSplitter all built-in).
- **Persistence:** SQLite via `Qt6::Sql`, FTS5 for full-text search.
- **XML import:** `QXmlStreamReader` (streaming, scales to large collections).
- **Online metadata:** TMDb via `QNetworkAccessManager` (replaces the dead
  Invelos API). No SDK — raw REST + `QJsonDocument` is enough.

## Project layout

```
xyz-profiler/
├── CMakeLists.txt              Top-level: Qt setup, subdirs, ctest
├── src/
│   ├── CMakeLists.txt
│   ├── main.cpp                Dual-mode: GUI (QApplication + MainWindow)
│   │                           or CLI (positional Collection.xml arg)
│   ├── domain/                Header-only data model (xyz_domain INTERFACE lib)
│   │   ├── Person.h           name + middle + birthYear + role + voice/puppeteer/...
│   │   ├── AudioTrack.h       content / format / channels
│   │   ├── Disc.h             side-A/B description, ID, label, dual-layered, location
│   │   ├── CustomField.h      Name / value pair
│   │   ├── MonetaryAmount.h   value + denomination triple (used by Purchase + SRP)
│   │   ├── PurchaseInfo.h     date / place / gift / MonetaryAmount price
│   │   ├── BoxSet.h           parentId + childIds + isParent
│   │   ├── IdMetadata.h       parsed UPC: base / variant / locality / type
│   │   ├── CollectionMembership.h  Owned/Wishlist + CollectionStatus filter enum
│   │   ├── RatingInfo.h       system / value / age / variant / details (FSK, MPAA)
│   │   ├── VideoFormat.h      aspect / standard / color / dimensions / letterbox …
│   │   ├── LoanInfo.h         loaned / due / user
│   │   ├── Event.h            type / timestamp / note / user (loan history)
│   │   ├── Review.h           own star ratings (film/video/audio/extras)
│   │   ├── LoanOps.h          Pure lendItem()/returnItem() — LoanInfo + Event append
│   │   ├── EmbeddedCover.h    front/back image bytes that came inside an import file
│   │   ├── ListText.h         comma-separated list <-> QStringList, as in the edit form
│   │   ├── MediaFormat.h      canonicalMediaFormat() — DVD/BluRay/UHD/HDDVD vocabulary
│   │   ├── MediaItem.h        Media-neutral base — everything reusable for games
│   │   └── Movie.h            Movie : MediaItem (+ runtime, format, audio, video, …)
│   ├── importers/             Source-format importers (xyz_importers lib)
│   │   ├── Importer.h         Abstract base — id, displayName, importFile
│   │   ├── ImportNote.h       What an importer could not carry over (shown in the preview)
│   │   ├── ImporterFactory.h/.cpp  createImporterFor() — picks by file content
│   │   └── dvdprofiler/       DP4 implementations
│   │       ├── DvdProfilerXmlImporter.h/.cpp     Collection.xml
│   │       ├── DvdProfilerBackupImporter.h/.cpp  *.dpb backup, incl. covers
│   │       └── DvdProfilerBackupTables.h/.cpp    numeric codes → XML spelling
│   ├── db/                    SQLite persistence (xyz_db lib)
│   │   ├── Database.h/.cpp    Connection wrapper, WAL + FK pragmas
│   │   ├── Migrations.h/.cpp  schema_version + idempotent runner
│   │   ├── ImportWriter.h/.cpp  import transaction; keeps TMDb links + own covers
│   │   ├── CoverFile.h        covers/<id>f|b.<ext> naming
│   │   └── MovieRepository.h/.cpp  insert/remove/bulk/getById/getAll/search (FTS5) + setCoverFront/Back
│   ├── backup/                *.xyzbak files (xyz_backup lib, no UI)
│   │   ├── BackupFormat.h     File layout, format version, manifest, progress callback
│   │   ├── ZstdStream.h/.cpp  Compress / unpack block by block, with checksum
│   │   ├── TarArchive.h/.cpp  Minimal ustar writer and reader
│   │   ├── LibraryBackup.h/.cpp   create(): snapshot + covers → one file, read back afterwards
│   │   └── LibraryRestore.h/.cpp  prepare() checks, apply() replaces the library
│   ├── tmdb/                  TMDb v3 read API client (xyz_tmdb lib)
│   │   ├── TmdbChanges.h/.cpp What a TMDb hit would change in a title (pure, unit-tested)
│   │   ├── TmdbTypes.h        Candidate / Genre / BulkMatch / DiscoverQuery / MovieDetails / ImageConfig
│   │   └── TmdbClient.h/.cpp  Async search/searchFor/movie/configuration/discover; language = app locale
│   ├── models/                Data models for views
│   │   ├── CollectionFilterProxyModel.h/.cpp  Owned/Wishlist/All + hide box-set parents
│   │   ├── MovieListModel.h/.cpp       QAbstractListModel (roles for cover grid)
│   │   ├── MovieTreeModel.h/.cpp       QAbstractItemModel (list view: box-set tree)
│   │   ├── MovieTableModel.h/.cpp      QAbstractTableModel (flat columns; legacy)
│   │   └── MovieSortProxyModel.h/.cpp  QSortFilterProxyModel for icon-view sorting
│   ├── controllers/           Business logic, signals → UI
│   │   ├── LibraryController.h/.cpp    Library open/import/search/select; movie add/edit/delete; TMDb match + bulk-match
│   │   └── SettingsController.h/.cpp   QSettings-backed prefs (INI file)
│   └── ui/                    Qt Widgets UI layer (see "Subsystem notes")
│       ├── DarkFusionStyle.h/.cpp      Fusion dark/light/system QPalette setup
│       ├── Theme.h/.cpp                Palette + format/age colours, star/loan accents
│       ├── IconFactory.h/.cpp          SVG → tinted QPixmap/QIcon (QPixmapCache'd)
│       ├── CoverArt.h/.cpp             Generated gradient placeholder posters
│       ├── CoverCache.h                Generation-keyed cover QPixmapCache coherency
│       ├── CoverLoader.h/.cpp          Async cover decode pool (grid + list rows)
│       ├── FlowLayout.h/.cpp           Wrapping layout (genre chips)
│       ├── MainWindow.h/.cpp           QMainWindow: toolbar, splitter, QStackedWidget
│       ├── CoverGridWidget.h/.cpp      QListView IconMode + CoverDelegate (cover tiles)
│       ├── MovieRowDelegate.h/.cpp     QTreeView row painter (cover swatch, badges, stars)
│       ├── MovieDetailWidget.h/.cpp    QScrollArea detail pane (462px, tabbed sections)
│       ├── TmdbMatchDialog.h/.cpp      TMDb candidate picker with poster thumbnails
│       ├── TmdbPreviewDialog.h/.cpp    Current vs. TMDb value per field, with check boxes (edit dialog)
│       ├── BulkTmdbMatchDialog.h/.cpp  Batch TMDb match: one row per movie, live search, poster preview
│       ├── AddTitleDialog.h/.cpp       "Add a title" — rich TMDb search/discover lookup + filters
│       ├── CoverViewer.h/.cpp          Large cover on click; a Qt::Popup so it also works in MoviePopover
│       ├── FormCard.h/.cpp             Titled panel with a six-column field grid (edit dialog)
│       ├── StarRating.h/.cpp           Clickable 0–10 rating as five stars with halves
│       ├── DiscsEditor.h/.cpp          Disc list + form (Discs tab of the edit dialog)
│       ├── EditMovieDialog.h/.cpp      Add/edit a movie: tabbed form, TMDb prefill, cover image editing
│       ├── ImportPreviewDialog.h/.cpp  Two-phase import confirmation
│       ├── RestoreDialog.h/.cpp        Confirmation before a backup replaces the library
│       ├── LendDialog.h/.cpp           Lend out: borrower name + optional due date
│       ├── SettingsDialog.h/.cpp       TMDb key, images dir, theme editor
│       ├── CalendarBuckets.h/.cpp      Pure (testable) date bucketing — day/month/year, release|purchase
│       ├── CalendarPaint.h/.cpp        Shared hybrid-cell painter + mini-cover cache (both calendar views)
│       ├── CalendarMonthView.h/.cpp    Custom-painted Monday-start month grid (hybrid day cells)
│       ├── CalendarYearView.h/.cpp     Custom-painted 4×3 month grid (drills into month view)
│       ├── CalendarTimeline.h/.cpp     Year histogram; click a bar to jump the calendar
│       ├── MoviePopover.h/.cpp         Qt::Popup hosting a reused MovieDetailWidget (film click)
│       ├── DayPopover.h/.cpp           Qt::Popup list of a day's films (overflow)
│       └── CalendarWindow.h/.cpp       Non-modal stats window: views + timeline + popovers
├── third_party/zstd/           Zstandard as one C file, unmodified (origin in its README)
├── packaging/
│   ├── windows/installer.iss   Inno Setup script
│   ├── linux/                  .desktop, AppStream metainfo, 256 px icon (app id
│   │                           io.github.theinvisible.XyzProfiler)
│   ├── flatpak/                Flatpak manifest (org.kde.Platform)
│   ├── build-deb.sh            .deb builder — the one path for CI and local
│   ├── build-depends.txt       apt build deps (deb job + ci.yml install exactly these)
│   └── changelog-section.sh    prints a version's CHANGELOG.md section
├── debian/control              .deb control template (@VERSION@ / @DEPENDS@)
├── CHANGELOG.md                user-facing notes; a version's section = its release text
├── RELEASE.md                  release process, dry run, troubleshooting
└── tests/
    ├── CMakeLists.txt
    ├── test_dvdprofiler_xml_importer.cpp   QtTest, registered with ctest
    ├── test_dvdprofiler_backup_importer.cpp  synthetic .dpb files, no real data
    ├── test_import_writer.cpp              re-import keeps TMDb links / covers
    ├── test_zstd_tar.cpp                   every truncation / changed byte is noticed
    ├── test_library_backup.cpp             backup → restore, bad files, failures midway
    ├── test_movie_repository.cpp
    ├── test_calendar_buckets.cpp
    ├── test_cover_viewer.cpp              widget test (offscreen on Linux)
    ├── test_tmdb_changes.cpp
    ├── test_tmdb_preview_dialog.cpp      widget test (offscreen on Linux)
    ├── test_star_rating.cpp              widget test (offscreen on Linux)
    ├── test_discs_editor.cpp              widget test (offscreen on Linux)
    ├── test_domain_ops.cpp                 matchesStatus / displayAmount / LoanOps
    ├── test_collection_filter.cpp          CollectionFilterProxyModel over the list model
    └── data/
        └── sample_collection.xml
```

The split is intentional: `src/domain/` carries only data structs and depends
on `Qt6::Core` plus nothing else. Importers, persistence, and UI all consume
it. This keeps the door open for managing **video games** in the same app
later — `MediaItem` already covers what films and games share (title, year,
genres, credits/developers, tags, purchase info, covers, custom fields), and
a future `Game : MediaItem` would slot in beside `Movie` without disturbing
the importer or repository contracts.

## Build & test

```powershell
# Configure (CLion does this automatically when opening the folder)
cmake -S . -B build
cmake --build build

# Run tests
ctest --test-dir build --output-on-failure

# Run the smoke-test CLI against a real export
.\build\xyz-profiler.exe path\to\Collection.xml --images path\to\Images
```

The top-level `CMakeLists.txt` auto-detects common Qt install locations
(currently `H:/Qt/6.12.0/msvc2022_64`, plus `C:/Qt/...` fallbacks) and picks
the highest installed 6.x version (natural sort). Override
with `-DCMAKE_PREFIX_PATH=...` or the matching environment variable for a
different Qt install. Required modules: Core / Concurrent / Gui / Network /
Widgets / Sql / Svg / Test / LinguistTools.

## Status

**Done**

- CMake skeleton (Win + Linux), C++20, AUTOMOC
- Modular domain layer in `src/domain/` (header-only `xyz_domain` INTERFACE
  lib) — `MediaItem` base + `Movie` specialisation
- `DvdProfilerXmlImporter` — parses real-world DP4 Collection.xml exports
  with full field coverage (audio, discs, box sets, ratings, loans, purchase,
  features, video format, etc.). Binary `QIODevice` open honours the
  `windows-1252` encoding declaration.
- Modular `Importer` base class — additional source formats slot in as
  siblings under `src/importers/`
- SQLite persistence (`xyz_db` lib): WAL mode, foreign keys, versioned
  migrations (v1: full schema + FTS5, v2: tmdb_id, v3: canonical disc-format
  vocabulary — UltraHD→UHD, v4: media types / HDR / dividers, v5: best
  format of a combo pack), `MovieRepository`
  with CRUD (insert / `remove`) + bulk + FTS5 search (bm25 ranking), plus
  cheap single-column cover updates (`setCoverFront` / `setCoverBack`) that
  skip the full upsert + child re-insert
- **Qt Widgets UI** (Fusion dark theme):
  - `MainWindow` — `QMainWindow` with toolbar (Add Title, Edit, Delete,
    Match-on-TMDb, search field, view toggle, theme, settings; Import lives
    in the File menu), `QSplitter` (views + detail), `QStatusBar` (movie
    count + selection). Edit/Delete/Match enable per selection; right-click
    a row or tile for an edit / delete / match context menu
  - `CoverGridWidget` — `QListView` in IconMode with `CoverDelegate`
    painting 168×300 cover tiles (cover image via `QPixmapCache`,
    LOANED dot / SET badge, two-line title + year·genre footer)
  - List view: `QTreeView` over `MovieTreeModel` + a sort proxy, with
    `MovieRowDelegate` painting the title/format/rating columns (cover
    swatch, loan dot, format badge, star rating). Box-set parents are
    expandable rows with their children nested beneath; right-click the
    header for column visibility
  - `MovieDetailWidget` — `QScrollArea` (462px): fixed header (cover,
    title, meta, genre chips, rating, TMDb button) + tabbed sections
    (Overview / Cast & Crew / Tech / Discs / Notes). Cover + icons cached via
    `QPixmapCache`
  - View toggle: Grid View ↔ List View via `QStackedWidget`
  - `Theme` / `DarkFusionStyle` — Fusion + QPalette for Dark/Light/System,
    plus `Theme` palette helpers consumed by the custom painters
- **Dual-mode entry point**: GUI by default, CLI with positional XML arg
- **TMDb integration** (`xyz_tmdb` lib):
  - `TmdbClient` — async v3 read API (search, movie, configuration).
    `search`/`getMovie` send `language=` derived from the app locale
    (`QLocale`), so results match the UI language — not hard-coded en-US
  - `QNetworkDiskCache` for poster thumbnails (the `language` query param
    is part of the URL, so switching locale re-fetches cleanly)
  - `TmdbMatchDialog` with poster thumbnails + TMDb attribution
  - Poster download after match (w500, saved to `covers/<id>f.jpg`).
    Re-matching overwrites that file in place → see cover-cache note
  - Schema migration v2 adds `tmdb_id`
  - `AddTitleDialog` — "add a title" online lookup: routes to `/search/movie`
    when a title is typed, else `/discover/movie` with server-side filters
    (year range, genres, person, min rating, original language, origin
    country, runtime range, sort). Creates a new entry via
    `LibraryController::addMovieFromTmdb`
  - `BulkTmdbMatchDialog` + `LibraryController::applyTmdbMatches` — batch-link
    many movies at once: bounded-concurrent live search, one row per movie
    with a preselected best guess (override / skip per row), worker-thread
    write of just the `tmdb_id`s in one transaction, then an optional
    throttled poster-download queue. Imported metadata is left untouched
- **Movie CRUD UI**: `EditMovieDialog` — a tabbed add/edit form wired through
  `LibraryController::updateMovie` / `addMovieFromTmdb` / `deleteMovie`.
  Editing mutates a full `Movie` *copy*, so unedited fields (cast, discs,
  box-set membership, `tmdbId`) survive a save. Optional in-dialog TMDb
  search prefills the form without committing anything until Save.
- **Custom cover images**: pick / preview / clear front & back covers in the
  edit dialog → `LibraryController::importCoverImagesForMovie` copies them to
  `covers/<id>f.<ext>` / `covers/<id>b.<ext>` and emits `coverUpdated`
- **Calendar window** (`CalendarWindow`, non-modal — opened from a toolbar
  button): plots the collection over time by **release** or **purchase** date.
  Month/year views with prev/next/Today nav, a year-histogram **timeline**
  (click a bar to jump), and custom-painted "hybrid" cells (count tint + mini
  covers + overflow badge). Clicking a film opens its `MovieDetailWidget` in an
  anchored `MoviePopover`. Bucketing (`CalendarBuckets`) is pure + unit-tested;
  basis/view persist via `SettingsController`
- **Collection status** (owned / wishlist): a toolbar filter backed by
  `CollectionFilterProxyModel` on *both* views, defaulting to Owned and
  persisted; a status combo in `EditMovieDialog`; the status bar splits the
  headline count into owned vs. wishlist. DP4 keeps wishlist entries in the
  same collection file, so without this they sat among the owned discs.
  `domain/CollectionMembership.h` owns the `CollectionStatus` enum and the
  `matchesStatus()` predicate (pure + unit-tested)
- **Loan tracking**: lend / take back from the detail pane
  (`LendDialog` → `LibraryController::lendMovie` / `returnMovie`), with the
  imported DP4 `Event` list shown as a History section. The mutations live in
  `domain/LoanOps.h` as pure functions taking the timestamp as a parameter,
  so they are testable without a GUI or a database
- **The rest of the imported-but-unreachable DP4 fields**: all four review
  axes (film / video / audio / extras, incl. three optional list columns),
  custom fields (shown *and* editable via a name/value table), purchase
  price + SRP, collection number, "counts as", wish priority, my links, and
  the back cover in the detail header (link below the cover; a click on the
  cover itself opens the large view)
- **User settings** (`SettingsController` + INI): TMDb key, images dir,
  theme, view mode, table columns, sort state, calendar basis + view,
  collection status filter
- **Two-phase import wizard**: file pick → background parse → preview
  dialog → progress bar → done
- **Box-set grouping**: parents expandable in the list (tree) view with
  children nested beneath, SET badge in the cover grid
- **Backup / restore**: one `.xyzbak` file with the library and all covers
- **Internationalisation**: English + German via `qt_add_translations`
- **Packaging & releases**: a `vX.Y.Z` tag runs `.github/workflows/release.yml`
  → Windows setup EXE + portable ZIP (Inno Setup), `.deb` for Ubuntu 26.04
  (`packaging/build-deb.sh` in an `ubuntu:26.04` container) and a Flatpak
  bundle (KDE runtime), published as one GitHub release whose text is the
  version's `CHANGELOG.md` section. Process in `RELEASE.md`. CI only:
  `build-windows.yml` (MSVC) and `ci.yml` (Linux, `ubuntu:26.04`)

**Validated against** the user's real 369-entry DP4 export. Unit tests across
fourteen binaries (both importers, import writer, repository, archive streams,
library backup, calendar buckets, domain ops, collection filter, disc editor, cover viewer, star
rating, TMDb changes and preview).

## Roadmap

See **`PLAN.md`** in the repository root for the full backlog, written from
the perspective of a migrating DP4 user and grouped into: data that is
imported but not surfaced (block A — done), capabilities DP4 had that we
lack (block B), and where a modern replacement can go further (block C).

Next up per that document: an advanced search / filter builder (the largest
remaining gap against DP4), data export, and a statistics view.

## Conventions

### Widgets-first

The UI uses **Qt Widgets** exclusively. Reasons:

- `QTableView` / `QHeaderView` / `QSortFilterProxyModel` provide sorting,
  column visibility, and column reordering with zero custom code
- `QStyledItemDelegate::paint()` is fast — no binding engine overhead
- `QSplitter`, `QStackedWidget`, `QProgressDialog` just work
- Fusion + QPalette gives clean dark/light theming via `DarkFusionStyle`

**Concretely:**

- `main()` uses `QApplication` + `MainWindow`
- Business logic lives in controllers (`QObject` subclasses). The UI
  connects to signals and calls public methods — no `Q_PROPERTY` fan-out,
  no `Q_INVOKABLE` annotations needed.
- Models, all backed by the same `QList<Movie>`: `MovieListModel`
  (role-based, cover grid `QListView`) and `MovieTreeModel` (the
  list/tree view with box-set hierarchy); `MovieTableModel` /
  `MovieSortProxyModel` are retained for sorting. Custom painting lives
  in `CoverDelegate` (grid) and `MovieRowDelegate` (tree rows).
- Controllers expose `const Movie&` directly — no QVariantMap conversion.
- Dialogs are `QDialog` subclasses shown via `exec()`.

### Code

- C++20, no exceptions in the hot path (Qt convention). Errors flow back
  as `Result`-style structs or via signals.
- `QStringLiteral` / `u"…"` for string literals; avoid implicit `QString`
  construction from `const char*`.
- Headers under `src/<module>/`, include as `"module/Header.h"` from the
  module's public `target_include_directories`.
- One class per file; filename matches class name.

### Tests

- QtTest, one test binary per module under `tests/`.
- Each binary registered with ctest via `add_test`.
- Use `QTEST_GUILESS_MAIN` for non-UI tests.
- Test data files live under `tests/data/`, path injected via
  `TEST_DATA_DIR` compile definition.

### Commits / branches

- Conventional Commits (`feat:`, `fix:`, `refactor:`, `test:`, `docs:`).
- Feature branches: `feat/<short-slug>`; PR squash-merges into `main`.
- Every PR must keep ctest green on Windows + Linux.

## Subsystem notes (non-obvious behaviour)

Things that cost time to rediscover. When you touch one of these, start here.

### Cover images & QPixmapCache coherency

- Cover files live at `<library>/covers/<id>f.jpg` (TMDb posters) or in the
  DP4 images dir (imported scans). The path is stored in
  `Movie::coverFrontPath`. User-supplied covers picked in `EditMovieDialog`
  are copied to `covers/<id>f.<ext>` / `covers/<id>b.<ext>` (extension kept
  from the source file) and recorded in `coverFrontPath` / `coverBackPath`.
- Three places paint covers and cache the scaled pixmap: `CoverDelegate::paint`
  (`CoverGridWidget`), `MovieRowDelegate::rowCover`, and
  `MovieDetailWidget::populateHeader_`. The two *delegates* never decode in
  `paint()`: they call `CoverLoader::pixmap()`, which returns only what is
  already in `QPixmapCache` and decodes misses asynchronously on a small
  worker pool (`ui/CoverLoader.h/.cpp` — `QImageReader::setScaledSize` for
  near-target JPEG decode, center-crop, corner radius baked in so no clip
  path per tile, LIFO queue, failed paths remembered per generation). Views
  repaint on `coverReady`. A synchronous decode in a delegate paint path is
  a regression — that was the scroll stutter with hundreds of movies. Only
  the detail pane (one image per selection) still loads synchronously.
- **Gotcha:** re-matching on TMDb overwrites `covers/<id>f.jpg` *in place*, so
  the path never changes. A cache keyed on the path alone keeps serving the old
  artwork (this is why a re-match left the previous, English cover on screen).
  Fixed via `ui/CoverCache.h`: a per-path *generation* counter folded into the
  cache key. `LibraryController::downloadTmdbPoster_` — and
  `importCoverImagesForMovie`, for user-picked covers — emit
  `coverUpdated(path)`; `MainWindow` calls `CoverCache::bump(path)` and repaints
  the views + detail pane. **Always build cover-cache keys via
  `CoverCache::key(path, variant)`** — never raw path strings — and `bump()` on
  any in-place file change.
- Deliberately **no `stat()` per paint** (mtime-in-key was the alternative): the
  cover dir may sit on a network drive, and a filesystem hit per tile per repaint
  would stutter the perf-tuned grid scrolling. The generation map is an in-memory
  hash probe, GUI-thread only (no locking).

### List-view columns are index-persisted — append only

- `SettingsController::visibleTableColumns` stores the visible set as raw
  `MovieTreeModel::Column` **indices** (`"0;3;9;5;6"`), and `tableSortRole`
  stores the sort column the same way. Inserting a new column anywhere but
  immediately before `ColumnCount` silently reshuffles every existing user's
  saved layout and sort. The enum carries a comment saying so — keep it.
- A new column needs four places in agreement: the `Column` enum,
  `MovieTreeModel::columnData` (both the `Qt::DisplayRole` and the
  `Qt::UserRole` sort-key branch), `headerData`, and
  `MainWindow::gridRoleForColumn` — the last one maps the column onto the
  cover grid's role *name* so both views sort identically.

### Header resize modes are O(rows) per resize

- `QHeaderView::ResizeToContents` re-queries the delegate's `sizeHint()` for
  every row of the model on each geometry change. On the 369-title
  collection that measured ~1 ms per resize step in a release build and
  ~14 ms in a debug build, for a single column — enough to make dragging the
  window edge visibly choppy. The Year column used to be `ResizeToContents`;
  it is `Interactive` with a fixed width now. Don't reintroduce it for
  columns whose width is predictable.
- Related, and worth knowing before optimising anything in the UI: a **debug
  build links Qt's debug DLLs and the debug CRT**, which makes the whole
  paint stack 8–13× slower than release (grid repaint 2.5 ms → 22 ms, theme
  switch 70 ms → 850 ms). Always confirm which CMake profile a performance
  complaint came from before touching code.

### Settings writes are synchronous disk I/O

- Every `SettingsController` setter goes through `write_()`, which calls
  `QSettings::sync()` — a synchronous INI rewrite (temp file + flush +
  rename) on the GUI thread. That's fine for one-shot actions (theme toggle,
  sort change) but must never sit on a per-mouse-event path: the splitter
  state used to be saved on every `splitterMoved` pixel, which made dragging
  the handle visibly sluggish. `MainWindow::buildCentralWidget_` now debounces
  it (300 ms single-shot QTimer, flushed on `aboutToQuit`). Apply the same
  debounce to any future high-frequency persistence (window geometry, column
  widths, …).

### Disc-format vocabulary

- `Movie::format` is a free-form string with two producers that were historically
  out of sync: the DP4 importer stored the `<MediaTypes>` element name verbatim
  (`DVD` / `BluRay` / `HDDVD` / `UltraHD`), while the add/edit dialogs store the
  canonical codes (`DVD` / `BluRay` / `UHD`). The mismatch surfaced as old
  entries reading "UltraHD" and new ones "Ultra HD".
- `domain/MediaFormat.h`'s `canonicalMediaFormat()` is the single normaliser
  (e.g. `UltraHD`→`UHD`). The importer runs it on read; migration **v3** rewrote
  the legacy rows in place; `Theme::formatBadge` maps any survivor to a display
  label (`4K UHD` / `Blu-ray` / `DVD`) and is tolerant of either spelling.
- When adding a format, keep four places in agreement: the combos in
  `EditMovieDialog` / `AddTitleDialog`, `canonicalMediaFormat()`, the v3 SQL in
  `Migrations.cpp`, and `Theme::formatBadge`.

### TMDb language

- `TmdbClient` holds `m_language`, defaulted in the ctor from
  `defaultTmdbLanguage()` = `QLocale().name()` with `_`→`-` (e.g. `de_AT` →
  `de-AT`). `search()` and `getMovie()` pass it as `language=`. TMDb falls back
  to the base language when a region variant is missing, so `de-AT` still yields
  German text.
- Mirrors how `main.cpp` picks the UI translation from `QLocale()`. There is no
  separate language *setting* yet; if one is added to `SettingsController`, push
  it via `TmdbClient::setLanguage()` (same pattern as the `setApiKey` wiring in
  `main.cpp`).

### TMDb add-title & bulk match

- `TmdbClient::discover()` is dual-routed (see `TmdbDiscoverQuery`): a non-empty
  `title` uses `/search/movie` (free-text) with the remaining filters applied
  **client-side**; an empty title uses `/discover/movie` with every filter
  applied **server-side**. `person` is first resolved to an id via
  `/search/person`. `movieGenres()` returns the stable genre id/name list so the
  filter UI needs no extra round-trip.
- Bulk match (`BulkTmdbMatchDialog` → `applyTmdbMatches`) uses
  `searchFor(requestId, …)` so each reply correlates back to a specific movie —
  plain `search()`'s title/year are ambiguous across a large collection. Two
  throttles, both GUI-thread: the dialog caps concurrent searches; the
  controller caps concurrent poster downloads via a `m_posterQueue` pump. The
  `tmdb_id` writes happen first on a worker thread (one transaction); posters
  download afterwards only if the user ticked the box.
- Box-set parents: `MainWindow::bulkMatchTargetIds_` expands a selected parent
  to include its child titles, so matching a set matches its discs too.

### Look of the edit dialog

- Styled in `DarkFusionStyle` under `QDialog#editDialog`, `QFrame#card`,
  `QLabel#fieldLabel`. Once a style sheet touches `QAbstractSpinBox` or
  `QComboBox::drop-down`, Qt no longer draws the arrows itself; they come from
  `resources/chevron-*.png` (PNG, so no SVG image plugin is needed).
- New spin boxes and combo boxes get the wheel guard in `buildUi_()` by
  themselves, as it collects them with `findChildren()` after building the tabs.

### TMDb data in the edit dialog

- "Preview…" and "Apply" share one path: `tmdbProposedValues()` →
  `tmdbChanges()` against the *form* (unsaved edits included) →
  `EditMovieDialog::applyTmdbFields_()` with the chosen fields. Nothing is stored
  before Save.
- A value TMDb does not have never replaces an existing one. A new field needs
  `TmdbField`, `kAllFields`, `tmdbChanges()`, the dialog's `fieldName_()` and
  `applyTmdbFields_()`.
- `m_tmdbPosterPath` means "download this on Save". Set it only when the poster
  is applied, and clear it wherever another cover is chosen.

### Calendar window

- A separate non-modal `QWidget` (`Qt::Window`) created lazily by `MainWindow`
  (`showCalendarWindow_`, single instance, kept alive) — not a stacked view and
  not a dialog. `MainWindow` propagates theme changes to it via the
  `connectSettings_` lambda (`m_calendarWindow->refreshTheme()`).
- All data flows through `CalendarBuckets` (pure, in `CalendarBuckets.h/.cpp`):
  `buildBuckets(movies, basis)` groups by day/month/year and is recomputed on
  `LibraryController::moviesChanged()` and on basis change. Box-set **parents are
  skipped** (`m.boxSet.isParent`) — mirror this anywhere you aggregate movies, to
  match the grid's `IsBoxSetParentRole` filter. Release basis falls back to
  `productionYear` (year-only, no day placement); purchase basis has no fallback
  (undated). `byDay` is keyed by `QDate::toJulianDay()` (avoids relying on
  `qHash(QDate)`).
- The custom views never rescan per paint — they hold a const ptr to the cached
  buckets + a `CoverIndex`. Mini covers reuse the `CoverDelegate` scaling +
  `CoverCache::key(path, "calmini…")` pattern; `coverUpdated` bumps the cache and
  repaints. Shared cell rendering lives in `CalendarPaint::paintHybridCell`.
- The film popover **reuses `MovieDetailWidget`** verbatim inside a `Qt::Popup`
  frame (`MoviePopover`); `Qt::Popup` gives free close-on-outside/Esc. New string?
  run `lupdate` and add the German `.ts` entry (see `xyz::CalendarWindow` /
  `xyz::CalendarTimeline` contexts).

### Collection status (owned / wishlist)

- DP4 keeps wishlist entries **inside the same `Collection.xml`**, tagged via
  `<CollectionType>`. The importer has always parsed this correctly into
  `MediaItem::membership`; the gap was purely that nothing displayed or
  filtered on it, so wishlist entries looked like owned discs and inflated
  the title count.
- `domain/CollectionMembership.h` is the single source of truth:
  `CollectionStatus`, `isWishlistMembership()`, `matchesStatus()` and the
  QSettings key conversions. **`Owned` deliberately means "not on the
  wishlist"**, not `type == "Owned"` — DP4 also ships `Order` and `For Sale`,
  and this keeps the two filters exhaustive so nothing can vanish from both.
  There is a unit test asserting exactly that partition property.
- `CollectionFilterProxyModel` serves both views. Its role ids are injected
  (`setRoles`) because `MovieListModel` and `MovieTreeModel` have different
  role enums. It also absorbed the grid's old "hide box-set parents" filter,
  which used to be a `setFilterRole` + `"^false$"` regex — a bool→QString
  →regex round trip per row.
- The three remaining hard-coded `"Owned"` assignments
  (`LibraryController::addMovieFromTmdb`, `MainWindow::showAddTitleDialog_`,
  `EditMovieDialog::commit_`) are correct: they are defaults for *newly
  created* titles. `commit_` only re-derives `isPartOfOwnedCollection` when
  the user actually changed the status, so an imported `Order` entry is not
  silently reclassified by an unrelated edit.

### DVD Profiler backups (`.dpb`)

- Undocumented format, reverse-engineered from one real backup and checked field
  by field against the XML import of the same collection. The layout comment at
  the top of `DvdProfilerBackupImporter.cpp` is the reference.
- **Nothing may be dropped silently.** Every tag the mapper reads is marked as
  handled; `reportUnmapped()` turns any other tag with a non-default value into
  an `ImportNote`. Mappings that no reference data confirmed (reviews, purchase
  price, collection type, count-as, …) are imported *and* reported as
  `Unverified`. Remove that note only once real data has confirmed the field.
- Still unlocated because the reference backup never fills them: notes, tags,
  custom fields, purchase place, gift, wish priority, my links, location, most
  locks. A backup with these filled in plus its XML export settles them. `0x5c`
  is set on two real titles, meaning unknown.
- `DvdProfilerBackupTables` returns the spelling of the **XML export**, so both
  routes give the same data. Currencies are known only for EUR/GBP/NZD/CHF/USD.
- Name parts escape a double quote as `~`; roles and credited names do not.
- Covers have no id, only their position. If the image section does not end
  exactly at the end of the data, all covers are discarded.

### Backups (`.xyzbak`)

- tar inside one zstd frame, `manifest.json` first; layout and the rule for raising
  `kBackupFormatVersion` are in `backup/BackupFormat.h`. Schema changes do not
  raise it: the database carries its own version and is migrated on restore.
- The backed-up database is a `VACUUM INTO` copy whose cover paths are rewritten to
  `covers/<file>`, so covers from the DP4 Images folder end up in the library.
- `LibraryRestore::apply()` must leave a complete library at every point: covers are
  added under free names (never overwritten), all tables are replaced in **one**
  transaction, only then are old covers deleted. A new table is picked up by itself;
  anything stored *outside* `library.db` and `covers/` has to be added by hand.
- Renamed covers get a `-<8 hex>` suffix. Never derive a cover's path from the
  title id; read `coverFrontPath` / `coverBackPath`.
- Progress in `MainWindow::onBackupStateChanged_` drives the `QProgressBar` itself.
  `QProgressDialog::setValue()` processes events, so the result's message box opened
  inside that call and the dialog was deleted under it (crash).
- `m_libraryGeneration` in `LibraryController` drops poster replies that belong to a
  library replaced meanwhile. New asynchronous writes need the same check.
- New texts in `src/backup`: add the folder to the `lupdate` call.

### Re-import and app-only data

- `MovieRepository::insert` replaces the whole row. Imports must therefore go
  through `ImportWriter`, which carries over what no import file knows: `tmdbId`
  and covers inside `<library>/covers/`. Other edits made in the app are
  replaced, and the preview says so. New app-only fields belong into
  `MovieRepository::LocalData`.

### Combo packs and cast/crew headings

- `Movie::format` stays the single primary format (sorting, badge, edit dialog):
  the best disc in the box, see `primaryMediaFormat()` (v5 refiled older rows).
  `mediaTypes` holds all of them. Read it through `allMediaTypes()`, which
  ignores the list once an edit has made it stale.
- `actors` / `credits` contain **headings** as entries (`Person::isDivider()`,
  caption in `role`). Skip them wherever people are counted, searched or listed.

### Monetary amounts keep the source's formatting

- `MonetaryAmount::formattedValue` is DP4's own locale-formatted string
  ("€14,99"). `displayAmount()` prefers it and falls back to
  `value + " " + denominationType`.
- **Every editor must clear `formattedValue` when the amount or the currency
  changes** (`EditMovieDialog::commit_` does). We never synthesise a
  replacement — we don't know the conventions the source used, and a stale
  "€14,99" next to a newly typed `29.99` is worse than an unformatted value.

### Detail-pane free text (overview / notes) & HTML

- Source descriptions are inconsistent: some carry inline HTML (`<b>`, `<i>`,
  …), some are plain text. A `QLabel` left on the default `Qt::AutoText` decides
  per-string via `Qt::mightBeRichText()`, which scans only up to the first `<`
  **or newline** — so an overview with a line break *before* its first tag (e.g.
  "The Whale") is treated as plain and shows `<b>` literally, while one whose tag
  comes first (e.g. "Mortal Kombat") renders. That's the inconsistency users see.
- Fixed in `MovieDetailWidget`: the overview and notes labels are set to
  `Qt::RichText`, and text runs through `toDisplayHtml()` (anon namespace) —
  which renders the markup when a recognised inline tag appears *anywhere*, else
  HTML-escapes the text (so a stray `<` / `&` stays literal) and turns newlines
  into `<br>`. **Don't revert these labels to AutoText/PlainText**, and feed any
  new free-text field through `toDisplayHtml()` for the same consistency.

### Windows: GUI application with a CLI mode

- `WIN32_EXECUTABLE` is set, or Windows opens a console window next to the main
  window. `ParentConsole` in `main.cpp` attaches to the calling terminal when there
  are arguments and makes Qt log to stderr; without it the CLI mode is silent.
  Check `--version` in a terminal *and* through a pipe after changing either.

### Menu shortcuts & QKeySequence standard keys

- On **Windows**, `QKeySequence::Quit` and `QKeySequence::Preferences` don't
  resolve to a key chord — they map to the named system keys `Qt::Key_Exit` /
  `Qt::Key_Settings`, whose text is the bare word "Exit" / "Settings". A `QMenu`
  paints that word in the item's right-hand *shortcut* column, and with the
  German Qt translation (`qtbase_de.qm`) loaded it becomes "Beenden" /
  "Einstellungen" — so the entry looks like it has a doubled label
  ("Einstellungen … Einstellungen"). `QKeySequence::Refresh` → F5 is a real key
  and is unaffected.
- Fixed with `setStandardShortcut()` (anon namespace in `MainWindow.cpp`): it
  assigns a standard-key shortcut only when the portable text carries a modifier
  (`+`) or is a function key (`^F\d+$`). This keeps F5 and Linux's Ctrl+Q while
  dropping the phantom named-key text on Windows. **Don't go back to bare
  `action->setShortcut(QKeySequence::Quit/Preferences)`** — route standard keys
  through the helper.

### Releases & Linux packaging

- **One version source:** `project(xyz-profiler VERSION …)` in the top-level
  `CMakeLists.txt` → `APP_VERSION_STRING`. `release.yml`'s `prepare` job refuses
  a tag that disagrees, and also refuses one without a `CHANGELOG.md` section or
  a `<release version>` in the metainfo. Bump all three together (`RELEASE.md`).
- `XYZ_APP_ID` (`io.github.theinvisible.XyzProfiler`) names the desktop file,
  metainfo, icon and Flatpak, and is passed to `setDesktopFileName()` so Wayland
  maps the window to the desktop entry. Renaming it means renaming the files in
  `packaging/linux/` and the manifest.
- **Qt ≥ 6.5 rules out Ubuntu 24.04** (it ships 6.4): the `.deb` and Linux CI
  build in an `ubuntu:26.04` container; the Flatpak uses the KDE runtime.
- The Qt SQLite driver and QPA plugins are *plugins*, invisible to
  `dpkg-shlibdeps` — `debian/control` lists `libqt6sql6-sqlite` and
  `qt6-qpa-plugins` by hand. Without them the `.deb` installs but cannot open
  the library.
- The Flatpak build runs `ctest` inside the sandbox, which is what proves FTS5
  works with the runtime's SQLite. It has `--filesystem=home:ro` because DP4
  covers are referenced by path in the DP4 Images folder; a portal grant would
  not survive a restart.

## Useful references

- DVD Profiler 4 XML schema (community-mirrored, no longer on invelos.com)
- TMDb API docs: <https://developer.themoviedb.org/reference/intro/getting-started>
- Qt6 Widgets docs: <https://doc.qt.io/qt-6/qtwidgets-index.html>

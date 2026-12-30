# Changelog

All notable changes to XYZ-Profiler are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/). The section of a version is also the
text of its GitHub release (`packaging/changelog-section.sh`, see `RELEASE.md`).

## [Unreleased]

## [0.5.2] - 2026-12-30

### Fixed

- Windows: the program no longer opens a console window next to its own window.

## [0.5.1] - 2026-12-30

### Added

- **Back up and restore your library.** File > Create Backup writes the whole
  collection with all covers into a single `.xyzbak` file, including covers that
  are still in the DVD Profiler Images folder. File > Restore Backup checks such a
  file and then replaces your library with it. Your current library is saved to the
  `backups` folder next to it first; the last three of these copies are kept.
  Settings and your TMDb API key are not part of a backup.

## [0.5.0] - 2026-12-30

Your library is updated automatically the first time you start this version. Make a
copy of it beforehand if you want to be able to go back to 0.4.0.

### Added

- **Import DVD Profiler backups (`*.dpb`) directly.** A backup is a single file
  and contains all front and back covers, so neither the XML export nor the
  Images folder is needed. Choose it under File > Import from DVD Profiler. The
  preview lists anything that could not be carried over.
- **More of what DVD Profiler knows:** HDR10 and Dolby Vision, all disc formats
  of a combo pack (such as Blu-ray + 4K UHD), and the headings inside cast and
  crew lists. Import your collection again to fill them in for existing titles.
  A combo pack is listed under its best disc, so 4K + Blu-ray shows as 4K UHD.
- **Discs tab in the detail pane:** every disc of a title with its content, label,
  disc ID, layers and, if set, location and slot. The edit dialog has the same
  tab to change, add, remove and reorder discs.
- **Preview before updating a title from TMDb:** the edit dialog shows current and
  new values side by side, and you uncheck whatever should stay as it is.

### Changed

- **New look for the edit dialog:** cover, title and key facts stay in view at the
  top, related fields are grouped, ratings are set by clicking stars, and covers
  are shown larger. The mouse wheel now scrolls the form and no longer changes a
  number or list under the pointer.
- **Clicking a cover shows it large**, in the detail pane and in the edit dialog;
  another click or Esc closes it. The link below the cover still switches between
  front and back.
- Importing again keeps your TMDb links and the covers saved in the library.
  Before, both were lost. The preview says how many titles will be replaced.

### Fixed

- The age rating in the detail pane shows the rating itself ("FSK-12") instead of
  a cut-off system name ("Film & T").
- Applying TMDb data in the edit dialog no longer empties fields for which TMDb
  has no data, and no longer replaces the cover after a failed download of the
  details. If you picked your own cover before, the one chosen last is saved.
- Studio, company and country names that contain a comma ("Metro-Goldwyn-Mayer,
  Inc.") are no longer split in two when a title is saved in the edit dialog.
- Saving a title in the edit dialog no longer cuts its runtime to 600 minutes. If
  you edited a long box set with an earlier version, check its runtime.
- Enter in the TMDb search or the genre field of the edit dialog no longer saves
  and closes the dialog.

## [0.4.0] - 2026-12-20

### Added

- **Packages for Linux:** a `.deb` for Ubuntu 26.04 and newer, and a Flatpak
  bundle for any other distribution. Both install a menu entry and an icon.
- **Owned and wishlist titles are kept apart.** DVD Profiler stores wishlist
  entries in the same `Collection.xml`, so until now they appeared among your
  discs and counted towards the total. A filter in the toolbar switches between
  Owned (the default), Wishlist and All, and the status bar counts both
  separately. The status can be changed in the edit dialog.
- **Loans:** lend a title from the detail pane (borrower and an optional due
  date) and take it back again. The loan history imported from DVD Profiler is
  shown in a History section.
- **The rest of the DVD Profiler data is now visible:** all four of your review
  ratings (film, video, audio, extras; three of them also as optional list
  columns), custom fields (shown and editable), purchase price and suggested
  retail price, collection number, "counts as", wish priority and your links.
- Click the cover in the detail pane to flip to the back cover.

### Changed

- Scrolling through large collections is smooth: covers are now loaded in the
  background instead of while the grid and the list are drawn.
- Resizing the window and switching themes are faster.

### Fixed

- `xyz-profiler --version` reported 0.3.0 regardless of the actual version.

## [0.3.0] - 2026-05-31

First public release, for Windows: import from DVD Profiler 4, SQLite library
with full-text search, cover grid and list view, title editing, TMDb lookups
and bulk matching, calendar window, English and German interface.

# --- Domain layer ----------------------------------------------------------
add_library(xyz_domain INTERFACE)

target_sources(xyz_domain INTERFACE
    FILE_SET HEADERS
    BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
    FILES
        domain/AudioTrack.h
        domain/BoxSet.h
        domain/CollectionMembership.h
        domain/CustomField.h
        domain/Disc.h
        domain/EmbeddedCover.h
        domain/Event.h
        domain/IdMetadata.h
        domain/LoanInfo.h
        domain/LoanOps.h
        domain/MediaFormat.h
        domain/MediaItem.h
        domain/MonetaryAmount.h
        domain/Movie.h
        domain/Person.h
        domain/PurchaseInfo.h
        domain/RatingInfo.h
        domain/Review.h
        domain/VideoFormat.h
)

target_include_directories(xyz_domain INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(xyz_domain INTERFACE
    Qt6::Core
)

# --- Importers -------------------------------------------------------------
add_library(xyz_importers STATIC
    importers/ImportNote.h
    importers/Importer.h
    importers/ImporterFactory.h
    importers/ImporterFactory.cpp
    importers/dvdprofiler/DvdProfilerBackupImporter.h
    importers/dvdprofiler/DvdProfilerBackupImporter.cpp
    importers/dvdprofiler/DvdProfilerBackupTables.h
    importers/dvdprofiler/DvdProfilerBackupTables.cpp
    importers/dvdprofiler/DvdProfilerXmlImporter.h
    importers/dvdprofiler/DvdProfilerXmlImporter.cpp
)
target_link_libraries(xyz_importers
    PUBLIC xyz_domain Qt6::Core
)
target_include_directories(xyz_importers
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
)

# --- TMDb client -----------------------------------------------------------
add_library(xyz_tmdb STATIC
    tmdb/TmdbChanges.h
    tmdb/TmdbChanges.cpp
    tmdb/TmdbClient.h
    tmdb/TmdbClient.cpp
    tmdb/TmdbTypes.h
)
target_link_libraries(xyz_tmdb
    PUBLIC xyz_domain Qt6::Core Qt6::Network
)
target_include_directories(xyz_tmdb
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
)

# --- Persistence -----------------------------------------------------------
add_library(xyz_db STATIC
    db/CoverFile.h
    db/Database.h
    db/Database.cpp
    db/ImportWriter.h
    db/ImportWriter.cpp
    db/Migrations.h
    db/Migrations.cpp
    db/MovieRepository.h
    db/MovieRepository.cpp
)
target_link_libraries(xyz_db
    PUBLIC xyz_domain Qt6::Core Qt6::Sql
)
target_include_directories(xyz_db
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
)

# --- Backup and restore (*.xyzbak) -----------------------------------------
add_library(xyz_backup STATIC
    backup/BackupFormat.h
    backup/LibraryBackup.h
    backup/LibraryBackup.cpp
    backup/LibraryRestore.h
    backup/LibraryRestore.cpp
    backup/TarArchive.h
    backup/TarArchive.cpp
    backup/ZstdStream.h
    backup/ZstdStream.cpp
)
target_link_libraries(xyz_backup
    PUBLIC xyz_db Qt6::Core Qt6::Sql
    PRIVATE xyz_zstd
)
target_include_directories(xyz_backup
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
)

# --- Application (Qt Widgets) ---------------------------------------------
qt_add_executable(xyz-profiler
    main.cpp
    models/CollectionFilterProxyModel.h
    models/CollectionFilterProxyModel.cpp
    models/MovieListModel.h
    models/MovieListModel.cpp
    models/MovieSortProxyModel.h
    models/MovieSortProxyModel.cpp
    models/MovieTableModel.h
    models/MovieTableModel.cpp
    models/MovieTreeModel.h
    models/MovieTreeModel.cpp
    controllers/LibraryController.h
    controllers/LibraryController.cpp
    controllers/SettingsController.h
    controllers/SettingsController.cpp
    ui/DarkFusionStyle.h
    ui/DarkFusionStyle.cpp
    ui/Theme.h
    ui/Theme.cpp
    ui/IconFactory.h
    ui/IconFactory.cpp
    ui/CoverArt.h
    ui/CoverArt.cpp
    ui/CoverCache.h
    ui/CoverLoader.h
    ui/CoverLoader.cpp
    ui/CoverViewer.h
    ui/CoverViewer.cpp
    ui/FlowLayout.h
    ui/FlowLayout.cpp
    ui/MovieRowDelegate.h
    ui/MovieRowDelegate.cpp
    ui/MainWindow.h
    ui/MainWindow.cpp
    ui/CoverGridWidget.h
    ui/CoverGridWidget.cpp
    ui/MovieDetailWidget.h
    ui/MovieDetailWidget.cpp
    ui/CalendarBuckets.h
    ui/CalendarBuckets.cpp
    ui/CalendarPaint.h
    ui/CalendarPaint.cpp
    ui/CalendarMonthView.h
    ui/CalendarMonthView.cpp
    ui/CalendarYearView.h
    ui/CalendarYearView.cpp
    ui/CalendarTimeline.h
    ui/CalendarTimeline.cpp
    ui/MoviePopover.h
    ui/MoviePopover.cpp
    ui/DayPopover.h
    ui/DayPopover.cpp
    ui/CalendarWindow.h
    ui/CalendarWindow.cpp
    ui/TmdbPreviewDialog.h
    ui/TmdbPreviewDialog.cpp
    ui/TmdbMatchDialog.h
    ui/TmdbMatchDialog.cpp
    ui/AddTitleDialog.h
    ui/AddTitleDialog.cpp
    ui/BulkTmdbMatchDialog.h
    ui/BulkTmdbMatchDialog.cpp
    ui/DiscsEditor.h
    ui/DiscsEditor.cpp
    ui/FormCard.h
    ui/FormCard.cpp
    ui/StarRating.h
    ui/StarRating.cpp
    ui/EditMovieDialog.h
    ui/EditMovieDialog.cpp
    ui/ImportPreviewDialog.h
    ui/ImportPreviewDialog.cpp
    ui/RestoreDialog.h
    ui/RestoreDialog.cpp
    ui/LendDialog.h
    ui/LendDialog.cpp
    ui/SettingsDialog.h
    ui/SettingsDialog.cpp
    ${CMAKE_SOURCE_DIR}/resources/app.qrc
    $<$<PLATFORM_ID:Windows>:${CMAKE_SOURCE_DIR}/resources/app.rc>
)

# Without this, Windows opens a console window next to the main window. The CLI
# mode finds its console in main.cpp.
set_target_properties(xyz-profiler PROPERTIES WIN32_EXECUTABLE TRUE)

target_compile_definitions(xyz-profiler PRIVATE
    APP_VERSION_STRING="${PROJECT_VERSION}"
    APP_ID_STRING="${XYZ_APP_ID}"
)

set(TS_FILES
    ${CMAKE_SOURCE_DIR}/translations/xyz-profiler_de.ts
)
qt_add_translations(xyz-profiler
    TS_FILES ${TS_FILES}
    RESOURCE_PREFIX "/i18n"
)

target_link_libraries(xyz-profiler
    PRIVATE
        xyz_domain
        xyz_importers
        xyz_db
        xyz_backup
        xyz_tmdb
        Qt6::Core
        Qt6::Concurrent
        Qt6::Gui
        Qt6::Network
        Qt6::Widgets
        Qt6::Sql
        Qt6::Svg
)

target_include_directories(xyz-profiler
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/ui
)

if(WIN32)
    # Prefer Qt's imported target: it always belongs to the Qt that
    # find_package() resolved. A cached find_program() result goes stale
    # after a Qt upgrade and keeps pointing at the removed install.
    if(TARGET Qt6::windeployqt)
        set(_windeployqt "$<TARGET_FILE:Qt6::windeployqt>")
    else()
        find_program(WINDEPLOYQT_EXE windeployqt
            HINTS "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}")
        set(_windeployqt "${WINDEPLOYQT_EXE}")
    endif()
    if(_windeployqt)
        add_custom_command(TARGET xyz-profiler POST_BUILD
            COMMAND "${_windeployqt}"
                    --translations de,en
                    --no-system-d3d-compiler
                    --no-opengl-sw
                    "$<TARGET_FILE:xyz-profiler>"
            COMMENT "Deploying Qt runtime next to xyz-profiler.exe"
            VERBATIM
        )
    else()
        message(WARNING
            "windeployqt not found — xyz-profiler.exe will need Qt's bin/ on PATH.")
    endif()
endif()

# --- Linux install layout (.deb via packaging/build-deb.sh, Flatpak) ---------
# Translations are compiled into the binary's resources (qt_add_translations),
# so the executable plus the desktop integration files is the whole install.
if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    set(_xyz_linux_dir "${CMAKE_SOURCE_DIR}/packaging/linux")
    install(TARGETS xyz-profiler RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "${_xyz_linux_dir}/${XYZ_APP_ID}.desktop"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    install(FILES "${_xyz_linux_dir}/${XYZ_APP_ID}.metainfo.xml"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo")
    install(FILES "${_xyz_linux_dir}/${XYZ_APP_ID}.png"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps")
endif()

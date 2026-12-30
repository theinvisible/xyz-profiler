# See README.md. Third-party code: no Qt code generators, no warnings.
find_package(Threads REQUIRED)

add_library(xyz_zstd STATIC zstd.c zstd.h zstd_errors.h)
set_target_properties(xyz_zstd PROPERTIES AUTOMOC OFF AUTORCC OFF AUTOUIC OFF)
target_include_directories(xyz_zstd SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(xyz_zstd PRIVATE Threads::Threads)
target_compile_options(xyz_zstd PRIVATE $<IF:$<C_COMPILER_ID:MSVC>,/w,-w>)

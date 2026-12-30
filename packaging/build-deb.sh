#!/bin/bash
#
# Builds the Debian package of XYZ-Profiler.
#
# One build path for everyone: .github/workflows/release.yml runs this script in the ubuntu:26.04 container, and it
# works the same locally. To build the package differently, change it here.
#
# Usage: packaging/build-deb.sh [source dir] [output dir]
#
# Both default to the current directory. The source tree is copied before building, so the working tree does not
# pick up build artefacts or root-owned files.
#
# Progress goes to stdout via log(). The LAST line of stdout is the path of the finished package:
#
#     deb="$(bash packaging/build-deb.sh "$src" "$out" | tail -n1)"
#
# Environment:
#
#     XYZ_VERSION_SUFFIX=~x   appended to the package version, e.g. ~resolute. The tilde sorts before the bare
#                             version (Debian convention for distribution-bound packages).
#     XYZ_RUN_TESTS=1         also builds and runs the QtTest binaries (ctest) before packaging. CI sets it, so the
#                             tests run once against the Qt and compiler of the target distribution.
#
# The binary links against the distribution's Qt 6 and glibc, so the package only installs on that release or a
# newer one; that is why CI builds it inside exactly the distribution it is meant for.

set -euo pipefail

SRC="${1:-$PWD}"
OUT="${2:-$PWD}"

log() { printf '==> %s\n' "$*"; }
die() { printf 'build-deb: %s\n' "$*" >&2; exit 1; }

[[ -f "$SRC/CMakeLists.txt" ]] || die "$SRC/CMakeLists.txt missing: is this the source directory?"
[[ -f "$SRC/debian/control" ]] || die "$SRC/debian/control missing"

SRC="$(cd "$SRC" && pwd)"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"

# Version from CMakeLists.txt only. project( spans several lines, hence -z.
VERSION="$(grep -zoP 'project\(xyz-profiler\s+VERSION\s+\K[0-9]+\.[0-9]+\.[0-9]+' "$SRC/CMakeLists.txt" \
           | tr -d '\0' || true)"
[[ -n "$VERSION" ]] || die "no version found in $SRC/CMakeLists.txt"
PKG_VERSION="${VERSION}${XYZ_VERSION_SUFFIX:-}"
PACKAGE_NAME="xyz-profiler"
APP_ID="io.github.theinvisible.XyzProfiler"
ARCH="$(dpkg --print-architecture)"
log "XYZ-Profiler $PKG_VERSION ($ARCH)"

for tool in cmake ninja g++ dpkg-deb dpkg-shlibdeps; do
    command -v "$tool" >/dev/null 2>&1 \
        || die "$tool missing: install the packages from packaging/build-depends.txt"
done

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
# Otherwise set -e aborts silently (e.g. inside an assignment from $(...)).
trap 'printf "build-deb: aborted at line %s: %s\n" "$LINENO" "$BASH_COMMAND" >&2' ERR

# ---------------------------------------------------------------- Copy of the source tree
BUILD_SRC="$WORK/src"
log "copying the source tree"
mkdir -p "$BUILD_SRC"
tar -C "$SRC" \
    --exclude='./.git' \
    --exclude='./.idea' \
    --exclude='./.junie' \
    --exclude='./build' \
    --exclude='./build-*' \
    --exclude='./cmake-build-*' \
    --exclude='./.flatpak-builder' \
    --exclude='*.deb' \
    -cf - . | tar -C "$BUILD_SRC" -xf -

# ---------------------------------------------------------------- Build
BUILD="$WORK/build"
log "building"
cmake -S "$BUILD_SRC" -B "$BUILD" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr >/dev/null \
    || die "cmake configure failed"
cmake --build "$BUILD" --target xyz-profiler >/dev/null || die "build failed"
if [[ "${XYZ_RUN_TESTS:-0}" == "1" ]]; then
    log "building and running the tests"
    cmake --build "$BUILD" >/dev/null || die "building the tests failed"
    # Output to stderr: stdout belongs to the package path on its last line.
    QT_QPA_PLATFORM=offscreen ctest --test-dir "$BUILD" --output-on-failure -j "$(nproc)" >&2 \
        || die "tests failed"
fi

# ---------------------------------------------------------------- Stage
PACKAGE_DIR="$WORK/${PACKAGE_NAME}_${PKG_VERSION}_${ARCH}"
log "installing into $PACKAGE_DIR"
DESTDIR="$PACKAGE_DIR" cmake --install "$BUILD" --strip >/dev/null || die "cmake --install failed"
[[ -x "$PACKAGE_DIR/usr/bin/xyz-profiler" ]] || die "no executable at usr/bin/xyz-profiler"
[[ -f "$PACKAGE_DIR/usr/share/applications/${APP_ID}.desktop" ]] || die "desktop file missing"
[[ -f "$PACKAGE_DIR/usr/share/metainfo/${APP_ID}.metainfo.xml" ]] || die "metainfo missing"

DOC="$PACKAGE_DIR/usr/share/doc/${PACKAGE_NAME}"
mkdir -p "$DOC"
cat >"$DOC/copyright" <<'EOF'
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: xyz-profiler
Source: https://github.com/theinvisible/xyz-profiler

Files: *
Copyright: 2026 Rene Hadler
License: GPL-3.0-or-later
 This program is free software: you can redistribute it and/or modify it under
 the terms of the GNU General Public License as published by the Free Software
 Foundation, either version 3 of the License, or (at your option) any later
 version.
 .
 On Debian systems, the complete text of the GNU General Public License
 version 3 can be found in "/usr/share/common-licenses/GPL-3".
EOF
# zstd is compiled in; its licence as a paragraph of the same file: indented, empty lines as " .".
{
    printf '\nFiles: third_party/zstd/*\nCopyright: Meta Platforms, Inc. and affiliates\nLicense: BSD-3-Clause\n'
    tr -d '\r' <"$BUILD_SRC/third_party/zstd/LICENSE" | sed -e 's/^$/./' -e 's/^/ /'
} >>"$DOC/copyright"
# This version's section of CHANGELOG.md, in Debian format.
{
    printf '%s (%s) stable; urgency=medium\n\n' "$PACKAGE_NAME" "$PKG_VERSION"
    if notes="$(bash "$BUILD_SRC/packaging/changelog-section.sh" "$VERSION" "$BUILD_SRC/CHANGELOG.md" 2>/dev/null)"; then
        printf '%s\n' "$notes" | sed -e 's/^/  /'
    else
        printf '  * XYZ-Profiler %s\n' "$VERSION"
    fi
    printf '\n -- Rene Hadler <noreply@users.noreply.github.com>  %s\n' "$(date -R)"
} | gzip -9n >"$DOC/changelog.gz"
find "$PACKAGE_DIR/usr" -type d -exec chmod 755 {} +
find "$PACKAGE_DIR/usr" -type f -exec chmod 644 {} +
chmod 755 "$PACKAGE_DIR/usr/bin/xyz-profiler"

# ---------------------------------------------------------------- control
# Depends from the libraries actually linked (Qt 6 and glibc in the build system's versions).
mkdir -p "$WORK/shlibs/debian" "$PACKAGE_DIR/DEBIAN"
printf 'Source: xyz-profiler\n\nPackage: xyz-profiler\nArchitecture: any\n' >"$WORK/shlibs/debian/control"
SHLIBS="$(cd "$WORK/shlibs" && dpkg-shlibdeps -O "$PACKAGE_DIR/usr/bin/xyz-profiler")" \
    || die "dpkg-shlibdeps failed"
DEPENDS="$(printf '%s\n' "$SHLIBS" | sed -n 's/^shlibs:Depends=//p')"
[[ -n "$DEPENDS" ]] || die "dpkg-shlibdeps found no dependencies"
log "Depends: $DEPENDS"

INSTALLED_SIZE="$(du -sk "$PACKAGE_DIR/usr" | cut -f1)"
sed -e "s/@VERSION@/${PKG_VERSION}/" \
    -e "s/@DEPENDS@/${DEPENDS}/" \
    -e "s/^Architecture: .*/Architecture: ${ARCH}/" \
    -e "s|^Homepage:|Installed-Size: ${INSTALLED_SIZE}\nHomepage:|" \
    "$BUILD_SRC/debian/control" >"$PACKAGE_DIR/DEBIAN/control"
chmod 644 "$PACKAGE_DIR/DEBIAN/control"
grep -q '^Installed-Size:' "$PACKAGE_DIR/DEBIAN/control" \
    || die "Installed-Size missing: did debian/control lose its Homepage field?"

# ---------------------------------------------------------------- Package
log "building the package"
dpkg-deb --build --root-owner-group "$PACKAGE_DIR" >/dev/null
# Dot instead of tilde in the file name: GitHub renames ~ to . in release assets on upload, and the installation
# instructions would then name a file that does not exist. The package version keeps the tilde.
DEB="$OUT/${PACKAGE_NAME}_${PKG_VERSION//\~/.}_${ARCH}.deb"
mv -f "${PACKAGE_DIR}.deb" "$DEB"

log "$DEB"
log "install: sudo apt-get install ./$(basename "$DEB")"

# The path the caller needs: must stay the last line on stdout.
printf '%s\n' "$DEB"

#!/bin/sh
# Builds marqius-louis with liblouis inside it, and lays it down with its tables:
#
#   dist/marqius-louis        the program (one static program where the system can make one: Linux)
#   dist/tables/              liblouis's braille tables, found by the program beside itself
#   dist/LICENSE              marqius-louis's own licence (MIT)
#   dist/LICENSE.liblouis     liblouis's licence (GNU LGPL 2.1 or later)
#
#   ./build.sh [LIBLOUIS_VERSION]          liblouis 3.40.0 when none is named
#
# Needs a C compiler, make, tar, and curl or wget. liblouis comes from its own GitHub release and
# is checked against the SHA-256 pinned below for that version (LIBLOUIS_SHA256 names another).
# Characters are 4 bytes wide (--enable-ucs4), so letters beyond U+FFFF reach the tables whole.
#
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 the marqius authors
set -eu

VERSION=${1:-3.40.0}
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=${WORK:-$HERE/build}
DIST=${DIST:-$HERE/dist}

case "$VERSION" in
	# (the SHA-256 GitHub served on 9 Dec 2026, the same as Homebrew's formula records)
	3.40.0) PINNED=0527738de38be935dca6e9e0031d4700a07cb4ccf6e078939f330268bd482231 ;;
	*) PINNED= ;;
esac
SHA256=${LIBLOUIS_SHA256:-$PINNED}

URL="https://github.com/liblouis/liblouis/releases/download/v$VERSION/liblouis-$VERSION.tar.gz"
TARBALL="$WORK/liblouis-$VERSION.tar.gz"
SRC="$WORK/liblouis-$VERSION"
PREFIX="$WORK/prefix-$VERSION"

mkdir -p "$WORK"
if [ ! -f "$TARBALL" ]; then
	echo "fetching $URL"
	if command -v curl >/dev/null 2>&1; then
		curl -fsSL -o "$TARBALL.part" "$URL"
	else
		wget -q -O "$TARBALL.part" "$URL"
	fi
	mv "$TARBALL.part" "$TARBALL"
fi
GOT=$( (sha256sum "$TARBALL" 2>/dev/null || shasum -a 256 "$TARBALL") | cut -d' ' -f1)
if [ -z "$SHA256" ] || [ "$SHA256" = PIN_ME ]; then
	echo "liblouis $VERSION's tarball has SHA-256 $GOT: pin it in build.sh (or give LIBLOUIS_SHA256) to build" >&2
	exit 3
fi
if [ "$GOT" != "$SHA256" ]; then
	echo "liblouis $VERSION's tarball has SHA-256 $GOT, not the $SHA256 expected: not built" >&2
	exit 3
fi

if [ ! -f "$PREFIX/lib/liblouis.a" ]; then
	rm -rf "$SRC"
	tar -xzf "$TARBALL" -C "$WORK"
	(
		cd "$SRC"
		./configure --prefix="$PREFIX" --enable-static --disable-shared --enable-ucs4 --without-yaml --disable-dependency-tracking >"$WORK/configure.log" 2>&1
		JOBS=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
		# (the library leans on liblouis's own copy of gnulib, built first)
		make -j"$JOBS" -C gnulib >"$WORK/make.log" 2>&1
		make -j"$JOBS" -C liblouis >>"$WORK/make.log" 2>&1
		make -C liblouis install >>"$WORK/make.log" 2>&1
	)
fi

STATIC=-static
case "$(uname -s)" in Darwin) STATIC= ;; esac
rm -rf "$DIST"
mkdir -p "$DIST/tables"
${CC:-cc} -O2 $STATIC -o "$DIST/marqius-louis" "$HERE/marqius-louis.c" -I"$PREFIX/include" "$PREFIX/lib/liblouis.a"
cp "$SRC/tables/"*.* "$DIST/tables/"
cp "$HERE/LICENSE" "$DIST/LICENSE"
cp "$SRC/COPYING.LESSER" "$DIST/LICENSE.liblouis"
"$DIST/marqius-louis" --version
echo "laid down in $DIST: $(ls "$DIST/tables" | wc -l | tr -d ' ') tables"

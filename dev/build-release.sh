#!/bin/sh
# Builds the release binary of turbocov for one PHP minor version, and runs the tests with it. The release workflow uses this script.
# Give the first release of the minor version: the binary then uses no function that a later release adds, and loads in each release.
# Usage: dev/build-release.sh <PHP version> <sha256 of the tar.xz> <nts|zts> <PHP prefix> <output file> [PHP configure options]
# The script builds PHP into the prefix. When the prefix has a PHP already (from a cache), the script uses it.
set -eu

version="${1:?PHP version, for example 8.4.1}"
sha256="${2:?sha256 of php-<version>.tar.xz}"
thread_safety="${3:?nts or zts}"
prefix="${4:?PHP install prefix}"
output="${5:?output file, for example out/turbocov.so}"
shift 5

source_dir="$(cd "$(dirname "$0")/.." && pwd)"

# The Alpine image has no build tools. PHP on arm64 needs the headers of Linux.
if command -v apk > /dev/null; then
    apk add --no-cache --quiet build-base autoconf curl xz linux-headers
fi

if [ ! -x "$prefix/bin/php" ]; then
    [ "$thread_safety" = "zts" ] && set -- --enable-zts "$@"
    "$source_dir/dev/build-php.sh" "$version" "$sha256" "$prefix" "$@"
fi

# This PHP has no PCOV, Xdebug and parallel. Thus their tests skip, and only thread-safe PHP runs the test with parallel.
skips=2
[ "$thread_safety" = "zts" ] && skips=3

# A copy keeps the build files of this PHP out of the source directory.
build_dir="$(mktemp -d)"
cp -R "$source_dir/." "$build_dir"
cd "$build_dir"
PATH="$prefix/bin:$PATH" EXPECT_SKIPS="$skips" dev/build-in-place.sh turbocov

mkdir -p "$(dirname "$output")"
cp modules/turbocov.so "$output"

#!/bin/sh
# Runs the project in tests/pcov-mode-phpunit with one PHPUnit version and the PCOV mode build. The CI uses this script.
# The run fails when the lines of the Clover report differ from tests/pcov-mode-phpunit/expected-lines.txt.
# Usage: dev/test-pcov-mode-phpunit.sh <phpunit-major-version>
# Needs: php and composer in PATH, and modules/turbocov.so from "dev/build-in-place.sh pcov".
set -eu

version="${1:?PHPUnit major version, for example 9}"
root="$(cd "$(dirname "$0")/.." && pwd)"
project="$(mktemp -d)"

cp -r "$root/tests/pcov-mode-phpunit/." "$project"
mkdir "$project/ini"

# PHPUnit starts a new PHP process for a test in isolation. A "-d" option does not reach that process, an ini file does.
printf 'extension=%s\npcov.directory=%s\n' "$root/modules/turbocov.so" "$project/src" > "$project/ini/turbocov.ini"

# The empty first entry keeps the ini files of the PHP installation.
export PHP_INI_SCAN_DIR=":$project/ini"

# A report from the real PCOV proves nothing about turbocov.
php --ri pcov | grep -q "turbocov support" || {
    echo "PHP does not load turbocov with the name pcov." >&2
    exit 1
}

cd "$project"
composer require --dev --no-interaction --no-progress "phpunit/phpunit:^$version"

run() {
    rm -f clover.xml
    php vendor/bin/phpunit --no-configuration --bootstrap vendor/autoload.php --coverage-filter src --coverage-clover clover.xml "$@" tests

    php print-lines.php clover.xml | diff expected-lines.txt - || {
        echo "The report differs from expected-lines.txt ('<' is expected, '>' is the report)." >&2
        exit 1
    }
}

run
run --process-isolation

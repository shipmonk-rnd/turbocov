--TEST--
In phpdbg the extension does nothing and ensure_can_collect() and start() throw an exception
--EXTENSIONS--
turbocov
--SKIPIF--
<?php
if (!getenv('TEST_PHPDBG_EXECUTABLE')) {
    die('skip phpdbg is not available');
}
?>
--FILE--
<?php
$command = [
    getenv('TEST_PHPDBG_EXECUTABLE'),
    '-n',
    '-d', 'extension_dir=' . ini_get('extension_dir'),
    '-d', 'extension=turbocov',
    '-d', 'opcache.enable=0',
    '-d', 'turbocov.collect_paths=' . __DIR__ . '/fixtures',
    '-qrr', __DIR__ . '/fixtures/sapi-not-cli.php',
];

passthru(implode(' ', array_map('escapeshellarg', $command)));
?>
--EXPECT--
ensure_can_collect(): turbocov cannot collect coverage: the SAPI is phpdbg. Only the CLI is supported
start(): turbocov cannot collect coverage: the SAPI is phpdbg. Only the CLI is supported
[]
disabled_reason: "the SAPI is phpdbg. Only the CLI is supported"
collecting: false
collected_files: 0
installed_probes: 0
fired_probes: 0
jump_table_files: 0
live_units: 0

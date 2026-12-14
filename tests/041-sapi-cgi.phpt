--TEST--
In php-cgi the extension does nothing and ensure_can_collect() and start() throw an exception
--EXTENSIONS--
turbocov
--CGI--
--INI--
opcache.enable=0
turbocov.collect_paths={PWD}/fixtures
--FILE--
<?php
require __DIR__ . '/fixtures/sapi-not-cli.php';
?>
--EXPECT--
ensure_can_collect(): turbocov cannot collect coverage: the SAPI is cgi-fcgi. Only the CLI is supported
start(): turbocov cannot collect coverage: the SAPI is cgi-fcgi. Only the CLI is supported
[]
disabled_reason: "the SAPI is cgi-fcgi. Only the CLI is supported"
collecting: false
collected_files: 0
installed_probes: 0
fired_probes: 0
jump_table_files: 0
live_units: 0

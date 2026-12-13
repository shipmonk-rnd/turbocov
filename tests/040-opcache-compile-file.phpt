--TEST--
The functions and the methods of a file that opcache_compile_file() compiled are known, and the file does not run
--EXTENSIONS--
turbocov
--SKIPIF--
<?php
if (!extension_loaded('Zend OPcache')) {
    die('skip OPcache is not loaded');
}
?>
--INI--
opcache.enable=1
opcache.enable_cli=1
opcache.jit=disable
opcache.optimization_level=0
opcache.protect_memory=0
opcache.file_update_protection=0
turbocov.collect_paths={PWD}/fixtures
turbocov.branches=1
--FILE--
<?php
$file = __DIR__ . '/fixtures/compiled-not-loaded.php';

var_dump(opcache_compile_file($file));
var_dump(opcache_is_script_cached($file));
var_dump(\turbocov\get_debug_info($file)['skip_reason']);

$lines = array_keys(\turbocov\get_executable_lines([$file])[$file] ?? []);
sort($lines);
echo 'executable lines ', json_encode($lines), "\n";

foreach (\turbocov\get_executable_branches([$file])[$file] ?? [] as $function => $ranges) {
    echo $function, ': ', json_encode($ranges), "\n";
}

// PHP declared the function, so code can call it. Its lines and its branches are recorded.
\turbocov\start();
echo \Fixtures\ring(1), "\n";
$result = \turbocov\stop_with_branches();
echo 'lines that ran ', json_encode(array_keys($result['lines'][$file] ?? [])), "\n";
echo 'branches that ran ', json_encode(array_map('array_keys', $result['branches'][$file] ?? [])), "\n";
?>
--EXPECT--
bool(true)
bool(true)
NULL
executable lines [9,10,13,20]
Fixtures\ring: [[9,9],[10,10],[13,13]]
Fixtures\Bell::ring: [[20,20],[20,20],[20,20],[20,20]]
ding
lines that ran [9,13]
branches that ran {"Fixtures\\ring":[0,2]}

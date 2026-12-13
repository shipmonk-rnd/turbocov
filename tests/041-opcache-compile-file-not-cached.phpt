--TEST--
The same holds for a file that OPcache compiles and does not cache, because the file is too new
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
opcache.file_update_protection=3600
turbocov.collect_paths={PWD}/fixtures
--FILE--
<?php
$file = __DIR__ . '/fixtures/compiled-not-loaded.php';
touch($file);

var_dump(opcache_compile_file($file));
var_dump(opcache_is_script_cached($file));

$lines = array_keys(\turbocov\get_executable_lines([$file])[$file] ?? []);
sort($lines);
echo 'executable lines ', json_encode($lines), "\n";
?>
--EXPECT--
bool(true)
bool(false)
executable lines [9,10,13,20]

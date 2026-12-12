--TEST--
stop_with_branches() gives each branch that ran as "number => 1", also for code that PHP compiled two times
--EXTENSIONS--
turbocov
--INI--
turbocov.collect_paths={PWD}/fixtures
turbocov.branches=1
--FILE--
<?php
$file = __DIR__ . '/fixtures/branches-included-twice.php';

\turbocov\start();
$first = require $file;
$second = require $file;
$result = \turbocov\stop_with_branches();

echo $first, ', ', $second, "\n";
echo json_encode(\turbocov\get_executable_branches([$file])[$file]), "\n";

foreach ($result['branches'][$file] as $function => $branches) {
    ksort($branches);

    foreach ($branches as $number => $value) {
        echo $function, ': ', $number, ' => ', $value, "\n";
    }
}
?>
--EXPECT--
first, second
{"{main}":[[3,3],[3,3],[3,3],[3,3]]}
{main}: 0 => 1
{main}: 1 => 1
{main}: 2 => 1
{main}: 3 => 1

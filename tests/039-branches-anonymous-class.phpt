--TEST--
A closure in a method of an anonymous class has the method and the line in its name
--EXTENSIONS--
turbocov
--INI--
turbocov.collect_paths={PWD}/fixtures
turbocov.branches=1
--FILE--
<?php
$file = __DIR__ . '/fixtures/branches-anonymous-class.php';
require $file;

\turbocov\start();
make_checker()->check([1]);
$ran = \turbocov\stop_with_branches()['branches'][$file];

foreach (\turbocov\get_executable_branches([$file])[$file] as $function => $ranges) {
    $numbers = array_keys($ran[$function] ?? []);
    sort($numbers);
    echo $function, ': ', count($ranges), ' branches, ran ', json_encode($numbers), "\n";
}

$outer = make_checker()->nested();
\turbocov\start();
$inner = $outer();
$outerHits = \turbocov\stop_with_branches()['branches'][$file];
\turbocov\start();
$inner();
$innerHits = \turbocov\stop_with_branches()['branches'][$file];
echo 'outer: ', json_encode($outerHits), "\n";
echo 'inner: ', json_encode($innerHits), "\n";
?>
--EXPECT--
{main}: 1 branches, ran []
make_checker: 1 branches, ran [0]
class@anonymous::check: 1 branches, ran [0]
{closure:class@anonymous::check():8}: 4 branches, ran [0,1,3]
class@anonymous::nested: 1 branches, ran []
{closure:class@anonymous::nested():13}: 1 branches, ran []
{closure:{closure:class@anonymous::nested():13}:14}: 1 branches, ran []
outer: {"{closure:class@anonymous::nested():13}":[1]}
inner: {"{closure:{closure:class@anonymous::nested():13}:14}":[1]}

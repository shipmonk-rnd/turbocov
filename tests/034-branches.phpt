--TEST--
With turbocov.branches, stop_with_branches() gives the branches that ran, and get_executable_branches() all of them
--EXTENSIONS--
turbocov
--INI--
turbocov.collect_paths={PWD}/fixtures
turbocov.branches=1
--FILE--
<?php
$file = __DIR__ . '/fixtures/branches.php';
require $file;

function show(string $label, array $result, string $file): void
{
    $lines = array_keys($result['lines'][$file] ?? []);
    sort($lines);
    echo $label, "\n  lines ", json_encode($lines), "\n";

    foreach ($result['branches'][$file] ?? [] as $function => $branches) {
        $numbers = array_keys($branches);
        sort($numbers);
        echo '  ', $function, ' ', json_encode($numbers), "\n";
    }
}

foreach (\turbocov\get_executable_branches([$file])[$file] as $function => $ranges) {
    echo $function, ': ', count($ranges), ' branches ', json_encode($ranges), "\n";
}

$executable = array_keys(\turbocov\get_executable_lines([$file])[$file]);
sort($executable);
echo 'executable lines ', json_encode($executable), "\n";

\turbocov\start();
either(true, false);
show('either(true, false)', \turbocov\stop_with_branches(), $file);

\turbocov\start();
either(false, false);
count_up(1);
show('either(false, false) and count_up(1)', \turbocov\stop_with_branches(), $file);

\turbocov\start();
count_up(5);
show('count_up(5)', \turbocov\stop_with_branches(), $file);

show('nothing ran', \turbocov\stop_with_branches(), $file);

\turbocov\start();
either(true, true);
echo 'stop() gives the lines only: ', json_encode(\turbocov\stop()[$file]), "\n";
?>
--EXPECT--
{main}: 1 branches [[28,28]]
either: 5 branches [[5,5],[6,6],[6,6],[7,7],[10,10]]
count_up: 7 branches [[15,17],[18,18],[18,18],[18,18],[17,18],[17,17],[21,21]]
never_called: 3 branches [[26,26],[26,26],[26,26]]
executable lines [5,6,7,10,15,17,18,21,26,28]
either(true, false)
  lines [5,7]
  either [0,2,3]
either(false, false) and count_up(1)
  lines [5,6,10,15,17,18,21]
  either [0,1,2,4]
  count_up [0,1,3,4,5,6]
count_up(5)
  lines [15,17,18,21]
  count_up [0,1,2,3,4,5,6]
nothing ran
  lines []
stop() gives the lines only: {"5":1,"7":1}

--TEST--
turbocov.branches does not change the lines: the same calls report the same lines without it
--EXTENSIONS--
turbocov
--INI--
turbocov.collect_paths={PWD}/fixtures
--FILE--
<?php
$file = __DIR__ . '/fixtures/branches.php';
require $file;

function show(string $label, array $result, string $file): void
{
    $lines = array_keys($result[$file] ?? []);
    sort($lines);
    echo $label, "\n  lines ", json_encode($lines), "\n";
}

$executable = array_keys(\turbocov\get_executable_lines([$file])[$file]);
sort($executable);
echo 'executable lines ', json_encode($executable), "\n";

\turbocov\start();
either(true, false);
show('either(true, false)', \turbocov\stop(), $file);

\turbocov\start();
either(false, false);
count_up(1);
show('either(false, false) and count_up(1)', \turbocov\stop(), $file);

\turbocov\start();
count_up(5);
show('count_up(5)', \turbocov\stop(), $file);
?>
--EXPECT--
executable lines [5,6,7,10,15,17,18,21,26,28]
either(true, false)
  lines [5,7]
either(false, false) and count_up(1)
  lines [5,6,10,15,17,18,21]
count_up(5)
  lines [15,17,18,21]

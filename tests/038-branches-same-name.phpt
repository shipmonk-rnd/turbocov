--TEST--
Functions of one file with the same name keep their own branches, and the later ones have a number after the name
--EXTENSIONS--
turbocov
--INI--
turbocov.collect_paths={PWD}
turbocov.branches=1
--FILE--
<?php
function run(string $code, mixed $x = null): mixed
{
    return eval($code);
}

$plain = 'return 1;';
$ternary = 'return $x ? 1 : 2;';
$coalesce = 'return $x ?? 3;';

// Each code that eval() compiles is the "{main}" of one file: the name of that file has the line of the eval().
\turbocov\start();
run($plain);
run($ternary, true);
run($plain);
$results = ['first collection' => \turbocov\stop_with_branches()];

\turbocov\start();
run($coalesce);
run($ternary, false);
$results['second collection'] = \turbocov\stop_with_branches();

$files = array_filter(array_keys($results['first collection']['branches']), static fn (string $name): bool => str_contains($name, "eval()'d code"));
$file = current($files);
echo count($files), ' file: ', basename($file), "\n";

foreach (\turbocov\get_executable_branches([$file])[$file] as $function => $ranges) {
    echo $function, ': ', count($ranges), " branches\n";
}

foreach ($results as $label => $result) {
    $functions = $result['branches'][$file];
    ksort($functions);

    foreach ($functions as $function => $branches) {
        ksort($branches);
        echo $label, ', ', $function, ': ', json_encode(array_keys($branches)), "\n";
    }
}
?>
--EXPECT--
1 file: 038-branches-same-name.php(4) : eval()'d code
{main}: 1 branches
{main}#2: 4 branches
{main}#3: 3 branches
first collection, {main}: [0]
first collection, {main}#2: [0,1,3]
second collection, {main}#2: [0,2,3]
second collection, {main}#3: [0,1,2]

--TEST--
Without turbocov.branches stop_with_branches() and get_executable_branches() throw an exception
--EXTENSIONS--
turbocov
--INI--
turbocov.collect_paths={PWD}/fixtures
--FILE--
<?php
$file = __DIR__ . '/fixtures/branches.php';
require $file;

\turbocov\start();
either(true, false);

foreach (['stop_with_branches' => [], 'get_executable_branches' => [[$file]]] as $function => $arguments) {
    try {
        ("turbocov\\$function")(...$arguments);
    } catch (\turbocov\CannotCollectException $e) {
        echo $function, '(): ', $e->getMessage(), "\n";
    }
}

echo 'the collection is still on: ', json_encode(\turbocov\get_status()['collecting']), "\n";
echo 'stop() gives the lines: ', json_encode(\turbocov\stop()[$file]), "\n";
?>
--EXPECT--
stop_with_branches(): turbocov cannot collect branches: turbocov.branches is 0
get_executable_branches(): turbocov cannot collect branches: turbocov.branches is 0
the collection is still on: true
stop() gives the lines: {"5":1,"7":1}

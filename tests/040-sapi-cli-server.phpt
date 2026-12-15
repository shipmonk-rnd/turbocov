--TEST--
In the built-in web server the extension does nothing and ensure_can_collect() and start() throw an exception
--EXTENSIONS--
turbocov
--FILE--
<?php
// The built-in web server is the only other SAPI that each PHP installation has. This test thus runs in each build.
$socket = stream_socket_server('tcp://127.0.0.1:0');
$address = stream_socket_get_name($socket, false);
fclose($socket);

// Without OPcache and without the SAPI check, turbocov puts probes into the code of the server.
$server = proc_open(
    [
        PHP_BINARY,
        '-n',
        '-d', 'extension_dir=' . ini_get('extension_dir'),
        '-d', 'extension=turbocov',
        '-d', 'opcache.enable=0',
        '-d', 'turbocov.collect_paths=' . __DIR__ . '/fixtures',
        '-S', $address,
        __DIR__ . '/fixtures/sapi-not-cli.php',
    ],
    [['file', '/dev/null', 'r'], ['file', '/dev/null', 'w'], ['file', '/dev/null', 'w']],
    $pipes,
);

for ($i = 0; $i < 200; $i++) {
    $connection = @stream_socket_client("tcp://$address", $code, $message, 1);

    if ($connection) {
        fclose($connection);
        break;
    }

    usleep(50_000);
}

echo file_get_contents("http://$address/");

proc_terminate($server);
proc_close($server);
?>
--EXPECT--
ensure_can_collect(): turbocov cannot collect coverage: the SAPI is cli-server. Only the CLI is supported
start(): turbocov cannot collect coverage: the SAPI is cli-server. Only the CLI is supported
[]
disabled_reason: "the SAPI is cli-server. Only the CLI is supported"
collecting: false
collected_files: 0
installed_probes: 0
fired_probes: 0
jump_table_files: 0
live_units: 0

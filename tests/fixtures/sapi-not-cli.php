<?php declare(strict_types=1);

foreach (['ensure_can_collect', 'start'] as $function) {
    try {
        ("turbocov\\$function")();
    } catch (\turbocov\CannotCollectException $e) {
        echo $function, '(): ', $e->getMessage(), "\n";
    }
}

require __DIR__ . '/functions.php';
second(2);

echo json_encode(\turbocov\stop()), "\n";

foreach (\turbocov\get_status() as $name => $value) {
    echo $name, ': ', json_encode($value), "\n";
}

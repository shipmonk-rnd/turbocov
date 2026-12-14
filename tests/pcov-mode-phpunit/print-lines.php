<?php declare(strict_types=1);

// Prints each statement line of a Clover report as "file:line count". The count is the number of tests that ran the line.

$lines = [];

foreach (simplexml_load_file($argv[1])->xpath('//file') as $file) {
    foreach ($file->xpath('line[@type="stmt"]') as $line) {
        $lines[] = sprintf('%s:%d %d', basename((string) $file['name']), (int) $line['num'], (int) $line['count']);
    }
}

sort($lines, SORT_NATURAL);
echo implode("\n", $lines), "\n";

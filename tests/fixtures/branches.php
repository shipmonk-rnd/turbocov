<?php

function either(bool $a, bool $b): string
{
    if ($a
        || $b) {
        return 'yes';
    }

    return 'no';
}

function count_up(int $to): int
{
    $sum = 0;

    for ($i = 0; $i < $to; $i++) {
        $sum += $i > 2 ? 2 : $i;
    }

    return $sum;
}

function never_called(?string $name): string
{
    return $name ?? 'nobody';
}

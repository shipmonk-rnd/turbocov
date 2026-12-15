<?php declare(strict_types=1);

namespace Fixture;

final class Calculator
{
    public function sign(int $value): string
    {
        if ($value > 0) {
            return 'plus';
        }

        if ($value < 0) {
            return 'minus';
        }

        return 'zero';
    }

    public function notCalled(): int
    {
        return 42;
    }
}

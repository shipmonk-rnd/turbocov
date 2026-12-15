<?php declare(strict_types=1);

namespace Fixture;

use PHPUnit\Framework\TestCase;

final class CalculatorTest extends TestCase
{
    public function testPlus(): void
    {
        self::assertSame('plus', (new Calculator())->sign(1));
    }

    public function testMinus(): void
    {
        self::assertSame('minus', (new Calculator())->sign(-1));
    }
}

<?php

function make_checker(): object
{
    return new class {
        public function check(array $values): array
        {
            return array_map(static fn (int $value): string => $value > 0 ? 'plus' : 'other', $values);
        }

        public function nested(): Closure
        {
            return static function (): Closure {
                return static fn (): int => 1;
            };
        }
    };
}

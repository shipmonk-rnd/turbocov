# Branch mode

With `turbocov.branches=1`, turbocov also records which branches ran. PHPUnit then gives
[branch coverage](https://docs.phpunit.de/en/13.5/code-coverage.html#software-metrics-for-code-coverage) with
`--branch-coverage`.

## Usage with PHPUnit

Set the driver in `phpunit.xml`, the same as for line coverage:

```xml
<coverage driver="ShipMonk\Turbocov\TurbocovDriver"/>
```

Start PHP with `turbocov.branches=1` and run PHPUnit with `--branch-coverage`:

```sh
php -d turbocov.collect_paths=src -d turbocov.branches=1 vendor/bin/phpunit --branch-coverage --coverage-html coverage
```

Requirements:

- PHPUnit 13.3 or later
- [`shipmonk/turbocov-phpunit`](https://github.com/shipmonk-rnd/turbocov-phpunit) 0.2.0 or later

Notes:

- PHP reads `turbocov.branches` only when it starts. Set it in `php.ini` or with `-d`. An `<ini>` element in
  `phpunit.xml` cannot set it.
- The [PCOV mode](pcov-mode.md) has no branch coverage.

## Usage without PHPUnit

A tool that calls turbocov directly uses two functions:

```php
\turbocov\start();
// ... run the code ...
$result = \turbocov\stop_with_branches();

$result['lines'];    // file => line => 1, as stop() gives
$result['branches']; // file => function => branch number => 1, for the branches that ran since start()

\turbocov\get_executable_branches($files); // file => function => [first line, last line] of each branch
```

- The number of a branch is its position in the list that `get_executable_branches()` gives for the function. The
  first branch has the number 0.
- A function has the name `Class::method`, the name of the function or of the closure, or `{main}` for the code of
  the file. When two functions of a file have the same name, the later one has `#2` after its name.
- While the setting is off, both functions throw `\turbocov\CannotCollectException`.
- turbocov knows the branches of a file after PHP compiled it.

## Comparison with Xdebug

- **About 350× faster.**
- **About 12× less memory.**
- **More precise.** In `$name ?? 'guest'`, turbocov tells if `'guest'` ran. Xdebug sees the whole expression as one
  branch. The same holds for `?:` and `?->`.

See the [full comparison](https://github.com/shipmonk-rnd/turbocov/pull/42#issuecomment-7522298610).

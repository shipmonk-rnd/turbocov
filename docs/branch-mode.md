# Branch mode

With `turbocov.branches=1`, turbocov also records which branches ran. PHPUnit then gives branch coverage with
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
- [`shipmonk/turbocov-phpunit`](https://github.com/shipmonk-rnd/turbocov-phpunit) later than 0.1.0

Notes:

- PHP reads `turbocov.branches` only when it starts. Set it in `php.ini` or with `-d`. An `<ini>` element in
  `phpunit.xml` cannot set it.
- Without the setting, PHPUnit runs no test and shows
  `turbocov cannot collect branches: turbocov.branches is 0. Start PHP with turbocov.branches=1.`
- In place of `--branch-coverage`, you can set `branchCoverage="true"` on the `<coverage>` element.
- Line coverage is the same with the setting and without it.

## What a branch is

A branch is a block of code that PHP enters at one point and runs to its end: the body of an `if`, each operand
of `||`, each arm of a `match`, the body of a loop. These are the basic blocks of the control flow graph that PHP
builds for each function. Code that cannot run is not a branch.

- An `if` without `else` has all its branches covered after a run where the condition is true.
- The right side of `??`, `?:` and `?->` is a branch of its own. Xdebug does not split these, so turbocov reports
  a few more branches than Xdebug does.

## What branch mode does not report

- Path coverage. With `--path-coverage`, PHPUnit runs no test and shows `turbocov X does not support path coverage`.
- Which exit of a branch the code took.
- The branches of a file that no test loaded. turbocov knows a file after PHP compiled it. PHPUnit reports the
  lines of such a file, and no branches.
- Branches in the [PCOV mode](pcov-mode.md). That build has no branch mode, so PHPUnit before 13.3 gets line
  coverage only.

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
- A probe fires one time between `start()` and `stop()`, so branch mode costs what line coverage costs.

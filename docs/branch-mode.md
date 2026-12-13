# Branch mode

With `turbocov.branches=1`, turbocov also records which branches ran. A branch is a block of code that PHP
enters at one point and runs to its end: the body of an `if`, each operand of `||`, each arm of a `match`,
the body of a loop. These are the basic blocks of the control flow graph that PHP builds for each function.
Code that cannot run is not a branch.

The setting is read when PHP starts, like `turbocov.collect_paths`. It is off by default, and line coverage is
the same with it and without it. While it is off, `stop_with_branches()` and `get_executable_branches()` throw
`\turbocov\CannotCollectException`.

```php
\turbocov\start();
// ... run the code ...
$result = \turbocov\stop_with_branches();

$result['lines'];    // file => line => 1, as stop() gives
$result['branches']; // file => function => branch number => 1, for the branches that ran since start()

\turbocov\get_executable_branches($files); // file => function => [first line, last line] of each branch
```

The number of a branch is its position in the list that `get_executable_branches()` gives for the function. The first
branch has the number 0.

A function has the name `Class::method`, the name of the function or of the closure, or `{main}` for the code
of the file. When two functions of a file have the same name, the later one has `#2` after its name.

The first probe of a block tells that the block ran. A block that has no probe for a line gets a probe of its
own. A probe fires one time between `start()` and `stop()`, so branch mode costs what line coverage costs.

## What branch mode does not report

- Which exit of a branch the code took, and which paths through a function ran.
- The branches of a file that PHP did not compile. turbocov knows a file after PHP compiled it, the same as for
  `get_executable_lines()`. `opcache_compile_file()` compiles a file and does not run it: after that call turbocov
  knows the branches of the functions and of the methods of the file.

# Contributing

Pull requests and issues are welcome.

Please note what this project is: a front end. It installs .NET by running
Microsoft's own `dotnet-install.sh`, lists what is available from Microsoft's
published release metadata, manages workloads through the `dotnet` CLI, and
selects the default SDK with a `global.json`. It can only do what those expose.
A request that would need behavior none of them offer cannot be implemented
here, however reasonable it is.

## Branching and Pull Requests

- All pull requests should target the `dev` branch, not `main`
- The `main` branch is reserved for stable, tested releases
- Pull requests submitted to `main` may be retargeted to `dev`

CI builds the native binary, the AppImage and the Flatpak, and runs two smoke
tests, on pull requests against `main` - that is, on the release PR rather than
on each contribution. Build and run your change locally before opening a PR
against `dev`. A push to `main` publishes a GitHub Release tagged with the
version in `src/version.json`, so only merge to `main` when that version is the
one you mean to ship.

## AI-Assisted Contributions

Contributions written with the help of AI tools are welcome, provided the
contributor has reviewed the output and takes responsibility for it. All code -
regardless of how it was produced - must comply with the conventions below.
AI-generated code that bypasses those conventions will be asked to be revised
before merging.

## Building

```bash
cd src
cmake -B build -DCMAKE_BUILD_TYPE=Debug -G Ninja
cmake --build build
./build/dotnet-manager
```

Qt 6.7 or newer is required - the app uses
`QStandardPaths::GenericStateLocation` (6.7) and `QStyleHints::colorScheme()`
(6.5). CMake checks the version, so an older Qt fails at configure time with a
message that says so.

There is no unit-test suite in this repository and none is expected. Verify a
change by building and running it against a real system. Please do not add a
test directory, a CTest target or a testing dependency without asking first.

## Design rules

These are the ones that are easy to break without noticing:

- **Never hardcode a workload, a table column, or a `dotnet` subcommand.** All
  three are read back out of the CLI at runtime, because they change with
  whichever SDK the user has installed.
- **Never reimplement .NET's SDK roll-forward rules.** Ask `dotnet --version`
  from the right working directory instead.
- **Never write outside the user's home directory** except into the .NET root
  through `Elevation::prepare()`. In particular the default SDK is
  `~/global.json` and nowhere else.
- **A version the package manager owns must never be deleted** by this app.
- **Every icon comes from [Bootstrap Icons](https://icons.getbootstrap.com).**
  If a new one is needed, say which Bootstrap icon it should be rather than
  drawing artwork.
- **Colors belong in `style_dark.qss` / `style_light.qss`; geometry belongs in
  `density_*.qss`.** Putting a padding value in a color sheet silently
  overrides the user's density setting. `style_light.qss` is generated from the
  dark sheet, so add a rule to the dark one.

## Code style

- **C++23**, strict conformance, `#pragma once` in every header
- **American English only** - in names, comments, commit messages and every
  user-visible string, including default and fallback text. `color` not
  `colour`, `canceled` not `cancelled`, `behavior` not `behaviour`.
- **No `.ui` files** - layouts are built in constructors
- **Brace style**: GNU/Allman - opening brace on its own line, lambdas
  included, even when the body is one statement
- **Prefer `const` and `constexpr`**: a local that is never reassigned is
  `const`; a file-scope constant is `constexpr`, including `const char*`
  literals (`constexpr const char* NAME = "…"`)
- **No magic numbers** - name them with `constexpr` in `UPPER_SNAKE_CASE`,
  declared above the function or class that uses them. String and boolean
  literals, enumerators, and a neutral `0` or a bare `+ 1` are exempt.
- **Explicit comparisons**: `if (ok == false)` rather than `if (!ok)`, and
  `if (ptr != nullptr)` rather than `if (ptr)`
- **No if-init syntax** - declare the variable on its own line before the `if`
- **No `do`/`while`** - use a `while` loop
- **All loop bodies use braces.** An `if`/`else` body may go on the same line
  without braces only when it is a bare `return;`, `return true;`/`false;`,
  `break;` or `continue;`
- **`switch`**: `case` labels indented inside the block, body on the next line
- **`auto`**: avoid it for simple types; fine where the type is verbose or
  template-deduced
- **Logging**: use the `DBG_*` macros, never `qDebug()`

## Commit messages

Write what changed and why, in the imperative. If a change exists because of a
non-obvious constraint - a Qt quirk, a packaging limitation, something the
`dotnet` CLI does - say so in the body. That reasoning is the part that is
expensive to rediscover.

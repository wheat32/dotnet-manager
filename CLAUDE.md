# CLAUDE.md

Read [AGENTS.md](AGENTS.md) first and follow it in full. It is the single
source of truth for this repository: architecture, the privilege and sandbox
model, the two-axis styling system, how icons work, and the code style every
change is expected to match.

Nothing in this file overrides AGENTS.md. If the two ever disagree, AGENTS.md
wins and this file should be corrected.

## Quick orientation

dotnet-manager is a Qt6/C++23 GUI that manages .NET on Linux: installing and
removing SDKs and runtimes in `/usr/share/dotnet`, choosing the default SDK,
and managing SDK workloads.

It implements none of that itself. It drives `dotnet-install.sh`, the `dotnet`
CLI, Microsoft's published release metadata and a `global.json`, and shows what
they said.

```bash
cmake -B cmake-build-debug -DCMAKE_BUILD_TYPE=Debug -G Ninja   # from src/
cmake --build cmake-build-debug
./cmake-build-debug/dotnet-manager
```

## Non-negotiables

- **American English everywhere.** Names, comments, commit messages, docs, and
  every user-visible string - including default and fallback text. `color` not
  `colour`, `canceled` not `cancelled`, `behavior` not `behaviour`, `catalog`
  not `catalogue`. No exceptions, including for text quoted from elsewhere.
- **Never draw an icon.** Every icon comes from
  [Bootstrap Icons](https://icons.getbootstrap.com). If a new one is needed,
  say which Bootstrap icon it should be and ask for it rather than inventing
  artwork. The sole exception is `assets/app-icon.svg`, the .NET tile, which is
  full-color and bypasses `ICON_VARIANTS`.
- **Never hardcode a workload, a column name, or a `dotnet` subcommand.** All
  three are read back out of the CLI at runtime, because they change with
  whichever SDK the user has installed.
- **Never reimplement .NET's SDK roll-forward rules.** Ask `dotnet --version`
  from the right working directory instead.
- **The default SDK is `~/global.json` and nowhere else.** Never write a
  `global.json` to the filesystem root, and do not add a machine-wide default:
  resolution walks up from the working directory, so a file under `/usr` or
  `/etc` is never read and the control would silently do nothing.

## Easy things to get wrong here

- **Padding does not belong in `style_dark.qss` / `style_light.qss`.** Those
  are color-only; geometry lives in `density_*.qss` plus `DensityMetrics` in
  `uiDensity.cpp`. The two halves must be changed together. The two color
  sheets also mirror each other rule for rule - add a rule to one and it must
  go in the other.
- **`setIcon(QIcon(":/assets/foo.svg"))` renders nothing.** The icons are
  `currentColor` SVGs; go through `IconUtils` or `SvgIconButton`. A stylesheet
  `url()` cannot use that path at all - add a color-locked copy to
  `ICON_VARIANTS` in `CMakeLists.txt`.
- **Every `QProcess` needs `CommandRunner::childEnvironment()`.** Inside an
  AppImage, a child that inherits the bundled `LD_LIBRARY_PATH` fails with a
  glibc version error even though the host binary is fine on its own.
- **Every system command goes through `Elevation::prepare()`.** It is the only
  place that knows about pkexec and about `flatpak-spawn --host`. A raw call to
  `pacman` or `dotnet` works on a native build and silently does the wrong
  thing inside a Flatpak.
- **A version the package manager owns must never be deleted _or written
  over_.** Removal hands it to the package manager; installation refuses it,
  because `dotnet-install.sh` would rewrite files the package owns.
  `InstallRunner` refuses independently of the UI guard, and
  `isRemovableVersionDir()` refuses any path that is not a version directory
  directly under `sdk/` or `shared/<framework>/`. Do not relax either.
- **Every package-manager command must be non-interactive.** `pacman -Rns`
  without `--noconfirm` waits forever on a prompt nothing can answer. No child
  gets a stdin either, so an unexpected prompt fails fast.
- **Progress and Cancel live outside the console** (`OperationStatus`). The
  console is off by default, so anything an operation needs to stay
  controllable cannot live there.
- **A word-wrapped `QLabel` reports a single-line sizeHint,** so its dialog
  comes out too short. Use `fitWrappedLabel()`, not a hand-tuned minimum
  height, and never `QLayout::SetMinimumSize`.
- **Only `reconcileDefaultSdk()` decides the default after a change,** and it
  returns a note instead of showing its own toast.
- **pkexec exit code 126 is a canceled prompt, not a failure.** Report it as a
  cancelation; a scary error dialog for "the user pressed Escape" is wrong.
- **A channel's `releases.json` is about a megabyte.** Fetch it when the user
  expands that channel, never eagerly for all of them. Parse the plural `sdks`
  array with the singular `sdk` as the fallback, or older channels come out
  empty.
- **Daily builds cannot be enumerated.** They have no published version number,
  so they are one synthetic row per channel installed with `--quality daily`.
- **`global.json` allows comments; `QJsonDocument` does not.** A file that fails
  to parse is left alone and the user is told, never overwritten. `pin()` merges
  into the existing file so an `msbuild-sdks` or `test` block survives.
- **`DefaultSdk` never calls `Elevation`.** It writes one file inside the user's
  own home directory; a failure there is worth reporting, not escalating.
- **A generic `density_*.qss` rule reaches inside composite widgets.** The
  `QPushButton` min-height once broke `NumberSpinner` by making its arrow
  buttons taller than the whole spinner. Reset every inherited geometry value
  for a new composite explicitly.
- **Custom-painted colors must match the stylesheets.** `ThemeManager`'s accent
  and the `toggleSwitch.cpp` track colors are the same palette values as
  `style_*.qss`; change them together.
- **The accent is two values per theme.** A tint that contrasts with the window
  and a fill that contrasts with a white label; one purple cannot do both
  accessibly on the dark theme. `accentColor()` returns the tint.
- **`style_light.qss` is generated from `style_dark.qss`,** so never hand-edit
  it - add the rule to the dark sheet and regenerate.
- **The output pane has two settings:** whether it exists (Advanced, off by
  default) and whether it is open (the toolbar button). Do not force it open
  during an operation - that turns the first switch into "always show".
- **`QToolBar::addWidget` returns the `QAction` that owns visibility.** Hiding
  the widget alone leaves the toolbar slot occupied.
- **Prefer `const` and `constexpr`.** Locals that are never reassigned, all
  file-scope constants (`constexpr const char*`, `constexpr QColor`), and
  render-only member helpers.
- **There is no test suite and none is wanted.** Verify by building and running
  against the real system. CI's two smoke tests must keep asserting - never
  paper over one with `|| true`.

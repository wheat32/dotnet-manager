# AGENTS.md — dotnet-manager

## Architecture Overview

This is a **Qt6/C++23 desktop GUI** (Linux) that manages the machine's .NET
installation: which SDKs and runtimes are installed, which SDK is the default,
and which SDK workloads are present.

It performs no .NET logic of its own. Installs go through Microsoft's
`dotnet-install.sh`, the catalog of installable versions comes from Microsoft's
published release metadata, workloads are driven through `dotnet workload`, and
the default SDK is a `global.json` file. Every one of those is a moving target
on Microsoft's schedule, so the app's job is to **drive them and show what they
said** — not to reimplement or predict them.

```
MainWindow
  ├── panels/InstalledPanel   ─ what is on disk, who owns it, which is default
  ├── panels/AvailablePanel   ─ ReleaseCatalog's channels + releases, filtered
  ├── panels/WorkloadsPanel   ─ tables and buttons built from `dotnet workload`
  ├── widgets/OperationLog    ─ streamed output of the running child process
  │                             (hidden until an operation needs it)
  ├── InstallRunner   ─── CommandRunner ─── dotnet-install.sh / rm
  └── WorkloadManager ─── CommandRunner ─── dotnet workload <verb>
```

**Key data flows:**
- `AvailablePanel::installRequested(InstallRequest)` → `MainWindow` confirms →
  `InstallRunner::install()` → `CommandRunner::outputLine` → `OperationLog`
- `ReleaseCatalog::fetchIndex()` → `indexReady(QList<ReleaseChannel>)` →
  `AvailablePanel::rebuildTree()`; expanding a channel triggers
  `fetchChannel()` → `channelReady()` → `populateChannel()`
- `InstalledCatalog::scan()` → disk enumeration + one
  `PackageManager::ownersOfPaths()` query → `InstalledPanel::rebuildTree()`
- `InstalledPanel::setDefaultRequested` → `SetDefaultDialog` → `DefaultSdk::pin()`
  → `~/global.json`

## The Install Root

The default is **`/usr/share/dotnet`**, and it should stay the default. That is
where Microsoft's own `.deb` and `.rpm` packages put .NET, where Arch's
`dotnet-sdk` package puts it, and what the host resolver is built with;
anywhere else and the `dotnet` on `PATH` cannot see what this app installed
unless the user also sets `DOTNET_ROOT` to match.

`DotnetPaths::installRoot()` resolves in this order:

1. `AppConfig::installRoot()` — an explicit choice made in Settings
2. `DOTNET_ROOT` — the environment variable the whole toolchain honors
3. `DotnetPaths::defaultInstallRoot()`

An explicit setting beats the environment because the user made that choice in
this app, about this app. The setting stores **empty for "default"** rather than
resolving it at the time it is set, so clearing it genuinely restores the
default instead of freezing whatever the default was that day.

The settings row states the consequence rather than just accepting a path:
`SettingsDialog::refreshInstallRootStatus()` reports what is in effect, whether
it exists yet, and whether writing there needs pkexec. Changing it changes what
every view is *about*, so `MainWindow::openSettings()` re-applies settings and
refreshes both catalogs afterwards.

## Privileges and the Sandbox

Two boundaries stand between the app and the commands it runs. Both are crossed
in **one place**, `Elevation::prepare()`, so no caller has to think about
either. It returns `flatpak-spawn --host pkexec env NAME=VALUE program args`
with each layer applied only if it is needed.

1. **Privilege.** `/usr/share/dotnet` is not user-writable. The app re-invokes
   the command through **pkexec** so polkit owns the authentication prompt. The
   app must never read, store or pass a password itself, and never needs to run
   as root. A user who dismisses the polkit dialog gets exit code 126, which is
   reported as a cancelation rather than a failure.

2. **The Flatpak sandbox.** Inside a Flatpak, `/usr/share/dotnet` is the
   *runtime's*, the host's package manager does not exist, and neither does
   pkexec. Every command is therefore about the host and is handed to
   `flatpak-spawn --host`. `Elevation::insideFlatpak()` is the check;
   `PackageManager::programExists()` and `DotnetPaths::resolveDotnetExecutable()`
   are the two places that additionally cannot trust the sandbox's own
   filesystem or `PATH`.

**Child processes must not inherit the AppImage's `LD_LIBRARY_PATH`.** Inside an
AppImage this process runs against bundled Qt and its dependencies; handing that
library path to a host binary is how an AppImage produces
``version `GLIBC_2.xx' not found`` from a program that works fine on its own.
`CommandRunner::childEnvironment()` strips anything under `$APPDIR`, and every
`QProcess` in the codebase must be given it.

## Package-Manager-Owned Versions Are Read-Only

A version installed by the distribution must never be deleted by this app.
Removing its files would leave the package database describing files that are
gone, and the next system upgrade would put them back.

`PackageManager::detect()` probes in a fixed order, and **the first hit ends the
search**: on Arch an AUR helper wraps pacman and answers every pacman query, so
finding `yay` means `paru` and `pacman` are not consulted. The order is
`yay, paru, pacman, apt, dnf, zypper, apk, xbps, emerge`.

The tool a user installs things with is not always the tool that can answer
"which package owns this path?" — `apt` cannot, `dpkg-query` can; `dnf` and
`zypper` defer to `rpm`. Each probe entry therefore carries both programs.
`ownersOfPaths()` batches the whole question into one child process wherever the
tool supports multiple paths (pacman, dpkg-query) and falls back to one call per
path where it does not.

`InstalledComponent::isPackageManaged()` is what disables Remove in the UI, and
`InstallRunner::remove()` refuses again on its own — the UI guard is a courtesy,
not the safety net.

## Removal Guards

`InstallRunner::remove()` runs `rm -rf` as root, so `isRemovableVersionDir()`
refuses anything that is not:

- inside `DotnetPaths::installRoot()`,
- a real directory and not a symlink,
- named as a parseable version, **and**
- a direct child of `sdk/` or of `shared/<framework>/`.

That is the entire set of paths a side-by-side .NET layout allows to be deleted.
`host/`, `packs/`, `metadata/` and the root itself are all refused. Do not relax
these; if a new removable shape appears, add it to the predicate explicitly.

## The Default SDK Is a global.json

.NET offers exactly one mechanism for choosing an SDK version: a `global.json`.
The muxer starts at the current working directory and searches **up through
ancestor directories** until it finds one.

This app writes exactly one file: **`~/global.json`**. It applies to everything
under the user's home directory, needs no administrator rights, and is undone by
deleting a file the user owns. A project's own `global.json` beats it, which is
the point — the user's default must not override a repository's pinned SDK.

**There is deliberately no machine-wide option, and adding one is not a todo.**
Because resolution walks up from the *working directory* and not from
`DOTNET_ROOT`, a `global.json` placed under `/usr`, `/etc` or the .NET root is
never read at all — it would be a setting that silently does nothing. The only
path that genuinely reaches every user is `/global.json`, and this app does not
write to the filesystem root. A real machine-wide default would need a separate
install root per version plus a `PATH` or symlink switch, which is a different
design from the shared `/usr/share/dotnet` layout every distribution ships; do
not bolt it onto this one.

`DefaultSdk::pin()` **merges** into an existing file rather than replacing it, so
a hand-written `msbuild-sdks` or `test` block survives, and refuses outright when
the file will not parse rather than overwriting someone's work. (`global.json`
officially permits comments; `QJsonDocument` rejects them. That is the usual
cause and the message says so.)

`DefaultSdk` does not go through `Elevation` and must not start: the one file it
touches is inside the user's own home directory. A write that fails there is a
real problem to report — most likely a root-owned `global.json` left behind by
running something as root — not a reason to ask for privileges.

**Never reimplement the roll-forward rules.** To learn which SDK is actually
default, `InstalledCatalog::resolveDefaultSdk()` runs `dotnet --version` with the
working directory set to `$HOME` and reports what the muxer said. Those rules
change between releases; asking is always correct and predicting never is.

Reference: <https://learn.microsoft.com/dotnet/core/tools/global-json>

## Release Metadata

`ReleaseCatalog` reads Microsoft's published feed:

- Index: `https://builds.dotnet.microsoft.com/dotnet/release-metadata/releases-index.json`
  — one entry per channel, carrying `support-phase`
  (`preview`/`go-live`/`active`/`maintenance`/`eol`), `release-type`
  (`lts`/`sts`) and `eol-date`. This is what answers "is this LTS?" and "is
  this out of support?"; none of it is hardcoded.
- Per channel: `.../release-metadata/<channel>/releases.json` — fetched only
  when the user expands that channel, because each is roughly a megabyte.

Both are cached under `~/.cache/dotnet-manager` for
`AppConfig::catalogCacheHours()`. On a failed request a **stale** cache is
served in preference to nothing, so the app still works offline; only when
there is no cache at all does `fetchFailed()` fire.

Each release entry lists `sdks` (several, one per feature band) alongside a
singular `sdk` that repeats the newest of them. Parse `sdks` and fall back to
`sdk`, or older channels come out empty.

**Daily builds have no version number to list.** They are whatever the feed
holds right now, so they appear as a single synthetic row per channel that
installs with `--channel <key> --quality daily`. Do not try to enumerate them.

## Workloads: Discover, Do Not Declare

`WorkloadsPanel` hardcodes no workload IDs, no column names and no verb list,
because all three change with the SDK the user happens to have installed:

- **Columns** come from the header row `dotnet workload list` / `search`
  printed. `WorkloadManager::parseTable()` finds the rule of dashes, takes the
  line above it as the header, and slices every row at the header's own column
  offsets — which is what keeps a description containing spaces in one piece. A
  column added by a future SDK appears in the UI on its own.
- **Verbs** come from parsing the `Commands:` block of
  `dotnet workload --help`.
- **Rows** are whatever the CLI listed.

The single structural assumption is that **column 0 is the workload ID**, which
holds for both `list` and `search` and is what every verb takes as its argument.

`verbIsReadOnly()` is deliberately a small allow-list: anything the app has not
heard of is assumed to write, so it is elevated and confirmed. That is the safe
direction to be wrong in. `verbNeedsUnsupportedArgument()` hides the verbs whose
argument the app cannot supply (`restore` wants a project, `config` a key);
offering a button that always fails is worse than offering none.

## The Output Pane

The pane is governed by two separate settings, and conflating them is the
mistake to avoid:

- `AppConfig::outputPaneEnabled()` — **whether the pane exists at all**. This is
  the Advanced setting, off by default. When it is off there is no pane under
  any circumstance, and its toolbar button is hidden rather than left sitting
  there doing nothing.
- `AppConfig::outputPaneOpen()` — whether it is open right now, remembered
  across sessions. Only consulted when the pane is enabled; this is what the
  toolbar's terminal button toggles.

**`beginOperation()` does not force the pane open.** An earlier version did, on
the reasoning that a long root operation deserves to be watched — but that turns
the Advanced switch into "always show", which is not what it says. The log is
recorded either way, so enabling the pane mid-operation shows everything that
has already happened.

Two mechanical traps:

- `MainWindow::applySettings()` runs *after* `restoreState()` on the splitter,
  or the saved sizes bring the pane back regardless of the setting.
- `QToolBar::addWidget` wraps the widget in a `QAction`, and **the action owns
  visibility on a toolbar**. Hiding the widget alone leaves the slot occupied,
  which is why `m_outputAction` is kept.

## Two-Axis Styling

The application stylesheet is assembled at runtime from two halves:

- `style_dark.qss` / `style_light.qss` — **color only**
- `density_compact.qss` / `density_default.qss` / `density_comfortable.qss` —
  **geometry only** (padding, spacing, minimum heights)

`ThemeManager::rebuild()` concatenates them, density last. Keeping the axes
separate means three densities cost three files rather than six. **Never put a
padding value in a color sheet** — it would silently override the user's density
choice.

The two color sheets mirror each other rule for rule; a rule added to one must be
added to the other, or that widget goes unstyled in the other theme.

Layout contents margins and table row heights cannot be expressed in a Qt
stylesheet, so their per-density values live in `uiDensity.cpp` as
`DensityMetrics`. Those numbers and the `density_*.qss` files are two halves of
one setting and must be changed together.

**A generic rule in the density sheet reaches inside composite widgets.**
`NumberSpinner` is a `QLineEdit` and two `QPushButton`s in a fixed-height frame;
the sheet's `QPushButton { min-height: … }` applied to arrow buttons that are
half a spinner tall, which pushed the lower arrow out of view entirely. Every
inherited geometry value is therefore reset explicitly under
`#numberSpinnerDisplay` / `#numberSpinnerBtnUp` / `#numberSpinnerBtnDown`. Any
new composite widget needs the same treatment.

**Custom-painted widgets cannot read the stylesheet back.** `ThemeManager`'s
icon and accent colors, and the track and knob colors in `toggleSwitch.cpp`,
are stated in C++ and *must* be the same values `style_dark.qss` and
`style_light.qss` are written against — otherwise a toggle switch ends up a
different color from the button next to it.

**The accent is the .NET brand purple, and it is two values per theme, not
one.** An accent has two jobs that pull in opposite directions: as a tint
(tab underline, focus ring, links, icons) it must contrast with the *window*,
and as a fill under a white button label it must contrast with *white*. On the
dark theme no single purple clears 4.5:1 for both, so there is an accent tint
(`#9a82f5`) and an accent fill (`#7c5cf0`). The light theme can use `#512bd4`
for both. `ThemeManager::accentColor()` returns the **tint**, because every C++
caller is tinting something.

`style_light.qss` is generated from `style_dark.qss` by substituting the
palette, so the two stay identical rule for rule. The substitution runs in two
passes through a placeholder, because a light value can equal a later dark key
— `#6742de` is both the dark theme's pressed fill and the light theme's hover
fill, and a single pass would rewrite it twice.

## Icons

Icons are [Bootstrap Icons](https://icons.getbootstrap.com) (MIT), drawn with
`fill="currentColor"`. **Every icon in this app comes from that set** — do not
draw a new one; ask for the Bootstrap icon name instead. Qt's SVG renderer does
not resolve `currentColor`, so:

- **In C++**, load icons via `IconUtils::themedIcon()` (or the `SvgIconButton`
  widget, which re-tints itself on `ThemeManager::themeChanged`). Never
  `setIcon(QIcon(":/assets/foo.svg"))` directly — the icon comes out blank.
- **In a stylesheet**, `url()` cannot go through that path. CMake generates
  color-locked copies into `:/generated/` at configure time from the entries in
  the `ICON_VARIANTS` list. Add to that list rather than checking in a
  hand-edited copy, so variants cannot drift when an icon is replaced.
- **The app icon is the one exception.** `assets/app-icon.svg` is the .NET tile
  in the platform's purple (`#512BD4`) **with a gear badge**, so it reads as
  "manages .NET" rather than as the .NET logo itself — a bare .NET tile would
  be indistinguishable from Microsoft's own mark. The badge is Bootstrap's
  `gear-fill`, so even the drawn part comes from the same icon set as
  everything else. It is full color, so it does **not** go through
  `ICON_VARIANTS`; CMake copies it to the app-id name at install time. The
  wordmark is plain geometry rather than `<text>` so it does not depend on a
  font being present on the machine that renders it. (It borrows Microsoft's
  .NET branding; if the project is ever distributed somewhere that objects,
  this is the file to change.)

Credits for the icon set belong in the About dialog and must stay there.

## Build & Run

```bash
# Configure (from src/)
cmake -B cmake-build-debug -DCMAKE_BUILD_TYPE=Debug -G Ninja
# Build
cmake --build cmake-build-debug
# Run
./cmake-build-debug/dotnet-manager
```

## Packaging

`./build-appimage.sh` produces `dist/dotnet-manager-<version>-<arch>.AppImage`.
It builds Release, installs into an AppDir, and bundles Qt via linuxdeploy plus
plugins linuxdeploy misses: wayland (otherwise a Wayland session falls back or
fails), offscreen (so the result can be smoke tested headlessly), and a stub
`libjxrglue` to stop the Qt plugin from choking on KDE's JPEG XL imageformat.
It also checks that a Qt **TLS** plugin was bundled — without it every HTTPS
request fails and the Available tab is silently empty.

`appimage/AppRun` sets `QT_PLUGIN_PATH` before exec'ing the binary. linuxdeploy
writes its own AppRun, so the script copies ours back over it afterwards.

`./build-flatpak.sh` produces `dist/io.github.wheat32.DotnetManager.flatpak`.
The Flatpak works only because of `--talk-name=org.freedesktop.Flatpak`: every
operation is a host operation reached through `flatpak-spawn --host`. Removing
that permission leaves an app that starts and can do nothing.

The install step lays out `share/dotnet-manager/dotnet-install.sh`.
`InstallRunner::installScriptPath()` prefers that copy precisely because it sits
on a path the user cannot write to, which matters when the script is about to be
handed to root; the embedded copy in `:/scripts/` is a fallback that gets
written into the app's data directory.

Because that fallback **writes to disk**, it is split from the pure lookup:
`bundledScriptPath()` only looks, `installScriptPath()` looks and then extracts.
Diagnostics and anything else that merely wants to report the state must call
the former — a startup banner that silently extracts a script is a side effect
in the wrong place.

## Key Files

| File | Purpose |
|---|---|
| `core/dotnetPaths.h/cpp` | The install root, the architecture to request, framework names |
| `core/dotnetVersion.h/cpp` | Semver-correct parsing and ordering, including pre-releases |
| `core/installedCatalog.h/cpp` | Disk enumeration + package ownership; resolves the default SDK |
| `core/packageManager.h/cpp` | Which package manager, and which package owns a path |
| `core/releaseCatalog.h/cpp` | Microsoft's release metadata, fetched and cached |
| `core/defaultSdk.h/cpp` | Reading and writing `~/global.json` |
| `core/installRunner.h/cpp` | Runs `dotnet-install.sh`; guarded removal |
| `core/workloadManager.h/cpp` | Drives `dotnet workload` and parses its tables |
| `core/commandRunner.h/cpp` | `QProcess` wrapper: line-streamed output, scrubbed environment |
| `core/elevation.h/cpp` | pkexec and `flatpak-spawn --host` wrapping, in one place |
| `panels/*.h/cpp` | The three tabs |
| `widgets/operationLog.h` | The streamed output pane (see The Output Pane) |
| `appConfig.h/cpp` | App preferences → `~/.config/dotnet-manager/app.json` |
| `themeManager.h/cpp`, `uiDensity.h/cpp` | Theme + density; assembles the stylesheet |
| `iconUtils.h/cpp` | Tints `currentColor` SVGs for the active theme |
| `main.cpp` | Argument parsing, translator, startup diagnostics, theme application |
| `build-appimage.sh`, `appimage/AppRun` | The shippable package |

## Conventions

- **C++23**, strict conformance (`-extensions OFF`), `#pragma once` everywhere
- **`const` and `constexpr` by default.** A local that is never reassigned is
  `const`. A file-scope constant is `constexpr` — including `const char*`
  literals (write `constexpr const char* NAME = "…"`) and Qt value types with
  constexpr constructors such as `QColor` and `QSize`. `const` on a by-value
  parameter belongs on the definition (`void f(const bool value)`), not the
  declaration.
- **`const` member functions**: a helper that only renders current state into
  widgets that already exist is `const` — `rebuildTree()`, `updateButtons()`,
  `refreshIcons()`, `fillTable()`, `applyDensity()`. Anything that starts work,
  writes a setting, emits a request, or changes what the object holds is not.
- **No `.ui` files** — all layouts built programmatically in constructors
- **Singletons** via `static T& instance()`: `AppConfig`, `ThemeManager`, `FileLogger`
- **Logging**: use `DBG_APP(msg)`, `DBG_SETTINGS(msg)`, `DBG_NET(msg)`,
  `DBG_PKG(msg)`, `DBG_INSTALL(msg)`, `DBG_WORKLOAD(msg)`, `DBG_PROC(msg)`
  (stdout, tagged+timestamped, mirrored to a rotating file when enabled). Never
  use `qDebug()`.
- **Startup diagnostics**: `logStartupDiagnostics()` in `main.cpp` prints the
  block between `=== .NET Manager starting ===` and its closing rule. It carries
  everything a bug report needs and cannot be guessed from a screenshot — the
  package type, the install root, the resolved `dotnet`, the package manager,
  whether pkexec is usable. Add a line here when a new fact starts deciding how
  the app behaves; keep the labels column-aligned. **Nothing in this block may
  have a side effect** — see the note about `bundledScriptPath()` above.
- **Never log a password or a polkit interaction.**
- **Never write outside the user's home directory except through
  `Elevation::prepare()` into the .NET root.** Those are the only two places
  this app is allowed to modify.
- **Versioning**: single source of truth is `src/version.json` (keys:
  `app_version`, `prerelease`); read at runtime via embedded resource
  `:/version.json`, exposed by `AppVersion`
- **Theming**: never hardcode a color in a widget. Colors belong in
  `style_*.qss`; if a custom-painted widget needs one, take it from
  `ThemeManager` so it follows the theme.
- **Translations**: Qt Linguist, source file `i18n/dotnet-manager_en.ts`; UI
  strings use `tr()` or `QCoreApplication::translate()`
- **Language: American English only.** This applies to *everything* — variable
  and function names, comments, commit messages, documentation, and every
  user-visible string including default and fallback text. Use `color` not
  `colour`, `canceled` not `cancelled`, `initialize` not `initialise`,
  `behavior` not `behaviour`, `license` not `licence`, `catalog` not
  `catalogue`. There is no exception for text quoted from another project.

### Code Style

- **No if-init syntax**: do not use `if (init; condition)` — declare the variable
  on a separate line before the `if`:
  ```cpp
  // OK
  QHBoxLayout* hl = qobject_cast<QHBoxLayout*>(layout());
  if (hl != nullptr) { ... }

  // Not OK
  if (auto* hl = qobject_cast<QHBoxLayout*>(layout()); hl != nullptr) { ... }
  ```
- **Constant placement**: declare `constexpr` constants above the function or
  class that uses them, not inside function bodies. For `.cpp` files use an
  anonymous namespace; for class-scope constants use `static constexpr` members.
  For header-only free functions where an anonymous namespace is inappropriate
  (Clang-Tidy warns), use a named inner namespace (e.g. `namespace Detail`) or
  promote them to class-scope `static constexpr` members if a class is nearby.
- **Magic numbers**: never use numeric literals inline — define named constants
  using `constexpr` (or `static constexpr` at class scope) with
  `UPPER_SNAKE_CASE` names:
  ```cpp
  // OK
  constexpr int TOOLBAR_ICON_PIXELS = 18;
  toolbar->setIconSize({TOOLBAR_ICON_PIXELS, TOOLBAR_ICON_PIXELS});

  // Not OK
  toolbar->setIconSize({18, 18});
  ```
  String and boolean literals are exempt. Enumerators (which already have names)
  are also exempt. The literal `0` is also generally exempt when used as a
  neutral zero (e.g. empty margins, start indices, zero spacing) — only name it
  when `0` carries domain-specific meaning (e.g. "feature disabled" sentinel). A
  `1` used as a bare step or single-element offset in the middle of parsing
  (`cursor + 1`, `++i`) is likewise exempt; name it when it stands for a
  quantity (a field count, a width, a limit).
- **Brace style**: GNU/Allman — opening brace on its own line for functions,
  classes, and control structures
- **`auto`**: avoid for simple/obvious types; use explicit types (e.g.
  `int count = 0;`, `QString name = ...`). `auto` is acceptable where the type is
  verbose or deduced from a template (e.g. range-for over complex containers,
  structured bindings, container iterators)
- **Loop bodies**: ALL loops (`for`, `while`) must use curly braces — no
  single-line unbraced loops, no exceptions
- **No `do`/`while` loops**: use a `while` loop instead
- **`switch` case bodies**: `case` labels are indented one level inside the
  `switch` block; the body always starts on the next line after the label:
  ```cpp
  // OK
  switch (kind)
  {
      case ComponentKind::Sdk:
          handleSdk();
          break;

      case ComponentKind::Runtime:
          handleRuntime();
          break;

      default:
          break;
  }

  // Not OK
  case ComponentKind::Sdk: handleSdk(); break;
  ```
- **Boolean negation**: use `== false` instead of `!` in conditions —
  `if (ok == false)` not `if (!ok)`. Likewise prefer `== true` when it improves
  clarity over a bare identifier.
- **Pointer null checks**: always use `== nullptr` or `!= nullptr` explicitly —
  never rely on implicit pointer-to-bool conversion (`if (ptr)` or `if (!ptr)`).
- **Condition bodies**: `if`/`else` bodies must use curly braces **unless** the
  body is a bare `return;` (void), `return true;`/`return false;` (boolean),
  `break;`, or `continue;`, in which case the body may appear on the same line as
  the condition without braces. Everything else — including assignments, function
  calls, and any other return expression — must use curly braces:
  ```cpp
  // OK — bare void/boolean return, break, or continue, same line
  if (ok == false) return;
  if (m_value == value) return;
  if (found == false) return false;
  if (done) break;
  if (skip) continue;

  // Not OK — must use braces
  if (x) doSomething();                  // function call
  if (x) return m_value;                 // non-boolean return expression
  ```

## Testing

There is no unit-test suite in this repository, and none is expected. Do not add
`src/tests/`, a CTest target, or a testing dependency unless asked for one.

Verify changes by building and running against the real system:

```bash
cmake --build cmake-build-debug && ./cmake-build-debug/dotnet-manager
```

CI runs two things that stand in for a test suite, and both assert rather than
being swallowed by `|| true`:

- `--version` must exit 0 and print exactly what `src/version.json` says.
- Starting the GUI under `QT_QPA_PLATFORM=offscreen` must survive being killed
  by a timeout (exit code 124). Any other exit code means it died early, which
  is what catches a broken `.qss` selector or a missing resource path.

The app can be driven headlessly for a visual check by grabbing the window with
`QWidget::grab()` under the offscreen platform. Do not leave such a hook in
`main.cpp`.

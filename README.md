# .NET Manager

A Qt6 GUI for managing .NET on any Linux distribution — install and remove SDKs
and runtimes, choose which SDK is the default, and manage SDK workloads.

> **Disclaimer:** This project is an independent community effort and is in no
> way affiliated with, endorsed by, or associated with Microsoft. ".NET" and the
> .NET logo are trademarks of Microsoft Corporation.

---

## What it actually does

.NET Manager implements none of .NET's logic itself. It drives the tools
Microsoft already ships and shows you what they said:

| Task | What it drives |
|---|---|
| Installing an SDK or runtime | Microsoft's own [`dotnet-install.sh`](https://learn.microsoft.com/dotnet/core/tools/dotnet-install-script) |
| Listing what is available | Microsoft's published [.NET release metadata](https://github.com/dotnet/core/tree/main/release-notes) |
| Choosing the default SDK | A [`global.json`](https://learn.microsoft.com/dotnet/core/tools/global-json) file |
| Workloads | The `dotnet workload` command |

That is deliberate. Support dates, feature bands, roll-forward rules and the
workload catalog all change on Microsoft's schedule — anything reimplemented
here would quietly go stale.

---

## Features

### Installed versions
- Lists every SDK and shared runtime in your .NET root, grouped by kind
- **Detects which versions your package manager installed** and shows them
  read-only — removing their files here would leave your package database
  describing files that are gone. The owning package is named on the row.
- The default SDK is marked in bold with a star, and it is determined by asking
  `dotnet` rather than by guessing at the roll-forward rules
- Remove any version this app installed, with guards that refuse anything that
  is not a version directory inside the .NET root

### Available versions
- Channels with their real support state: **LTS or STS**, active, maintenance,
  preview, or out of support, with end-of-life dates
- Expand a channel to see every SDK and runtime it has shipped, newest first,
  with release dates and security-fix markers
- Checkboxes for **pre-releases**, **daily builds** and **out-of-support
  channels** — general availability releases are always shown
- Release metadata is cached on disk, so the app opens instantly and keeps
  working offline

### Workloads
- Installed and available workloads, driven entirely by `dotnet workload`
- **Nothing about workloads is hardcoded** — the table columns are the headers
  the CLI printed, and the action buttons are built from the verbs
  `dotnet workload --help` advertises. A workload or a column added by a future
  SDK appears on its own.

### Everything else
- Light and dark themes, following the desktop by default, in three densities
- An output pane (off by default) showing the exact command that ran and
  everything it printed
- Optional rotating log file under `~/.local/state/dotnet-manager/logs`

---

## Screenshots

### Installed

<table>
  <tr>
    <td><img alt="Installed versions, dark theme" src="screenshots/installed-dark.png" /></td>
    <td><img alt="Installed versions, light theme" src="screenshots/installed-light.png" /></td>
  </tr>
</table>

### Available

<table>
  <tr>
    <td><img alt="Available versions, dark theme" src="screenshots/available-dark.png" /></td>
    <td><img alt="Available versions, light theme" src="screenshots/available-light.png" /></td>
  </tr>
</table>

### Workloads

<table>
  <tr>
    <td><img alt="Workloads, dark theme" src="screenshots/workloads-dark.png" /></td>
    <td><img alt="Workloads, light theme" src="screenshots/workloads-light.png" /></td>
  </tr>
</table>

### Settings

<table>
  <tr>
    <td><img width="420" alt="Settings, dark theme" src="screenshots/settings-dark.png" /></td>
    <td><img width="420" alt="Settings, light theme" src="screenshots/settings-light.png" /></td>
  </tr>
</table>

---

## Where things are installed

Everything goes to **`/usr/share/dotnet`** by default. That is where Microsoft's
own `.deb` and `.rpm` packages put .NET, where Arch's `dotnet-sdk` package puts
it, and what the .NET host resolver is built to look for — so the `dotnet` on
your `PATH` sees what this app installs without any extra configuration.

You can point it somewhere else in **Settings → System → Install location**, but
if you do, you will need `DOTNET_ROOT` set to match for the `dotnet` command to
find those versions.

### The default SDK

.NET offers exactly one mechanism for pinning an SDK version: a `global.json`.
The muxer starts at your current working directory and searches up through
parent directories until it finds one.

This app writes exactly one file, **`~/global.json`**, which applies to
everything under your home directory. It needs no administrator rights, and
deleting that one file undoes it. A project with its own `global.json` always
wins, so your default can never override a repository's pinned SDK.

---

## Requirements

| Dependency | Purpose |
|---|---|
| Qt 6.7+ (Core, Gui, Widgets, Network, Svg) | UI framework |
| `polkit` (`pkexec`) | Authorizing writes to `/usr/share/dotnet`. **Required** for installing and removing; the app itself never runs as root |
| `curl` or `wget` | Used by `dotnet-install.sh` to download packages |
| A package manager | **Optional** — `yay`, `paru`, `pacman`, `apt`, `dnf`, `zypper`, `apk`, `xbps` or `emerge`, used only to detect which versions the distribution owns |
| `dotnet` | **Optional** — only needed for the Workloads tab and for resolving the default SDK. The app can install .NET on a machine that has none |

The app asks for administrator rights through **pkexec**, so polkit owns the
authentication prompt and this app never sees a password.

---

## Installing

### AppImage

```bash
chmod +x dotnet-manager-<version>-x86_64.AppImage
./dotnet-manager-<version>-x86_64.AppImage
```

### Flatpak

```bash
flatpak install io.github.wheat32.DotnetManager.flatpak
flatpak run io.github.wheat32.DotnetManager
```

The Flatpak manages the **host's** .NET installation, reaching it through
`flatpak-spawn --host`. That is what the `--talk-name=org.freedesktop.Flatpak`
permission in its manifest is for; without it the app starts and explains that
it cannot do anything.

### Native

```bash
tar -xzf dotnet-manager-linux-x86_64.tar.gz -C /tmp
sudo cp -r /tmp/usr /
dotnet-manager
```

---

## Building

```bash
git clone https://github.com/wheat32/dotnet-manager.git
cd dotnet-manager/src
cmake -B build -DCMAKE_BUILD_TYPE=Release -G Ninja
cmake --build build --parallel
```

The resulting binary is `build/dotnet-manager`.

### Dependencies — Arch Linux

```bash
sudo pacman -S qt6-base qt6-svg qt6-tools cmake ninja polkit
```

### Dependencies — Ubuntu / Debian

```bash
sudo apt install qt6-base-dev qt6-svg-dev qt6-tools-dev qt6-tools-dev-tools cmake ninja-build policykit-1
```

Needs **Qt 6.7 or newer**. Ubuntu 24.04 ships Qt 6.4, which is too old — use
25.04 or later, or install a newer Qt yourself.

### Packaging

```bash
./build-appimage.sh          # -> dist/dotnet-manager-<version>-x86_64.AppImage
./build-flatpak.sh           # -> dist/io.github.wheat32.DotnetManager.flatpak
```

---

## CI / Releases

- **Pull requests** to `main` build the native binary, the AppImage and the
  Flatpak, and run two smoke tests: `--version` must print exactly what
  `src/version.json` says, and the GUI must start under the offscreen platform
  without dying.
- **Pushes to `main`** build all three and publish a
  [GitHub Release](../../releases) tagged with the version from
  `src/version.json` (e.g. `v0.1.0`).

The AppImage is built on the oldest supported runner image on purpose: an
AppImage inherits the glibc of the machine that built it.

---

## Author & Credits

- **Nicholas Page** ([wheat32](https://github.com/wheat32)) — author
- Icons from [Bootstrap Icons](https://icons.getbootstrap.com/) (MIT License)
- Built with [Qt 6](https://www.qt.io/)
- Bundles Microsoft's [`dotnet-install.sh`](https://github.com/dotnet/install-scripts) (MIT License)
- Uses Microsoft's published [.NET release metadata](https://github.com/dotnet/core/tree/main/release-notes)

---

## Contributing

Conventions, the branching model and the design rules that are easy to break
are in [CONTRIBUTING.md](CONTRIBUTING.md).

---

## License

GPLv3

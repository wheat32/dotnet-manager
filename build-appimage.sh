#!/usr/bin/env bash
# build-appimage.sh
# Builds an AppImage for .NET Manager.
#
# Qt is fetched from upstream with aqtinstall rather than taken from the distro.
# That decouples the Qt version from the build machine, which matters twice
# over: this app needs Qt 6.7, which the older runners do not ship, and those
# older runners are exactly the ones worth building on, because an AppImage
# inherits the glibc of the machine that built it.
#
# Usage:
#   ./build-appimage.sh          # build only
#   ./build-appimage.sh --run    # build, then launch the resulting AppImage
#
# Requirements (install with your package manager before running):
#   cmake, ninja-build, python3, python3-venv, wget, binutils (ar), gcc
#   (Qt itself is fetched via aqtinstall - see below - not from the system.)
#
# Set DOTNET_MANAGER_SYSTEM_QT=1 to build against the distro's Qt instead. It
# must be 6.7 or newer, which CMake checks. This is automatic on architectures
# Qt publishes no Linux binary for.
#
# linuxdeploy and appimagetool are downloaded automatically on first run and
# cached in .appimage-build/tools/.
#
# Output:
#   dist/dotnet-manager-<version>-<arch>.AppImage

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_ROOT="${SCRIPT_DIR}/.appimage-build"
APPDIR="${BUILD_ROOT}/AppDir"
TOOLS_DIR="${BUILD_ROOT}/tools"
OUTPUT_DIR="${SCRIPT_DIR}/dist"
APP_ID="io.github.wheat32.DotnetManager"
BINARY_NAME="dotnet-manager"

# linuxdeploy, appimagetool and the AppImage filename all name the architecture
# the way uname does.
ARCH="$(uname -m)"

# -- Read version --------------------------------------------------------------
VERSION=$(python3 -c "import json; print(json.load(open('${SCRIPT_DIR}/src/version.json'))['app_version'])")
OUTPUT="${OUTPUT_DIR}/${BINARY_NAME}-${VERSION}-${ARCH}.AppImage"

# -- Color helpers -------------------------------------------------------------
GREEN='\033[0;32m'; YELLOW='\033[1;33m'; RED='\033[0;31m'; NC='\033[0m'
info()  { echo -e "${GREEN}[build-appimage]${NC} $*"; }
warn()  { echo -e "${YELLOW}[build-appimage]${NC} $*"; }
die()   { echo -e "${RED}[build-appimage] ERROR:${NC} $*" >&2; exit 1; }

# -- Sanity checks -------------------------------------------------------------
command -v cmake   >/dev/null 2>&1 || die "cmake is not installed"
command -v python3 >/dev/null 2>&1 || die "python3 is not installed"
command -v wget    >/dev/null 2>&1 || die "wget is not installed"
command -v gcc     >/dev/null 2>&1 || die "gcc is not installed (needed for stub library)"
[[ -f "${SCRIPT_DIR}/src/CMakeLists.txt" ]] || die "Run this script from the repository root."

# Qt publishes a Linux desktop binary for x86_64 only ("aqt list-qt linux
# desktop --arch <version>" lists nothing else), so anywhere else has to build
# against whatever the distro provides.
if [[ "${ARCH}" != "x86_64" && -z "${DOTNET_MANAGER_SYSTEM_QT:-}" ]]; then
    warn "Qt publishes no Linux binary for ${ARCH}; falling back to the system Qt."
    warn "It must be 6.7 or newer, which CMake will check."
    DOTNET_MANAGER_SYSTEM_QT=1
fi

if [[ -z "${DOTNET_MANAGER_SYSTEM_QT:-}" ]]; then
    python3 -c "import venv" >/dev/null 2>&1 \
        || die "python3 venv module not found - install python3-venv (Debian/Ubuntu)"
fi

# -- Install Qt via aqt ---------------------------------------------------------
# aqt fetches Qt from upstream instead of the distro's qt6-base package,
# avoiding distros (e.g. Ubuntu 26.04) that compile against a raised CPU
# baseline (AVX2). QT_SPEC="6" always resolves to the newest 6.x release,
# bounded so a future Qt7 can't get pulled in silently.
QT_SPEC="6"
AQT_VENV="${BUILD_ROOT}/aqt-venv"
QT_CACHE="${BUILD_ROOT}/qt"
QT_DIR=""

if [[ -n "${DOTNET_MANAGER_SYSTEM_QT:-}" ]]; then
    info "Using the system Qt instead of aqt."
else
    if [[ ! -x "${AQT_VENV}/bin/aqt" ]]; then
        python3 -m venv "${AQT_VENV}"
        "${AQT_VENV}/bin/pip" install --quiet aqtinstall
    fi

    info "Resolving latest Qt ${QT_SPEC}.x release via aqt..."
    QT_VERSION=$("${AQT_VENV}/bin/aqt" list-qt linux desktop --spec "${QT_SPEC}" --latest-version)
    [[ -n "${QT_VERSION}" ]] || die "Could not resolve latest Qt ${QT_SPEC}.x version via aqt"
    info "Latest available: Qt ${QT_VERSION}"

    # The arch identifier used to query/install changed from "gcc_64" (Qt <=6.5)
    # to "linux_gcc_64" (Qt >=6.8); resolve it instead of hardcoding either. The
    # on-disk install directory is always named "gcc_64" regardless of which arch
    # identifier was used to install it.
    QT_ARCH=$("${AQT_VENV}/bin/aqt" list-qt linux desktop --arch "${QT_VERSION}" | tr ' ' '\n' | grep -m1 'gcc_64$')
    [[ -n "${QT_ARCH}" ]] || die "Could not resolve Qt linux desktop arch for ${QT_VERSION}"

    QT_DIR="${QT_CACHE}/${QT_VERSION}/gcc_64"

    # qtsvg and qtwayland (the platform plugin) ship in the base install as of at
    # least Qt 6.10+ - no -m addon modules needed; requesting them by name errors.
    if [[ ! -x "${QT_DIR}/bin/qmake6" ]]; then
        info "Installing Qt ${QT_VERSION} (${QT_ARCH}) via aqt..."
        "${AQT_VENV}/bin/aqt" install-qt linux desktop "${QT_VERSION}" "${QT_ARCH}" \
            -O "${QT_CACHE}"
    fi

    QMAKE="${QT_DIR}/bin/qmake6"
    [[ -x "${QMAKE}" ]] || die "aqt-installed qmake6 not found at ${QMAKE}"
    export QMAKE
    export PATH="${QT_DIR}/bin:${PATH}"

    # What the base package holds is aqt's business and has changed between its
    # releases. Checking here turns "Qt6SvgConfig.cmake not found" during
    # configure into a message that names the piece which is missing.
    for _qt_component in Core Gui Widgets Network Svg; do
        [[ -d "${QT_DIR}/lib/cmake/Qt6${_qt_component}" ]] || die \
            "The Qt aqt installed has no Qt6${_qt_component}. Set DOTNET_MANAGER_SYSTEM_QT=1 to use the distro's Qt instead."
    done
fi

# -- Build the Qt app ----------------------------------------------------------
info "Building ${BINARY_NAME} (Release)..."

CMAKE_ARGS=(-DCMAKE_BUILD_TYPE=Release -G Ninja)
[[ -n "${QT_DIR}" ]] && CMAKE_ARGS+=(-DCMAKE_PREFIX_PATH="${QT_DIR}")

# -march=x86-64 pins our binary to the generic baseline, regardless of the CI
# runner's compiler default. The flag is x86-specific, so other architectures
# take their toolchain's default.
if [[ "${ARCH}" == "x86_64" ]]; then
    CMAKE_ARGS+=(-DCMAKE_C_FLAGS="-march=x86-64" -DCMAKE_CXX_FLAGS="-march=x86-64")
fi

cmake -S "${SCRIPT_DIR}/src" -B "${BUILD_ROOT}/native" "${CMAKE_ARGS[@]}"
cmake --build "${BUILD_ROOT}/native" --parallel

info "Installing into AppDir..."
rm -rf "${APPDIR}"
cmake --install "${BUILD_ROOT}/native" --prefix "${APPDIR}/usr"

# -- Desktop integration -------------------------------------------------------
# The CMake install already lays these out under the app-id name, so there is
# nothing to rename or patch here - only the copies AppImage wants at the
# AppDir root.
DESKTOP_DST="${APPDIR}/usr/share/applications/${APP_ID}.desktop"
ICON_DIR="${APPDIR}/usr/share/icons/hicolor/scalable/apps"
ICON_DST="${ICON_DIR}/${APP_ID}.svg"

[[ -f "${DESKTOP_DST}" ]] || die "Expected ${DESKTOP_DST} from the install step."
[[ -f "${ICON_DST}"    ]] || die "Expected ${ICON_DST} from the install step."

cp "${DESKTOP_DST}" "${APPDIR}/${APP_ID}.desktop"
cp "${ICON_DST}"    "${APPDIR}/${APP_ID}.svg"

# -- Custom AppRun -------------------------------------------------------------
info "Installing AppRun..."
cp "${SCRIPT_DIR}/appimage/AppRun" "${APPDIR}/AppRun"
chmod +x "${APPDIR}/AppRun"

# -- Download linuxdeploy tools (cached after first run) -----------------------
LINUXDEPLOY="${TOOLS_DIR}/linuxdeploy-${ARCH}.AppImage"
LINUXDEPLOY_QT="${TOOLS_DIR}/linuxdeploy-plugin-qt-${ARCH}.AppImage"
APPIMAGETOOL="${TOOLS_DIR}/appimagetool-${ARCH}.AppImage"

mkdir -p "${TOOLS_DIR}"

declare -A TOOL_URLS=(
    ["${LINUXDEPLOY}"]="https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-${ARCH}.AppImage"
    ["${LINUXDEPLOY_QT}"]="https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-${ARCH}.AppImage"
    ["${APPIMAGETOOL}"]="https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-${ARCH}.AppImage"
)

for dest in "${!TOOL_URLS[@]}"; do
    if [[ ! -f "${dest}" ]]; then
        info "Downloading $(basename "${dest}")..."
        wget -q --show-progress -O "${dest}" "${TOOL_URLS[${dest}]}" \
            || die "No linuxdeploy build published for ${ARCH}: $(basename "${dest}")"
        chmod +x "${dest}"
    fi
done

# -- Bundle Qt shared libraries via linuxdeploy --------------------------------
info "Bundling Qt libraries..."

# On a system-Qt build QMAKE has not been set above; linuxdeploy-plugin-qt
# queries it to locate Qt's own libs and plugins.
if [[ -z "${QMAKE:-}" ]]; then
    QMAKE=$(command -v qmake6 2>/dev/null || command -v qmake 2>/dev/null || true)
    [[ -n "${QMAKE}" ]] || die "qmake6/qmake not found - install Qt 6 development tools"
    export QMAKE
fi

# linuxdeploy-plugin-qt pulls in KDE's JPEG XR image plugin on some distros and
# then fails because libjxrglue is not installed. A stub with the right soname
# satisfies the link check; both are deleted again below.
FAKE_LIBS="${BUILD_ROOT}/fake-libs"
mkdir -p "${FAKE_LIBS}"
gcc -shared -Wl,-soname,libjxrglue.so.0 -x c /dev/null \
    -o "${FAKE_LIBS}/libjxrglue.so.0" 2>/dev/null || true

export PATH="${TOOLS_DIR}:${PATH}"

# linuxdeploy resolves the binary's shared library dependencies the same way
# ldd does (via LD_LIBRARY_PATH/system paths), not via QMAKE. Since aqt's Qt
# lives outside any system library path, it must be added explicitly or
# linuxdeploy can't find libQt6*.so at all.
LD_LIBRARY_PATH="${QT_DIR:+${QT_DIR}/lib:}${LD_LIBRARY_PATH:-}" \
NO_STRIP=1 APPIMAGE_EXTRACT_AND_RUN=1 "${LINUXDEPLOY}" \
    --appdir       "${APPDIR}" \
    --executable   "${APPDIR}/usr/bin/${BINARY_NAME}" \
    --desktop-file "${DESKTOP_DST}" \
    --icon-file    "${ICON_DST}"

LINUXDEPLOY_QT_EXTRACTED="${BUILD_ROOT}/linuxdeploy-plugin-qt-extracted"
if [[ ! -d "${LINUXDEPLOY_QT_EXTRACTED}" ]]; then
    info "Extracting linuxdeploy-plugin-qt..."
    (cd "${BUILD_ROOT}" && APPIMAGE_EXTRACT_AND_RUN=1 "${LINUXDEPLOY_QT}" \
        --appimage-extract >/dev/null 2>&1)
    mv "${BUILD_ROOT}/squashfs-root" "${LINUXDEPLOY_QT_EXTRACTED}"
fi

info "Deploying Qt plugins..."
LD_LIBRARY_PATH="${QT_DIR:+${QT_DIR}/lib:}${FAKE_LIBS}${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
NO_STRIP=1 \
    "${LINUXDEPLOY_QT_EXTRACTED}/usr/bin/linuxdeploy-plugin-qt" \
    --appdir "${APPDIR}"

rm -f "${APPDIR}/usr/plugins/imageformats/kimg_jxr.so"
rm -f "${APPDIR}/usr/lib/libjxrglue.so.0"

# Core glibc libraries must come from the host system at runtime, never from
# the AppImage, matching linuxdeploy's own excludelist. Bundling libc.so.6 ties
# the AppImage to the build machine's glibc build (e.g. its compiled CPU
# baseline), breaking it on hosts with an older/different CPU.
GLIBC_EXCLUDELIST='^(ld-linux(-x86-64|-aarch64)?\.so\.[0-9]+|libc\.so\.6|libm\.so\.6|libpthread\.so\.0|libdl\.so\.2|librt\.so\.1|libresolv\.so\.2|libnsl\.so\.1|libutil\.so\.1|libcrypt\.so\.1|libnss_.*\.so.*)$'

# -- Explicitly bundle Qt SSL libraries ----------------------------------------
# Qt loads libssl at runtime through its OpenSSL backend plugin
# (libqopensslbackend.so), not as a link-time ELF dependency, so linuxdeploy
# does not pick it up automatically. Without these the app starts fine and then
# fails every HTTPS request - which for this app means an empty list of
# available .NET versions and no obvious cause.
info "Bundling Qt SSL libraries..."
for lib in libssl.so.3 libcrypto.so.3; do
    src=$(ldconfig -p 2>/dev/null | awk -v lib="${lib}" '$1 == lib {print $NF; exit}' || true)
    if [[ -n "${src}" && -f "${src}" ]]; then
        cp -n "${src}" "${APPDIR}/usr/lib/"
        info "  Bundled: ${lib} (${src})"
    else
        warn "  ${lib} not found via ldconfig - fetching release metadata will fail"
    fi
done

if ! ls "${APPDIR}"/usr/plugins/tls/*.so >/dev/null 2>&1; then
    warn "No Qt TLS plugin was bundled - fetching release metadata will fail."
fi

# -- Extra platform plugins ----------------------------------------------------
# linuxdeploy-plugin-qt bundles only the platform plugins it detects a need
# for. The aqt-installed Qt's own plugin dir is checked first; the /usr/lib*
# paths remain as a fallback for local builds against a system-installed Qt.
QT_PLUGIN_SEARCH=(
    "${QT_DIR:-/nonexistent}/plugins/platforms"
    "/usr/lib/${ARCH}-linux-gnu/qt6/plugins/platforms"
    "/usr/lib/qt6/plugins/platforms"
    "/usr/lib64/qt6/plugins/platforms"
)

# offscreen costs almost nothing and is what lets the finished AppImage be
# smoke-tested on a machine with no display.
for _platform_dir in "${QT_PLUGIN_SEARCH[@]}"; do
    if [[ -f "${_platform_dir}/libqoffscreen.so" ]]; then
        cp "${_platform_dir}/libqoffscreen.so" "${APPDIR}/usr/plugins/platforms/"
        info "Bundled offscreen platform plugin"
        break
    fi
done

# linuxdeploy-plugin-qt skips the Wayland platform plugin on headless CI
# runners. EXTRA_PLATFORM_PLUGINS uses a naming convention that doesn't match
# the libqwayland.so filename, so we copy it manually instead along with any of
# its shared library dependencies not already bundled.
for _wayland_dir in "${QT_PLUGIN_SEARCH[@]}"; do
    if [[ -f "${_wayland_dir}/libqwayland.so" ]]; then
        cp "${_wayland_dir}/libqwayland.so" "${APPDIR}/usr/plugins/platforms/"
        info "Bundled Wayland platform plugin (${_wayland_dir})"

        while IFS= read -r _dep; do
            _dep_name=$(basename "${_dep}")
            if [[ "${_dep_name}" =~ ${GLIBC_EXCLUDELIST} ]]; then
                continue
            fi
            if [[ -f "${_dep}" && ! -f "${APPDIR}/usr/lib/${_dep_name}" ]]; then
                cp "${_dep}" "${APPDIR}/usr/lib/"
                info "  Bundled Wayland dep: ${_dep_name}"
            fi
        done < <(ldd "${_wayland_dir}/libqwayland.so" 2>/dev/null \
                 | awk '/=>/ {print $3}' \
                 | grep -v "not found")

        # Wayland shell integration and graphics plugins live in sibling
        # directories of platforms/ and are required for the compositor to
        # negotiate a display protocol (xdg-shell, etc.).
        _qt_plugins_dir="$(dirname "${_wayland_dir}")"
        for _sub in wayland-shell-integration wayland-graphics-integration-client \
                    wayland-decoration-client; do
            if [[ -d "${_qt_plugins_dir}/${_sub}" ]]; then
                mkdir -p "${APPDIR}/usr/plugins/${_sub}"
                cp "${_qt_plugins_dir}/${_sub}"/*.so \
                   "${APPDIR}/usr/plugins/${_sub}/" 2>/dev/null || true
                info "  Bundled Qt Wayland sub-plugin dir: ${_sub}"
            fi
        done
        break
    fi
done

# linuxdeploy may have overwritten AppRun - restore ours.
cp "${SCRIPT_DIR}/appimage/AppRun" "${APPDIR}/AppRun"
chmod +x "${APPDIR}/AppRun"

# -- Create AppImage -----------------------------------------------------------
mkdir -p "${OUTPUT_DIR}"
info "Creating AppImage → ${OUTPUT}..."
APPIMAGE_EXTRACT_AND_RUN=1 "${APPIMAGETOOL}" "${APPDIR}" "${OUTPUT}"

info "Done: ${OUTPUT}"

warn "Reminder: installing into /usr/share/dotnet needs administrator rights."
warn "The app asks for them through pkexec, so polkit must be installed on the"
warn "host. Nothing about the AppImage changes that."

# -- Optional launch -----------------------------------------------------------
if [[ "${1:-}" == "--run" ]]; then
    info "Launching ${OUTPUT}..."
    chmod +x "${OUTPUT}"
    "${OUTPUT}"
fi

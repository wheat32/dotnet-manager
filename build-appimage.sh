#!/usr/bin/env bash
# build-appimage.sh
# Builds an AppImage for .NET Manager.
#
# Usage:
#   ./build-appimage.sh          # build only
#   ./build-appimage.sh --run    # build, then launch the resulting AppImage
#
# Requirements:
#   cmake, ninja-build, Qt 6 dev headers (qt6-base-dev, qt6-svg-dev),
#   python3, wget, binutils (ar), gcc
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

# AppImage names the architecture the way uname does, not the way .NET does.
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
command -v ar      >/dev/null 2>&1 || die "ar not found - install binutils"
command -v gcc     >/dev/null 2>&1 || die "gcc is not installed"
[[ -f "${SCRIPT_DIR}/src/CMakeLists.txt" ]] || die "Run this script from the repository root."

# -- Build the Qt app ----------------------------------------------------------
info "Building ${BINARY_NAME} (Release)..."
cmake -S "${SCRIPT_DIR}/src" -B "${BUILD_ROOT}/native" \
      -DCMAKE_BUILD_TYPE=Release -G Ninja
cmake --build "${BUILD_ROOT}/native" --parallel

info "Installing into AppDir..."
rm -rf "${APPDIR}"
cmake --install "${BUILD_ROOT}/native" --prefix "${APPDIR}/usr"

# -- Desktop integration -------------------------------------------------------
# The CMake install already lays these out under the app-id name, so there is
# nothing to rename here - only the copies AppImage wants at the AppDir root.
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

# -- Download linuxdeploy tools ------------------------------------------------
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
        wget -q --show-progress -O "${dest}" "${TOOL_URLS[${dest}]}"
        chmod +x "${dest}"
    fi
done

# -- Bundle Qt shared libraries ------------------------------------------------
info "Bundling Qt libraries..."

QMAKE=$(command -v qmake6 2>/dev/null || command -v qmake 2>/dev/null || true)
[[ -n "${QMAKE}" ]] || die "qmake6/qmake not found - install Qt 6 development tools"
export QMAKE

# linuxdeploy-plugin-qt pulls in KDE's JPEG XR image plugin on some distros and
# then fails because libjxrglue is not installed. A stub with the right soname
# satisfies the link check; both are deleted again below.
FAKE_LIBS="${BUILD_ROOT}/fake-libs"
mkdir -p "${FAKE_LIBS}"
gcc -shared -Wl,-soname,libjxrglue.so.0 -x c /dev/null \
    -o "${FAKE_LIBS}/libjxrglue.so.0" 2>/dev/null || true

export PATH="${TOOLS_DIR}:${PATH}"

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
LD_LIBRARY_PATH="${FAKE_LIBS}${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
NO_STRIP=1 \
    "${LINUXDEPLOY_QT_EXTRACTED}/usr/bin/linuxdeploy-plugin-qt" \
    --appdir "${APPDIR}"

rm -f "${APPDIR}/usr/plugins/imageformats/kimg_jxr.so"
rm -f "${APPDIR}/usr/lib/libjxrglue.so.0"

# The TLS backend is a plugin, and without it every HTTPS request fails with
# "TLS initialization failed" - which for this app means an empty list of
# available versions and no obvious cause. linuxdeploy-plugin-qt bundles it,
# so this is a check rather than a fix.
if ! ls "${APPDIR}"/usr/plugins/tls/*.so >/dev/null 2>&1; then
    warn "No Qt TLS plugin was bundled; fetching release metadata will fail."
fi

# linuxdeploy-plugin-qt bundles only the platform plugins it detects a need
# for, which leaves out offscreen. It costs almost nothing and is what lets the
# finished AppImage be smoke-tested on a machine with no display.
for _platform_dir in \
    "/usr/lib/${ARCH}-linux-gnu/qt6/plugins/platforms" \
    "/usr/lib/qt6/plugins/platforms" \
    "/usr/lib64/qt6/plugins/platforms"; do
    if [[ -f "${_platform_dir}/libqoffscreen.so" ]]; then
        cp "${_platform_dir}/libqoffscreen.so" "${APPDIR}/usr/plugins/platforms/"
        info "Bundled offscreen platform plugin"
        break
    fi
done

# linuxdeploy-plugin-qt does not bundle the Wayland platform plugin, so a
# Wayland session would fall back to XWayland (or fail outright). Copy it and
# its dependencies across by hand.
for _wayland_dir in \
    "/usr/lib/${ARCH}-linux-gnu/qt6/plugins/platforms" \
    "/usr/lib/qt6/plugins/platforms" \
    "/usr/lib64/qt6/plugins/platforms"; do
    if [[ -f "${_wayland_dir}/libqwayland.so" ]]; then
        cp "${_wayland_dir}/libqwayland.so" "${APPDIR}/usr/plugins/platforms/"
        info "Bundled Wayland platform plugin (${_wayland_dir})"

        while IFS= read -r _dep; do
            _dep_name=$(basename "${_dep}")
            if [[ -f "${_dep}" && ! -f "${APPDIR}/usr/lib/${_dep_name}" ]]; then
                cp "${_dep}" "${APPDIR}/usr/lib/"
                info "  Bundled Wayland dep: ${_dep_name}"
            fi
        done < <(ldd "${_wayland_dir}/libqwayland.so" 2>/dev/null \
                 | awk '/=>/ {print $3}' \
                 | grep -v "not found")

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

# linuxdeploy writes its own AppRun, so ours goes back afterwards.
cp "${SCRIPT_DIR}/appimage/AppRun" "${APPDIR}/AppRun"
chmod +x "${APPDIR}/AppRun"

# -- Create AppImage -----------------------------------------------------------
mkdir -p "${OUTPUT_DIR}"
info "Creating AppImage -> ${OUTPUT}..."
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

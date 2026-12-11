#!/usr/bin/env bash
# Build the Ferdinator firmware for the original Polyend Tracker (MK66).
#
# Takes Polyend Tracker CE at the commit pinned in firmware/ce.lock, applies
# firmware/patches/*.patch, copies firmware/overlay/ and dsp/ into it, and runs
# the CE build for the original Tracker only.
#
#   tools/build_firmware.sh                      # toolchain from PATH or ./agt/10.3
#   TOOLCHAIN=/opt/gcc-arm/bin/arm-none-eabi- tools/build_firmware.sh
#
# Output: build/PolyendTracker_FERD_<version>.ptf (copy to /Firmware/ on the SD card)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CE_DIR="${CE_DIR:-$ROOT/build/tracker-ce}"
CE_SHA="$(tr -d ' \n' < "$ROOT/firmware/ce.lock")"
FERD_VERSION="$(tr -d ' \n' < "$ROOT/firmware/VERSION")"
POSTFIX="FERD_${FERD_VERSION}"

if [[ -z "${TOOLCHAIN:-}" ]]; then
  if [[ -x "$ROOT/agt/10.3/bin/arm-none-eabi-gcc" ]]; then
    TOOLCHAIN="$ROOT/agt/10.3/bin/arm-none-eabi-"
  else
    TOOLCHAIN="arm-none-eabi-"
  fi
fi

echo "== Tracker CE ${CE_SHA:0:7}, Ferdinator ${FERD_VERSION}, toolchain ${TOOLCHAIN}"
"${TOOLCHAIN}gcc" --version | head -1

if [[ ! -d "$CE_DIR/.git" ]]; then
  mkdir -p "$CE_DIR"
  git -C "$CE_DIR" init -q
  git -C "$CE_DIR" remote add origin https://github.com/polyend/tracker-ce
fi
if ! git -C "$CE_DIR" cat-file -e "${CE_SHA}^{commit}" 2>/dev/null; then
  GIT_LFS_SKIP_SMUDGE=1 git -C "$CE_DIR" fetch -q --depth 1 origin "$CE_SHA"
fi
GIT_LFS_SKIP_SMUDGE=1 git -C "$CE_DIR" checkout -q -f "$CE_SHA"
git -C "$CE_DIR" clean -q -fdx

for p in "$ROOT"/firmware/patches/*.patch; do
  echo "== apply $(basename "$p")"
  git -C "$CE_DIR" apply --whitespace=nowarn "$p"
done

cp -R "$ROOT/firmware/overlay/." "$CE_DIR/"
mkdir -p "$CE_DIR/core/AudioEngine/ferdinator"
cp "$ROOT"/dsp/*.h "$ROOT"/dsp/*.cpp "$CE_DIR/core/AudioEngine/ferdinator/"

if [[ "${SETUP_ONLY:-0}" == 1 ]]; then
  echo "== source tree ready in $CE_DIR"
  exit 0
fi

# The bootloader only lists /Firmware/PolyendTrac*.ptf and needs names <= 31 chars.
NAME="PolyendTracker_${POSTFIX}.ptf"
if (( ${#NAME} > 31 )); then
  echo "error: firmware name $NAME is longer than 31 characters" >&2
  exit 1
fi

make -C "$CE_DIR" original TOOLCHAIN="$TOOLCHAIN" ORIGINAL_POSTFIX="$POSTFIX" \
  NPROC="$(nproc 2>/dev/null || echo 2)"

mkdir -p "$ROOT/build"
cp "$CE_DIR/build/$NAME" "$ROOT/build/$NAME"
echo "== built build/$NAME ($(wc -c < "$ROOT/build/$NAME") bytes)"

#!/usr/bin/env bash
# Build the Ferdinator base firmware for the original Polyend Tracker (MK66).
#
# Ferdinator replaces the whole Tracker application. Only Polyend's platform
# layer (platforms/mk66 of Tracker CE: boot, SDRAM, codec, I2S, buttons, pads,
# LEDs, encoder, SD card, display driver and the bootloader hand-off) is used,
# unchanged, from the CE commit pinned in firmware/ce.lock.
#
#   tools/build_firmware.sh                      # toolchain from ./agt/10.3 or PATH
#   TOOLCHAIN=/opt/gcc-arm/bin/arm-none-eabi- tools/build_firmware.sh
#
# Output: build/PolyendTracker_FERD_<version>.ptf (copy to /Firmware/ on the SD card)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CE_DIR="${CE_DIR:-$ROOT/build/tracker-ce}"
CE_SHA="$(tr -d ' \n' < "$ROOT/firmware/ce.lock")"
FERD_VERSION="$(tr -d ' \n' < "$ROOT/firmware/VERSION")"
POSTFIX="FERD_${FERD_VERSION}"
NAME="PolyendTracker_${POSTFIX}.ptf"

if [[ -z "${TOOLCHAIN:-}" ]]; then
  if [[ -x "$ROOT/agt/10.3/bin/arm-none-eabi-gcc" ]]; then
    TOOLCHAIN="$ROOT/agt/10.3/bin/arm-none-eabi-"
  else
    TOOLCHAIN="arm-none-eabi-"
  fi
fi

# The bootloader only lists /Firmware/PolyendTrac*.ptf and needs names <= 31 chars.
if (( ${#NAME} > 31 )); then
  echo "error: firmware name $NAME is longer than 31 characters" >&2
  exit 1
fi

echo "== Tracker CE platform ${CE_SHA:0:7}, Ferdinator ${FERD_VERSION}, toolchain ${TOOLCHAIN}"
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

# Application tree: our sources + DSP core + CE's FT812 helper + the contract headers.
APP="$CE_DIR/ferdinator-app"
mkdir -p "$APP/src" "$APP/include"
cp "$ROOT/firmware/base/makefile" "$APP/"
cp "$ROOT"/firmware/base/src/* "$APP/src/"
cp "$ROOT"/dsp/*.h "$ROOT"/dsp/*.cpp "$ROOT"/dsp/*.c "$APP/src/"
mkdir -p "$APP/src/nh"
cp "$ROOT"/dsp/nh/* "$APP/src/nh/"
python3 "$ROOT/tools/wav2rom.py" "$ROOT/firmware/samples/909" "$APP/src/fd_rom909.cpp"
cp "$CE_DIR"/core/libs/FT812/{FT812.cpp,FT812.h,FT81x.h,DisplayList.cpp,DisplayList.h} "$APP/src/"
cp "$CE_DIR"/core/include/* "$APP/include/"

if [[ "${SETUP_ONLY:-0}" == 1 ]]; then
  echo "== source tree ready in $APP"
  exit 0
fi

NPROC="$(nproc 2>/dev/null || echo 2)"
make -C "$APP" -j"$NPROC" build TOOLCHAIN="$TOOLCHAIN" FERD_VERSION="$FERD_VERSION" ${APP_MAKE_ARGS:-}
make -C "$CE_DIR/platforms/mk66" -j"$NPROC" build \
  TOOLCHAIN="$TOOLCHAIN" TRACKER_DIR="$APP" PRODUCT=ORIGINAL \
  TARGET_POSTFIX="$POSTFIX" BUILD_ID_STR="FERD-$FERD_VERSION" ${PLATFORM_MAKE_ARGS:-}

mkdir -p "$ROOT/build"
cp "$CE_DIR/platforms/mk66/build/$NAME" "$ROOT/build/$NAME"
echo "== built build/$NAME ($(wc -c < "$ROOT/build/$NAME") bytes)"

#!/bin/sh
# Builds the watch firmware with Docker: tools/build_firmware.sh [output directory]
# Result: pinetime-mcuboot-app-dfu-*.zip, the file for a Bluetooth update.
set -e
repo=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "${1:-build/firmware}"
out=$(cd "${1:-build/firmware}" && pwd)
docker run --rm -v "$repo:/sources:ro" -v "$out:/build" --entrypoint sh \
  "${IMAGE:-infinitime/infinitime-build:latest}" -ec '
    trap "chown -R $0 /build" EXIT
    git config --global --add safe.directory "*"
    cmake -S /sources/firmware -B /build -DCMAKE_BUILD_TYPE=Release -DBUILD_DFU=1 \
      -DARM_NONE_EABI_TOOLCHAIN_PATH="$(echo /opt/arm-gnu-toolchain-*)" -DNRF5_SDK_PATH="$(echo /opt/nRF5_SDK_*)" >/build/configure.log ||
      { tail -30 /build/configure.log; exit 1; }
    make -C /build -j"$(nproc)" pinetime-mcuboot-app
    cp /build/src/pinetime-mcuboot-app-dfu-*.zip /build/
  ' "$(id -u):$(id -g)"

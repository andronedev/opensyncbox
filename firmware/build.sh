#!/bin/sh
# Builds the firmware of the Wi-Fi module: the Rust core, then ESPHome around it.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
build=$here/../build
target=thumbv5te-none-eabi

cd "$here/rust"
cargo build --release --package opensyncbox-ffi --target "$target" -Zbuild-std=core
cp "target/$target/release/libopensyncbox.a" "$here/esphome/components/opensyncbox/"

export PLATFORMIO_CORE_DIR="$build/pio"
"$build/venv/bin/esphome" compile "$here/esphome/${1:-opensyncbox.yaml}"

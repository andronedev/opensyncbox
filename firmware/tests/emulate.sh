#!/bin/sh
# Compares the firmware built by ../build.sh with the same code built for this computer. macOS or Linux.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
build=$here/../../build
cd "$here/../rust"
cargo rustc --quiet --release --package opensyncbox-ffi --crate-type staticlib
case $(uname) in
    Darwin) set -- -dynamiclib -Wl,-force_load,target/release/libopensyncbox.a ;;
    *) set -- -shared -Wl,--whole-archive target/release/libopensyncbox.a -Wl,--no-whole-archive ;;
esac
# The prebuilt core library mentions this function, which is never called without unwinding.
echo 'void rust_eh_personality(void) {}' | cc "$@" -x c - -o "$build/host-core"
"$build/venv/bin/python" "$here/emulate.py" \
    "$here/../esphome/.esphome/build/opensyncbox/.pioenvs/opensyncbox/raw_firmware.elf" "$build/host-core"

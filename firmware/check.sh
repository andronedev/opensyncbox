#!/bin/sh
# Runs every check that needs no hardware. Run build.sh first.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
cd "$here/rust"
cargo fmt --all --check
cargo clippy --quiet --workspace --target wasm32-unknown-unknown --release -- -D warnings
cargo test --quiet --package opensyncbox-core
"$here/tests/emulate.sh"
"$here/tests/gsv2002/run.sh"
"$here/../simulator/build.sh"
python3 "$here/../tools/audit_firmware.py"
node --test "$here/../simulator/box.test.js" "$here/web/strip.test.js"

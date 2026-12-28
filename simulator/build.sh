#!/bin/sh
# Builds the Rust core for the browser.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../firmware/rust"
cargo build --release --package opensyncbox-ffi --target wasm32-unknown-unknown
cp target/wasm32-unknown-unknown/release/opensyncbox.wasm "$here/"
echo "Now run: python3 -m http.server -d simulator 8080"

#!/bin/sh
# Installs the build tools in build/, away from the rest of the computer. Needs uv and rustup.
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
uv venv --quiet --allow-existing --python 3.13 "$root/build/venv"
uv pip install --quiet --python "$root/build/venv/bin/python" \
    esphome==2026.12.2 platformio==6.2.0 unicorn pyelftools

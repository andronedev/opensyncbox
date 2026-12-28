#!/bin/sh
# Tests the GSV2002 driver against a simulated chip. VERBOSE=1 shows the driver's log.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
driver=$here/../../esp32/gsv2002
out=$here/../../../build/gsv2002-test
mkdir -p "$(dirname "$out")"
[ "$(uname)" = Darwin ] && export SDKROOT="$(xcrun --show-sdk-path)"
${CC:-cc} -std=gnu11 -Wall -Wextra -g -fsanitize=undefined -I"$driver" -o "$out" \
    "$here/test.c" "$driver/gsv2002.c" "$driver/gsv2002_color.c" "$driver/gsv2002_edid.c"
"$out"

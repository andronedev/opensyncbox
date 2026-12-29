#!/bin/sh
# Builds the ESP32 firmware from matiserv's source at a fixed commit, with the patches of this folder and our GSV2002 driver.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
commit=ff67443b06df4a41dc138c976e5328ce5deb40ab
source=$root/build/esp32-source

if [ ! -d "$source/.git" ]; then
    git clone --quiet https://github.com/matiserv/action-hdmi-sync-box "$source"
fi
cd "$source"
git checkout --quiet --force "$commit"
git apply "$here"/patches/*.patch
cp "$here"/gsv2002/* esp32/main/

export PLATFORMIO_CORE_DIR="$root/build/pio-esp32"
"$root/build/venv/bin/pio" run -d esp32

cp esp32/.pio/build/syncbox/firmware.bin "$root/build/opensyncbox-esp32.bin"
cp esp32/.pio/build/syncbox/bootloader.bin "$root/build/opensyncbox-esp32-bootloader.bin"
cp esp32/.pio/build/syncbox/partitions.bin "$root/build/opensyncbox-esp32-partitions.bin"
cp esp32/.pio/build/syncbox/ota_data_initial.bin "$root/build/opensyncbox-esp32-ota-data.bin"
echo "Built $root/build/opensyncbox-esp32.bin"

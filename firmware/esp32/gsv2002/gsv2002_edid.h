// Reading and adjusting the EDID of the TV before the source sees it.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define GSV_EDID_SIZE 256

// Checks the header and the checksums.
bool gsv_edid_valid(const uint8_t edid[GSV_EDID_SIZE]);

// Removes what the chip cannot carry: blocks past the second one and HDMI 2.1 FRL link rates.
void gsv_edid_limit(uint8_t edid[GSV_EDID_SIZE]);

// True when the TV accepts HDMI 2.0 link settings (needed above 340 MHz).
bool gsv_edid_has_scdc(const uint8_t edid[GSV_EDID_SIZE]);

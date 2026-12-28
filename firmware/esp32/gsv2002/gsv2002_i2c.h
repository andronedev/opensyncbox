// I2C access to the GSV2002 from the ESP32.
#pragma once
#include <stdbool.h>

// Opens the bus. Returns true when the chip answers.
bool gsv_i2c_open(void);

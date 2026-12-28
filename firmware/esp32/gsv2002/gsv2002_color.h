// Colour conversion for the capture output: any input format to limited-range RGB.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { GSV_BT601, GSV_BT709, GSV_BT2020 } gsv_matrix_t;

typedef struct {
    bool ycc;               // YCbCr, otherwise RGB
    bool full_range;
    gsv_matrix_t matrix;    // YCbCr only
} gsv_color_t;

// Fills the 24 coefficient registers. Returns false when the input needs no conversion.
bool gsv_color_coefficients(const gsv_color_t *in, uint8_t out[24]);

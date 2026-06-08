#ifndef COLOR_DETECTOR_H
#define COLOR_DETECTOR_H

#include <stdint.h>

int detect_fire_by_color(uint8_t *rgb_buf, int width, int height);

#endif
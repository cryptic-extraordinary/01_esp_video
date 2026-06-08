#ifndef MOTION_DETECTOR_H
#define MOTION_DETECTOR_H

#include <stdint.h>

uint32_t motion_detect(uint16_t *frame1, uint16_t *frame2, int width, int height, int sensitivity);

#endif
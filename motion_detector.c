#include "motion_detector.h"
#include <stdlib.h>

uint32_t motion_detect(uint16_t *frame1, uint16_t *frame2, int width, int height, int sensitivity)
{
    uint32_t diff_count = 0;
    int total_pixels = width * height;
    
    for (int i = 0; i < total_pixels; i++) {
        int diff = abs((int)frame1[i] - (int)frame2[i]);
        if (diff > sensitivity) {
            diff_count++;
        }
    }
    return diff_count;
}
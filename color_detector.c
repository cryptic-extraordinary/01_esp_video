#include "color_detector.h"

int detect_fire_by_color(uint8_t *rgb_buf, int width, int height)
{
    int fire_pixels = 0;
    int total_pixels = width * height;
    
    for (int i = 0; i < total_pixels; i++) {
        uint8_t r = rgb_buf[i * 2] >> 3;
        uint8_t g = (rgb_buf[i * 2] << 5) | (rgb_buf[i * 2 + 1] >> 3);
        uint8_t b = rgb_buf[i * 2 + 1] & 0x1F;
        
        r = r << 3;
        g = g << 2;
        b = b << 3;
        
        if (r > 200 && g > 100 && b < 100) {
            fire_pixels++;
        }
    }
    return fire_pixels;
}
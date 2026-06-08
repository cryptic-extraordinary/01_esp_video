#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "bsp/esp-bsp.h"
#include "lvgl.h"
#include "app_video.h"
#include "motion_detector.h"
#include "color_detector.h"

static const char *TAG = "main";
static uint16_t *prev_frame = NULL;
static lv_obj_t *status_label = NULL;
static lv_obj_t *camera_canvas = NULL;
static uint8_t *cam_buff[EXAMPLE_CAM_BUF_NUM];
static size_t data_cache_line_size = 0;

#define ALIGN_UP(num, align) (((num) + ((align) - 1)) & ~((align) - 1))

static void camera_video_frame_operation(uint8_t *camera_buf, uint8_t camera_buf_index,
                                          uint32_t width, uint32_t height, size_t buf_len)
{
    if (status_label == NULL) {
        status_label = lv_label_create(lv_scr_act());
        lv_label_set_text(status_label, "电池正常");
        lv_obj_set_style_text_color(status_label, lv_color_hex(0x00FF00), 0);
        lv_obj_align(status_label, LV_ALIGN_TOP_LEFT, 10, 10);
    }

    if (camera_canvas == NULL) {
        camera_canvas = lv_canvas_create(lv_scr_act());
        lv_canvas_set_buffer(camera_canvas, cam_buff[0], BSP_LCD_H_RES, BSP_LCD_V_RES, LV_COLOR_FORMAT_RGB565);
        lv_obj_center(camera_canvas);
    }

    if (prev_frame == NULL) {
        prev_frame = (uint16_t*)malloc(buf_len);
        memcpy(prev_frame, camera_buf, buf_len);
        return;
    }

    uint32_t moving = motion_detect(prev_frame, (uint16_t*)camera_buf, width, height, 30);
    printf("运动点数: %lu\n", moving);

    int fire_pixels = detect_fire_by_color(camera_buf, width, height);
    printf("火焰像素: %d\n", fire_pixels);

    if (moving > 500 || fire_pixels > 300) {
        printf("⚠️ 检测到电池异常！\n");
        lv_label_set_text(status_label, "⚠️ 电池异常");
        lv_obj_set_style_text_color(status_label, lv_color_hex(0xFF0000), 0);
    } else {
        lv_label_set_text(status_label, "电池正常");
        lv_obj_set_style_text_color(status_label, lv_color_hex(0x00FF00), 0);
    }

    memcpy(prev_frame, camera_buf, buf_len);

    size_t out_sz = ALIGN_UP(BSP_LCD_H_RES * BSP_LCD_V_RES * 2, data_cache_line_size);
    // 这里调用 PPA 缩放函数，可以先用简单 memcpy
    memcpy(cam_buff[camera_buf_index], camera_buf, BSP_LCD_H_RES * BSP_LCD_V_RES * 2);

    bsp_display_lock(0);
    lv_canvas_set_buffer(camera_canvas, cam_buff[camera_buf_index], BSP_LCD_H_RES, BSP_LCD_V_RES, LV_COLOR_FORMAT_RGB565);
    lv_obj_invalidate(camera_canvas);
    bsp_display_unlock();
}

void app_main(void)
{
    ESP_LOGI(TAG, "系统启动");

    bsp_display_start();
    bsp_display_backlight_on();
    bsp_camera_start(NULL);

    data_cache_line_size = 64;
    size_t cam_buff_size = ALIGN_UP(BSP_LCD_H_RES * BSP_LCD_V_RES * 2, data_cache_line_size);
    for (int i = 0; i < EXAMPLE_CAM_BUF_NUM; i++) {
        cam_buff[i] = heap_caps_aligned_calloc(data_cache_line_size, 1, cam_buff_size, MALLOC_CAP_SPIRAM);
        if (cam_buff[i] == NULL) {
            ESP_LOGE(TAG, "缓冲区分配失败");
            return;
        }
    }

    bsp_display_lock(0);
    camera_canvas = lv_canvas_create(lv_scr_act());
    lv_canvas_set_buffer(camera_canvas, cam_buff[0], BSP_LCD_H_RES, BSP_LCD_V_RES, LV_COLOR_FORMAT_RGB565);
    lv_obj_center(camera_canvas);
    bsp_display_unlock();

    int fd = app_video_open("/dev/video0", APP_VIDEO_FMT_RGB565);
    if (fd < 0) {
        ESP_LOGE(TAG, "摄像头打开失败，请检查 menuconfig 中摄像头型号");
        return;
    }

    app_video_set_bufs(fd, EXAMPLE_CAM_BUF_NUM, NULL);
    app_video_register_frame_operation_cb(camera_video_frame_operation);
    app_video_stream_task_start(fd, 0);

    ESP_LOGI(TAG, "系统运行中...");
}
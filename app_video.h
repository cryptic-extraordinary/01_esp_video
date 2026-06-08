#ifndef APP_VIDEO_H
#define APP_VIDEO_H

#include "esp_err.h"
#include "linux/videodev2.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    APP_VIDEO_FMT_RGB565 = V4L2_PIX_FMT_RGB565,
} video_fmt_t;

#define EXAMPLE_CAM_BUF_NUM 2
#define APP_VIDEO_FMT APP_VIDEO_FMT_RGB565

typedef void (*app_video_frame_operation_cb_t)(uint8_t *camera_buf, uint8_t camera_buf_index,
                                                uint32_t width, uint32_t height, size_t buf_len);

int app_video_open(char *dev, video_fmt_t init_fmt);
esp_err_t app_video_set_bufs(int video_fd, uint32_t fb_num, const void **fb);
esp_err_t app_video_register_frame_operation_cb(app_video_frame_operation_cb_t operation_cb);
esp_err_t app_video_stream_task_start(int video_fd, int core_id);

#ifdef __cplusplus
}
#endif

#endif
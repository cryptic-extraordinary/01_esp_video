#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <string.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include "esp_err.h"
#include "esp_log.h"
#include "linux/videodev2.h"
#include "app_video.h"

static const char *TAG = "app_video";

#define MAX_BUFFER_COUNT 6
#define MIN_BUFFER_COUNT 2
#define VIDEO_TASK_STACK_SIZE (4 * 1024)
#define VIDEO_TASK_PRIORITY 6

typedef struct {
    uint8_t *camera_buffer[MAX_BUFFER_COUNT];
    size_t camera_buf_size;
    uint32_t camera_buf_hes;
    uint32_t camera_buf_ves;
    struct v4l2_buffer v4l2_buf;
    uint8_t camera_mem_mode;
    app_video_frame_operation_cb_t user_cb;
    TaskHandle_t video_stream_task_handle;
    bool video_task_delete;
    SemaphoreHandle_t video_stop_sem;
} app_video_t;

static app_video_t app_camera_video;

int app_video_open(char *dev, video_fmt_t init_fmt)
{
    struct v4l2_format default_format;
    struct v4l2_capability capability;
    const int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    int fd = open(dev, O_RDONLY);
    if (fd < 0) {
        ESP_LOGE(TAG, "Open video failed");
        return -1;
    }

    if (ioctl(fd, VIDIOC_QUERYCAP, &capability)) {
        ESP_LOGE(TAG, "failed to get capability");
        close(fd);
        return -1;
    }

    memset(&default_format, 0, sizeof(struct v4l2_format));
    default_format.type = type;
    if (ioctl(fd, VIDIOC_G_FMT, &default_format) != 0) {
        ESP_LOGE(TAG, "failed to get format");
        close(fd);
        return -1;
    }

    app_camera_video.camera_buf_hes = default_format.fmt.pix.width;
    app_camera_video.camera_buf_ves = default_format.fmt.pix.height;

    if (default_format.fmt.pix.pixelformat != init_fmt) {
        struct v4l2_format format = {
            .type = type,
            .fmt.pix.width = default_format.fmt.pix.width,
            .fmt.pix.height = default_format.fmt.pix.height,
            .fmt.pix.pixelformat = init_fmt,
        };
        if (ioctl(fd, VIDIOC_S_FMT, &format) != 0) {
            ESP_LOGE(TAG, "failed to set format");
            close(fd);
            return -1;
        }
    }

    app_camera_video.video_stop_sem = xSemaphoreCreateBinary();
    return fd;
}

esp_err_t app_video_set_bufs(int video_fd, uint32_t fb_num, const void **fb)
{
    if (fb_num > MAX_BUFFER_COUNT || fb_num < MIN_BUFFER_COUNT) {
        return ESP_FAIL;
    }

    struct v4l2_requestbuffers req;
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    memset(&req, 0, sizeof(req));
    req.count = fb_num;
    req.type = type;
    app_camera_video.camera_mem_mode = req.memory = fb ? V4L2_MEMORY_USERPTR : V4L2_MEMORY_MMAP;

    if (ioctl(video_fd, VIDIOC_REQBUFS, &req) != 0) {
        return ESP_FAIL;
    }

    for (int i = 0; i < fb_num; i++) {
        struct v4l2_buffer buf = {0};
        buf.type = type;
        buf.memory = req.memory;
        buf.index = i;

        if (ioctl(video_fd, VIDIOC_QUERYBUF, &buf) != 0) {
            return ESP_FAIL;
        }

        if (req.memory == V4L2_MEMORY_MMAP) {
            app_camera_video.camera_buffer[i] = (uint8_t*)mmap(NULL, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED, video_fd, buf.m.offset);
            if (app_camera_video.camera_buffer[i] == NULL) {
                return ESP_FAIL;
            }
        } else {
            if (!fb[i]) return ESP_FAIL;
            buf.m.userptr = (unsigned long)fb[i];
            app_camera_video.camera_buffer[i] = (uint8_t*)fb[i];
        }
        app_camera_video.camera_buf_size = buf.length;

        if (ioctl(video_fd, VIDIOC_QBUF, &buf) != 0) {
            return ESP_FAIL;
        }
    }
    return ESP_OK;
}

esp_err_t app_video_register_frame_operation_cb(app_video_frame_operation_cb_t cb)
{
    app_camera_video.user_cb = cb;
    return ESP_OK;
}

static void video_stream_task(void *arg)
{
    int video_fd = *(int*)arg;

    while (1) {
        memset(&app_camera_video.v4l2_buf, 0, sizeof(app_camera_video.v4l2_buf));
        app_camera_video.v4l2_buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        app_camera_video.v4l2_buf.memory = app_camera_video.camera_mem_mode;

        if (ioctl(video_fd, VIDIOC_DQBUF, &app_camera_video.v4l2_buf) != 0) {
            continue;
        }

        int idx = app_camera_video.v4l2_buf.index;
        app_camera_video.user_cb(app_camera_video.camera_buffer[idx], idx,
                                  app_camera_video.camera_buf_hes,
                                  app_camera_video.camera_buf_ves,
                                  app_camera_video.camera_buf_size);

        if (ioctl(video_fd, VIDIOC_QBUF, &app_camera_video.v4l2_buf) != 0) {
            continue;
        }

        if (app_camera_video.video_task_delete) {
            int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            ioctl(video_fd, VIDIOC_STREAMOFF, &type);
            xSemaphoreGive(app_camera_video.video_stop_sem);
            vTaskDelete(NULL);
        }
    }
}

esp_err_t app_video_stream_task_start(int video_fd, int core_id)
{
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(video_fd, VIDIOC_STREAMON, &type) != 0) {
        return ESP_FAIL;
    }

    BaseType_t ret = xTaskCreatePinnedToCore(video_stream_task, "video_task", VIDEO_TASK_STACK_SIZE, &video_fd, VIDEO_TASK_PRIORITY, &app_camera_video.video_stream_task_handle, core_id);
    if (ret != pdPASS) {
        ioctl(video_fd, VIDIOC_STREAMOFF, &type);
        return ESP_FAIL;
    }
    return ESP_OK;
}
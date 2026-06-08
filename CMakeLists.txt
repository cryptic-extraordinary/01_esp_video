idf_component_register(SRCS "main.c" "app_video.c" "motion_detector.c" "color_detector.c"
                    INCLUDE_DIRS "."
                    REQUIRES esp_video bsp lvgl)
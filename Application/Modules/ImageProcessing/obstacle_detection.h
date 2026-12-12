#ifndef OBSTACLE_DETECTION_H
#define OBSTACLE_DETECTION_H

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>

#ifndef IMAGE_WIDTH
#define IMAGE_WIDTH   320
#define IMAGE_HEIGHT  240
#endif

/* Vùng quét (hàng ảnh). Vật cản xuất hiện ở khoảng 55..90, vạch sát đáy nên dừng ở V_BOT. */
#define OBS_V_TOP        50
#define OBS_V_BOT        100
#define OBS_FLOOR_LO     45     /* dải tìm mép xa của sân */
#define OBS_FLOOR_HI     95

#define OBS_WIN_HALF     40     /* nửa cửa sổ trung bình cục bộ (px) */
#define OBS_RATIO_PCT    72     /* tối khi pixel < 72% trung bình cục bộ (không phụ thuộc độ sáng tuyệt đối) */
#define OBS_MIN_ABS_DIFF 4      /* và tối hơn tối thiểu 4 mức xám (chống nhiễu cảnh rất tối) */
#define OBS_MIN_PX       6
#define OBS_MAX_PX       60
#define OBS_TRACK_TOL_PX 3
#define OBS_MIN_ROWS     5
#define OBS_MAX_ROWS     30
#define OBS_ASPECT_PCT   35     /* rows >= 35% * width */
#define OBS_MIN_DEPTH    5      /* độ sâu tối trung bình mỗi hàng */
#define OBS_FLOOR_MARGIN 4      /* chân vật cản phải thấp hơn mép sân >= 4 hàng */
#define OBS_DEAD_PX      20     /* |u - 160| < 20: quá gần trục camera, không đủ tin để chọn phía */
#define OBS_DOMINANCE_X10 15    /* ứng viên mạnh nhất phải hơn phía đối diện >= 1.5 lần */

typedef enum
{
    OBSTACLE_NONE = 0,   /* không thấy gì */
    OBSTACLE_LEFT,
    OBSTACLE_RIGHT,
    OBSTACLE_UNSURE      /* thấy nhưng không đủ tin (gần trục, hai phía mâu thuẫn) */
} obstacle_side_t;

obstacle_side_t detect_obstacle(const uint8_t *image);

#endif

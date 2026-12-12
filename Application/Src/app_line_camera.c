/**
  ******************************************************************************
  * @file    app_line_camera.c
  * @brief   Provide code for Line Camera running mode
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 Dang Cao Minh <dangcaominhheo@gmail.com>
  * SPDX-License-Identifier: Apache-2.0
  *
  ******************************************************************************
  */

#include "main.h"
#include "sys_mode.h"
#include "app_line_camera.h"
#include "camera.h"
#include "usb_video.h"
#include "image_processing.h"
#include "yuy2_graphic.h"
#include "obstacle_detection.h"
#include "tb6612fng.h"
#include "pid.h"
#include "arm_math.h"
#include <stdio.h>

#define RAD_TO_DEG 57.2957795F

#define LINE_CAMERA_SAMPLETIME_S 0.01F
#define LINE_CAMERA_BASE_DUTY 60.0F
#define LINE_CAMERA_STEER_LIMIT 60.0F

extern uint8_t ycbcr_buffer[IMAGE_SIZE];
extern sys_run_mode_t run_mode;

static struct pid_controller steering_pid;

const struct sys_mode_api line_camera_api =
{
    .init = line_camera_init,
    .run = line_camera_run,
    .stop = line_camera_stop
};


static int line_camera_init()
{
    tb6612fng_init();

    if (pid_init(&steering_pid,
        2.0F, 1.2F, 0.1F,
        LINE_CAMERA_SAMPLETIME_S,
        -LINE_CAMERA_STEER_LIMIT,
        LINE_CAMERA_STEER_LIMIT) != 0)
    {
        return -1;
    }

    return camera_init_yuy2();
}

static void line_camera_run()
{
    static uint32_t last = 0U;

    if (HAL_GetTick() - last < LINE_CAMERA_SAMPLETIME_S * 1000.0F)
    {
        return;
    }
    last = HAL_GetTick();

    get_yuy2(ycbcr_buffer);
    yuy2_to_grayscale(ycbcr_buffer, gray);

    obstacle_side_t side = detect_obstacle(gray);
    const char *side_txt = (side == OBSTACLE_LEFT)  ? "LEFT"  :
                           (side == OBSTACLE_RIGHT) ? "RIGHT" : "NONE";

    yuy2_draw_text(ycbcr_buffer, 10, 200, side_txt, 2, 81, 90, 240);


    // branch_choice = (side == OBSTACLE_LEFT) ? BRANCH_RIGHT : BRANCH_LEFT;

    // // Calculate line error for the selected branch.
    // float e_y;
    // float e_phi;
    // if (calculate_line_error(gray, &e_y, &e_phi))
    // {
    //     printf("Line not found in lower ROI\r\n");
    //     pid_reset(&steering_pid);
    //     tb6612fng_brake();
    //     run_mode = SYS_MODE_STOPPED;
    //     return;
    // }

    // printf("e_y=%.2f mm, e_phi=%.2f deg\r\n", e_y, e_phi * RAD_TO_DEG);
    // float steering;
    // float control_error = e_y - 2.0F * arm_sin_f32(e_phi);
    // printf("Real control error=%.2f\r\n", control_error);

    // if (pid_update(&steering_pid, 0.0F, control_error, &steering))
    // {
    //     printf("Cannot update PID\r\n");
    //     return;
    // }

    // float left_duty = LINE_CAMERA_BASE_DUTY + steering;
    // float right_duty = LINE_CAMERA_BASE_DUTY - steering;

    // left_duty = pid_clamp(left_duty, 0.0F, 100.0F);
    // right_duty = pid_clamp(right_duty, 0.0F, 100.0F);

    // printf("Left duty=%.2f, Right duty=%.2f\r\n", left_duty, right_duty);
    // tb6612fng_standby();
    // tb6612fng_set_direction(MOTOR_ALL, MOTOR_FORWARD);
    // tb6612fng_set_speed(MOTOR_LEFT, left_duty);
    // tb6612fng_set_speed(MOTOR_RIGHT, right_duty);
    // tb6612fng_enable();

    //grayscale_to_yuy2(gray, ycbcr_buffer);

    SCB_CleanDCache_by_Addr((uint32_t*)ycbcr_buffer, IMAGE_SIZE);

    if (usb_video_is_busy())
    {
        return;
    }

    usb_set_buffer(ycbcr_buffer, IMAGE_SIZE);
    usb_send_frame();
}

static void line_camera_stop()
{
    camera_stop();
    tb6612fng_stop();
    pid_reset(&steering_pid);
}

/**
  ******************************************************************************
  * @file    app_line_sensor.c
  * @brief   Provide code for Line Sensor running mode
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
#include "app_line_sensor.h"
#include "itr20001.h"
#include "tb6612fng.h"
#include "usb_video.h"
#include "camera.h"
#include "image_processing.h"
#include "obstacle_detection.h"
#include "pid.h"
#include "tusb.h"
#include <stdbool.h>
#include <stdio.h>

#define LINE_SENSOR_SAMPLETIME_S  0.005F
#define LINE_SENSOR_BASE_DUTY     50.0F
#define LINE_SENSOR_STEER_LIMIT   80.0F

extern uint8_t gray[PIXELS];
extern uint8_t ycbcr_buffer[IMAGE_SIZE];
extern sys_run_mode_t run_mode;
static uint16_t adc_buffer[SENSOR_NUM];
static line_sensor_error_t line_error;
static struct pid_controller steering_pid;


const struct sys_mode_api line_sensor_api =
{
    .init = app_line_sensor_init,
    .run = app_line_sensor_run,
    .stop = app_line_sensor_stop
};

static int app_line_sensor_init(void)
{
    tb6612fng_init();

    if (camera_init_yuy2() != 0)
    {
        return -1;
    }

    if (pid_init(&steering_pid, 2.0F, 1.2F, 0.15F,
                 LINE_SENSOR_SAMPLETIME_S,
                 -LINE_SENSOR_STEER_LIMIT,
                 LINE_SENSOR_STEER_LIMIT) != 0)
    {
        camera_stop();
        return -1;
    }

    if (line_sensor_init() != HAL_OK)
    {
        camera_stop();
        return -1;
    }

    return 0;
}

extern line_sensor_branch_t selected_branch;

static void app_line_sensor_run(void)
{
    static uint32_t last = 0U;
    if (HAL_GetTick() - last < LINE_SENSOR_SAMPLETIME_S * 1000.0F)
    {
        return;
    }

    last = HAL_GetTick();

    get_yuy2(ycbcr_buffer);
    yuy2_to_grayscale(ycbcr_buffer, gray);

    obstacle_side_t side = detect_obstacle(gray);

    if (side == OBSTACLE_LEFT)
    {
        selected_branch = LINE_SENSOR_BRANCH_RIGHT;
        HAL_GPIO_WritePin(LED3_GPIO_Port, LED3_Pin, GPIO_PIN_SET);
    }
    else if (side == OBSTACLE_RIGHT)
    {
        selected_branch = LINE_SENSOR_BRANCH_LEFT;
        HAL_GPIO_WritePin(LED3_GPIO_Port, LED3_Pin, GPIO_PIN_RESET);
    }


    if (line_sensor_read(adc_buffer) != HAL_OK)
    {
        return;
    }
    

    if (line_sensor_calculate_error(adc_buffer, &line_error) != 0)
    {
        pid_reset(&steering_pid);
        tb6612fng_brake();
        tb6612fng_stop();
        return;
    }

    float steering;
    if (pid_update(&steering_pid, 0.0F, line_error.e_y, &steering) != 0)
    {
        return;
    }

    float left_duty = LINE_SENSOR_BASE_DUTY + steering;
    float right_duty = LINE_SENSOR_BASE_DUTY - steering;

    left_duty = pid_clamp(left_duty, 0.0F, 100.0F);
    right_duty = pid_clamp(right_duty, 0.0F, 100.0F);

    tb6612fng_standby();
    tb6612fng_set_direction(MOTOR_ALL, MOTOR_FORWARD);
    tb6612fng_set_speed(MOTOR_LEFT, left_duty);
    tb6612fng_set_speed(MOTOR_RIGHT, right_duty);
    tb6612fng_enable();

    SCB_CleanDCache_by_Addr((uint32_t*)ycbcr_buffer, IMAGE_SIZE);
}

static void app_line_sensor_stop(void)
{
    camera_stop();
    line_sensor_stop();
    tb6612fng_stop();
    pid_reset(&steering_pid);
}
/**
  ******************************************************************************
  * @file    app_normal_mode.c
  * @brief   Provide code for normal mode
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
#include "app_normal_mode.h"
#include "image_processing.h"
#include "obstacle_detection.h"
#include "pid.h"
#include "camera.h"
#include "tb6612fng.h"
#include "itr20001.h"
#include <math.h>
#include <stdio.h>

#define SAMPLETIME_S  0.002F
#define BASE_DUTY     100.0F
#define STEER_LIMIT   120.0F
#define START_FRAMES 8
#define CONFIRM_FRAMES 5
#define USE_DARK_MAGIC 1

extern uint8_t gray[PIXELS];
extern uint8_t ycbcr_buffer[IMAGE_SIZE];
extern sys_run_mode_t run_mode;
static uint16_t adc_buffer[SENSOR_NUM];
static struct pid_controller steering_pid;
static line_sensor_error_t line_error;
line_sensor_branch_t selected_branch = LINE_SENSOR_BRANCH_LEFT;

static line_sensor_branch_t decide_branch_at_start(void);

const struct sys_mode_api normal_mode_api =
{
    .init = normal_mode_init,
    .run = normal_mode_run,
    .stop = normal_mode_stop
};

static int normal_mode_init()
{
     tb6612fng_init();

    if (camera_init_yuy2() != 0)
    {
        return -1;
    }

    if (pid_init(&steering_pid, 4.0F, 2.0F, 0.3F,
                 SAMPLETIME_S,
                 -STEER_LIMIT,
                 STEER_LIMIT) != 0)
    {
        camera_stop();
        return -1;
    }

    if (line_sensor_init() != HAL_OK)
    {
        camera_stop();
        return -1;
    }

    selected_branch = decide_branch_at_start();
    if (selected_branch == LINE_SENSOR_BRANCH_LEFT)
    {
        HAL_GPIO_WritePin(LED3_GPIO_Port, LED3_Pin, 1);
    }

    return 0;
}

static line_sensor_branch_t decide_branch_at_start(void)
{
    int right = 0;
    for (int i = 0; i < START_FRAMES; i++)
    {
        get_yuy2(ycbcr_buffer);                  /* phải chờ frame mới, tuỳ driver của bạn */
        yuy2_to_grayscale(ycbcr_buffer, gray);
        if (detect_obstacle(gray) == OBSTACLE_RIGHT) right++;
        HAL_Delay(35);
    }

    /* thấy vật ở phải -> đi nhánh trái, ngược lại đi nhánh phải */
    return (2 * right >= START_FRAMES) ? LINE_SENSOR_BRANCH_LEFT
                                       : LINE_SENSOR_BRANCH_RIGHT;
}

int counter = 0;

static void normal_mode_run()
{
    static uint32_t last = 0U;
    if (HAL_GetTick() - last < SAMPLETIME_S * 1000.0F)
    {
        return;
    }

    last = HAL_GetTick();


    if (line_sensor_read(adc_buffer) != HAL_OK)
    {
        return;
    }

     if (line_sensor_calculate_error(adc_buffer, &line_error) != 0)
    {
        pid_reset(&steering_pid);
        tb6612fng_brake();
        tb6612fng_stop();
        run_mode = SYS_MODE_STOPPED;
        return;
    }

    float steering;
    if (pid_update(&steering_pid, 0.0F, line_error.e_y, &steering) != 0)
    {
        return;
    }

    float left_duty = BASE_DUTY + steering;
    float right_duty = BASE_DUTY - steering;

    left_duty = pid_clamp(left_duty, -100.0F, 100.0F);
    right_duty = pid_clamp(right_duty, -100.0F, 100.0F);

    tb6612fng_set_direction(MOTOR_LEFT, (left_duty < 0.0F) ? MOTOR_REVERSE : MOTOR_FORWARD);
    tb6612fng_set_direction(MOTOR_RIGHT,(right_duty < 0.0F) ? MOTOR_REVERSE : MOTOR_FORWARD);
    tb6612fng_standby();
    tb6612fng_set_speed(MOTOR_LEFT, fabsf(left_duty));
    tb6612fng_set_speed(MOTOR_RIGHT, fabsf(right_duty));
    tb6612fng_enable();
    
#if (USE_DARK_MAGIC == 0)
    get_yuy2(ycbcr_buffer);
    yuy2_to_grayscale(ycbcr_buffer, gray);

    obstacle_side_t side = detect_obstacle(gray);

    if (side == OBSTACLE_LEFT)
    {
        counter--;
        if(counter >= 0)
        {
            counter = 0;
        }
        if (counter == -CONFIRM_FRAMES)
        {
            selected_branch = LINE_SENSOR_BRANCH_RIGHT;
            HAL_GPIO_WritePin(LED3_GPIO_Port, LED3_Pin, GPIO_PIN_RESET);
            counter = 0;
        }
    }
    else if (side == OBSTACLE_RIGHT)
    {
        counter++;
        if (counter <= 0)
        {
            counter = 0;
        }
        if (counter == CONFIRM_FRAMES)
        {
            selected_branch = LINE_SENSOR_BRANCH_LEFT;
            HAL_GPIO_WritePin(LED3_GPIO_Port, LED3_Pin, GPIO_PIN_SET);
            counter = 0;
        }
    }
    else
    {
        counter = 0;
    }
#endif
}

static void normal_mode_stop()
{
    camera_stop();
    tb6612fng_stop();
    pid_reset(&steering_pid);
}
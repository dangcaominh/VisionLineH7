/**
  ******************************************************************************
  * @file    itr20001.c
  * @brief   Provide driver code to read ITR20001/T line sensor
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 Dang Cao Minh <dangcaominhheo@gmail.com>
  * SPDX-License-Identifier: Apache-2.0
  *
  ******************************************************************************
  */

#include "main.h"
#include <stdint.h>
#include <stdbool.h>
#include "itr20001.h"

extern ADC_HandleTypeDef hadc1;
uint16_t adc_value[SENSOR_NUM] __attribute__((aligned(32), section(".ahb_sram")));
static const uint16_t sensor_min[SENSOR_NUM] = {19190U, 16024U, 11229U, 18147U, 14321U};
static const uint16_t sensor_max[SENSOR_NUM] = { 63456U, 63164U, 63152U, 63582U, 63143U };


#define LINE_SENSOR_BRANCH_GROUP_THRESHOLD 0.7F
#define LINE_SENSOR_BRANCH_RELEASE_THRESHOLD 0.25F
#define LINE_SENSOR_BRANCH_RELEASE_SAMPLES 3U
#define LINE_SENSOR_BRANCH_HOLD_SAMPLES 50U

static volatile bool adc_complete = false;
static bool branch_tracking = false;
static uint8_t branch_release_count = 0U;
static uint8_t branch_hold_count = 0U;
static line_sensor_branch_t tracked_branch = LINE_SENSOR_BRANCH_NONE;
static float tracked_branch_position = 0.0F;
static bool tracked_branch_position_valid = false;

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc == &hadc1)
    {
        adc_complete = true;
    }
}

/**
 * @brief Start one DMA transfer for the line-sensor ADC.
 * @return HAL status returned by `HAL_ADC_Start_DMA`.
 */
HAL_StatusTypeDef line_sensor_init(void)
{
    branch_tracking = false;
    branch_release_count = 0U;
    branch_hold_count = 0U;
    tracked_branch = LINE_SENSOR_BRANCH_NONE;
    tracked_branch_position_valid = false;
    SCB_InvalidateDCache_by_Addr((uint32_t *)adc_value, sizeof(adc_value));
    return HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_value, SENSOR_NUM);
}

/**
 * @brief Copy the completed ADC sample set to the caller's buffer.
 * @param buffer Destination buffer for `SENSOR_NUM` samples.
 * @return `HAL_OK` after a completed transfer, or `HAL_BUSY` while the
 *         current transfer is still running.
 */
HAL_StatusTypeDef line_sensor_read(uint16_t *buffer)
{
    if (adc_complete)
    {
        SCB_InvalidateDCache_by_Addr((uint32_t *)adc_value, sizeof(adc_value));
        adc_complete = false;

        for (int i = 0; i < SENSOR_NUM; i++)
        {
            buffer[i] = adc_value[i];
        }

        return HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_value, SENSOR_NUM);
    }

    return HAL_BUSY;
}

extern line_sensor_branch_t selected_branch;

/**
 * @brief Follow a selected branch at an intersection, otherwise follow the
 *        weighted center of all active sensors.
 * @param adc ADC values from all five sensors.
 * @param error Output line errors..
 * @return 0 if a line is detected, -1 if no sensor sees the line.
 */
int line_sensor_calculate_error(uint16_t* adc, line_sensor_error_t* error)
{
    float weights[SENSOR_NUM];
    float total_weight = 0.0F;
    float weighted_position = 0.0F;
    float left_weight = 0.0F;
    float right_weight = 0.0F;

    for (int i = 0; i < SENSOR_NUM; i++)
    {
        weights[i] = ((float)sensor_max[i] - (float)adc[i]) /
                     ((float)sensor_max[i] - (float)sensor_min[i]);

        if (weights[i] < 0.0F)
        {
            weights[i] = 0.0F;
        }
        else if (weights[i] > 1.0F)
        {
            weights[i] = 1.0F;
        }

        total_weight += weights[i];
        weighted_position += (float)(2 - i) * (float)SENSOR_SPACING * weights[i];

        if (i <= 1)
        {
            left_weight += weights[i];
        }
        else if (i >= 3)
        {
            right_weight += weights[i];
        }
    }

    if (total_weight < 0.20F)
    {
        error->e_y = 0;
        error->e_phi = 0;
        return -1;
    }

    if (!branch_tracking &&
        selected_branch != LINE_SENSOR_BRANCH_NONE &&
        left_weight >= LINE_SENSOR_BRANCH_GROUP_THRESHOLD &&
        right_weight >= LINE_SENSOR_BRANCH_GROUP_THRESHOLD)
    {
        branch_tracking = true;
        tracked_branch = selected_branch;
        branch_release_count = 0U;
        branch_hold_count = LINE_SENSOR_BRANCH_HOLD_SAMPLES;
        tracked_branch_position_valid = false;
        if (tracked_branch == LINE_SENSOR_BRANCH_LEFT)
        {
            HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin, GPIO_PIN_SET);
        }
    }

    if (branch_tracking)
    {
        if (left_weight < LINE_SENSOR_BRANCH_RELEASE_THRESHOLD &&
            right_weight < LINE_SENSOR_BRANCH_RELEASE_THRESHOLD)
        {
            if (branch_release_count < LINE_SENSOR_BRANCH_RELEASE_SAMPLES)
            {
                branch_release_count++;
            }
            if (branch_release_count >= LINE_SENSOR_BRANCH_RELEASE_SAMPLES &&
                branch_hold_count == 0U)
            {
                branch_tracking = false;
                tracked_branch = LINE_SENSOR_BRANCH_NONE;
                tracked_branch_position_valid = false;
            }
        }
        else
        {
            branch_release_count = 0U;
        }
    }

    if (branch_hold_count > 0U &&
        (tracked_branch == LINE_SENSOR_BRANCH_LEFT ||
         tracked_branch == LINE_SENSOR_BRANCH_RIGHT))
    {
        const int first_sensor =
            (tracked_branch == LINE_SENSOR_BRANCH_LEFT) ? 0 : 4;
        const int last_sensor =
            (tracked_branch == LINE_SENSOR_BRANCH_LEFT) ? 0 : 4;
        float branch_weight = 0.0F;
        float branch_position = 0.0F;

        for (int i = first_sensor; i <= last_sensor; i++)
        {
            branch_weight += weights[i];
            branch_position += (float)(2 - i) * (float)SENSOR_SPACING * weights[i];
        }

        if (branch_weight >= 0.20F)
        {
            weighted_position = branch_position;
            total_weight = branch_weight;
            tracked_branch_position = branch_position / branch_weight;
            tracked_branch_position_valid = true;
        }
        else if (tracked_branch_position_valid)
        {
            weighted_position = tracked_branch_position;
            total_weight = 1.0F;
        }

        branch_hold_count--;
    }

    error->e_y = weighted_position / total_weight;
    error->e_phi = 0;
    return 0;
}

/**
 * @brief Stop the line-sensor ADC DMA transfer.
 * @return HAL status returned by `HAL_ADC_Stop_DMA`.
 */
HAL_StatusTypeDef line_sensor_stop(void)
{
    return HAL_ADC_Stop_DMA(&hadc1);
}



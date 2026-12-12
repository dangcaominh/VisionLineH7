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
static const uint16_t sensor_min[SENSOR_NUM] = {3092U, 22416U, 25172U, 22995U, 25986U};
static const uint16_t sensor_max[SENSOR_NUM] = {63456U, 62931U, 62918U, 63271U, 63080U};

#define LINE_SENSOR_BRANCH_GROUP_THRESHOLD 0.65F

static volatile bool adc_complete = false;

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
            right_weight += weights[i];
        }
        else if (i >= 3)
        {
            left_weight += weights[i];
        }
    }

    if (total_weight < 0.20F)
    {
        error->e_y = 0;
        error->e_phi = 0;
        return -1;
    }

    if (selected_branch != LINE_SENSOR_BRANCH_NONE && 
        left_weight >= LINE_SENSOR_BRANCH_GROUP_THRESHOLD &&
        right_weight >= LINE_SENSOR_BRANCH_GROUP_THRESHOLD)
    {
        const int first_sensor = (selected_branch == LINE_SENSOR_BRANCH_LEFT) ? 0 : 3;
        const int last_sensor = (selected_branch == LINE_SENSOR_BRANCH_LEFT) ? 1 : 4;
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
        }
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



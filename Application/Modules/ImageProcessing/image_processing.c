/**
  ******************************************************************************
  * @file    image_processing.c
  * @brief   Provide code to convert YUY2 image to suitable format for line detection
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 Dang Cao Minh <dangcaominhheo@gmail.com>
  * SPDX-License-Identifier: Apache-2.0
  *
  ******************************************************************************
  */

#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "image_processing.h"
#include "arm_math.h"

branch_t branch_choice = BRANCH_NONE;
uint8_t gray[PIXELS];
extern DMA_HandleTypeDef hdma_memtomem_dma1_stream1;

static const float homography[3][3] = {
    {   -0.7192602F,   -0.0000000F,    115.08163F },
    {   -0.0035891F,    0.1385012F,   -229.40788F },
    {   -0.0001892F,   -0.0186956F,      1.00000F }
};

static arm_matrix_instance_f32 homography_matrix = {
    .numRows = 3,
    .numCols = 3,
    .pData = &homography[0][0]
};

void get_yuy2(uint8_t* buffer)
{
    camera_capture();
    uint8_t* ptr = camera_get_image();
    if (ptr == NULL)
    {
        return;
    }

    SCB_InvalidateDCache_by_Addr((uint32_t*)ptr, IMAGE_SIZE);
    SCB_CleanInvalidateDCache_by_Addr((uint32_t*)buffer, IMAGE_SIZE);

    if (HAL_DMA_Start(&hdma_memtomem_dma1_stream1, (uint32_t)ptr, (uint32_t)buffer, IMAGE_SIZE / sizeof(uint32_t)) != HAL_OK)
    {
        return;
    }

    if (HAL_DMA_PollForTransfer(&hdma_memtomem_dma1_stream1, HAL_DMA_FULL_TRANSFER, 100U) != HAL_OK)
    {
        HAL_DMA_Abort(&hdma_memtomem_dma1_stream1);
        return;
    }

    SCB_InvalidateDCache_by_Addr((uint32_t*)buffer, IMAGE_SIZE);
}


void yuy2_to_grayscale(const uint8_t *src, uint8_t *dst)
{
    for (uint32_t pixel = 0U; pixel < PIXELS; pixel += 2U)
    {
        const uint32_t source_index = pixel * 2U;
        dst[pixel] = src[source_index];
        dst[pixel + 1U] = src[source_index + 2U];
    }
}

void grayscale_to_yuy2(const uint8_t *src, uint8_t *dst)
{
    for (uint32_t pixel = 0U; pixel < PIXELS; pixel += 2U)
    {
        const uint32_t destination_index = pixel * 2U;
        dst[destination_index] = src[pixel];
        dst[destination_index + 1U] = 128U;
        dst[destination_index + 2U] = src[pixel + 1U];
        dst[destination_index + 3U] = 128U;
    }
}


bool pixel_to_ground(float u, float v, float *x, float *y)
{
    float p[3] = { u, v, 1.0F };
    float q[3];
    arm_mat_vec_mult_f32(&homography_matrix, p, q);

    if (fabsf(q[2]) <= 1.0e-4F)
    {
        return false;
    }

    *x = q[0] / q[2];
    *y = q[1] / q[2];
    return true;
}

/* Otsu trên dải hàng [v_top, v_bot], ảnh grayscale 8-bit */
uint8_t otsu_strip(const uint8_t *img, uint32_t v_top, uint32_t v_bot)
{
    uint32_t hist[256] = {0};

    for (uint32_t v = v_top; v <= v_bot; v++)
    {
        const uint8_t *row = &img[v * IMAGE_WIDTH];
        for (uint32_t u = 0U; u < IMAGE_WIDTH; u++)
        {
            hist[row[u]]++;
        }
    }

    const uint32_t total = (v_bot - v_top + 1U) * IMAGE_WIDTH;

    float sum_all = 0.0F;
    for (uint32_t t = 0U; t < 256U; t++)
    {
        sum_all += (float)t * (float)hist[t];
    }

    float sum_b = 0.0F;
    uint32_t w_b = 0U;
    float best_var = -1.0F;
    uint8_t best_t = 0U;

    for (uint32_t t = 0U; t < 256U; t++)
    {
        w_b += hist[t];
        if (w_b == 0U) continue;

        const uint32_t w_f = total - w_b;
        if (w_f == 0U) break;

        sum_b += (float)t * (float)hist[t];

        const float m_b = sum_b / (float)w_b;
        const float m_f = (sum_all - sum_b) / (float)w_f;
        const float d = m_b - m_f;
        const float var = (float)w_b * (float)w_f * d * d;

        if (var > best_var)
        {
            best_var = var;
            best_t = (uint8_t)t;
        }
    }

    return best_t;
}

/* Calculate the Otsu threshold for rows row_top through the bottom of the image. */
uint8_t calculate_otsu_threshold(const uint8_t *image, uint32_t row_top)
{
    uint32_t histogram[256] = {0};
    const uint32_t start_idx = row_top * IMAGE_WIDTH;
    const uint32_t end_idx = IMAGE_HEIGHT * IMAGE_WIDTH;
    const uint32_t total_pixels = end_idx - start_idx;

    uint64_t sum_total = 0;
    for (uint32_t i = start_idx; i < end_idx; i++)
    {
        uint8_t val = image[i];
        histogram[val]++;
        sum_total += val;
    }

    uint32_t weight_bg = 0;
    uint64_t sum_bg = 0;
    float max_variance = 0.0F;
    uint8_t best_threshold = LINE_PIXEL_THRESHOLD;

    for (uint32_t t = 0; t < 256; t++)
    {
        weight_bg += histogram[t];
        if (weight_bg == 0)
        {
            continue;
        }

        uint32_t weight_fg = total_pixels - weight_bg;
        if (weight_fg == 0)
        {
            break;
        }

        sum_bg += (uint64_t)t * histogram[t];

        float mean_bg = (float)sum_bg / (float)weight_bg;
        float mean_fg = (float)(sum_total - sum_bg) / (float)weight_fg;
        float diff = mean_bg - mean_fg;

        float variance = (float)weight_bg * (float)weight_fg * diff * diff;

        if (variance > max_variance)
        {
            max_variance = variance;
            best_threshold = (uint8_t)t;
        }
    }

    float normalized_variance = max_variance / ((float)total_pixels * (float)total_pixels);
    if (normalized_variance < OTSU_MIN_CONTRAST_VARIANCE)
    {
        return LINE_PIXEL_THRESHOLD;
    }

    return best_threshold;
}

int calculate_line_error(const uint8_t *image, float *e_y, float *e_phi)
{
    const uint32_t upper_top = ROI_TOP;
    const uint32_t upper_bottom = ROI_TOP + ((IMAGE_HEIGHT - ROI_TOP) / 2U);
    const uint32_t lower_bottom = IMAGE_HEIGHT;

    float upper_sx = 0.0F, upper_sy = 0.0F;
    float lower_sx = 0.0F, lower_sy = 0.0F;
    uint32_t upper_count = 0U, lower_count = 0U;

    const uint8_t threshold = calculate_otsu_threshold(image, ROI_TOP);

    for (uint32_t v = upper_top; v < lower_bottom; v++)
    {
        const uint8_t *row = &image[v * IMAGE_WIDTH];

        int32_t first = -1;
        int32_t last = -1;
        uint32_t cnt = 0U;
        uint32_t sum_u = 0U;

        for (uint32_t u = 0U; u < IMAGE_WIDTH; u++)
        {
            if (row[u] < threshold)
            {
                if (first < 0)
                {
                    first = (int32_t)u;
                }
                last = (int32_t)u;
                cnt++;
                sum_u += u;
            }
        }

        if (cnt < MIN_ROW_PIXELS)
        {
            continue;
        }

        float x, y;
        bool ok;

        if (branch_choice == BRANCH_LEFT)
        {
            ok = pixel_to_ground((float)first, (float)v, &x, &y);
            if (ok)
            {
                x += LINE_HALF_WIDTH_MM;
            }
        }
        else if (branch_choice == BRANCH_RIGHT)
        {
            ok = pixel_to_ground((float)(last + 1), (float)v, &x, &y);
            if (ok)
            {
                x -= LINE_HALF_WIDTH_MM;
            }
        }
        else
        {
            ok = pixel_to_ground((float)sum_u / (float)cnt, (float)v, &x, &y);
        }

        if (!ok)
        {
            continue;
        }

        if (v < upper_bottom)
        {
            upper_sx += x;
            upper_sy += y;
            upper_count++;
        }
        else
        {
            lower_sx += x;
            lower_sy += y;
            lower_count++;
        }
    }

    if (upper_count == 0U || lower_count == 0U)
    {
        return 1;
    }

    const float upper_x = upper_sx / (float)upper_count;
    const float upper_y = upper_sy / (float)upper_count;
    const float lower_x = lower_sx / (float)lower_count;
    const float lower_y = lower_sy / (float)lower_count;

    const float dx = upper_x - lower_x;
    const float dy = upper_y - lower_y;

    *e_y = -lower_x;
    arm_atan2_f32(dx, dy, e_phi);

    return 0;
}


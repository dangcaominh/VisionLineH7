/**
  ******************************************************************************
  * @file    image_processing.h
  * @brief   Provide code to convert YUY2 image to suitable format for line detection
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 Dang Cao Minh <dangcaominhheo@gmail.com>
  * SPDX-License-Identifier: Apache-2.0
  *
  ******************************************************************************
  */

#ifndef IMAGE_PROCESSING_H
#define IMAGE_PROCESSING_H

#include <stdint.h>
#include "camera.h"
#include "main.h"

#define PIXELS (IMAGE_WIDTH * IMAGE_HEIGHT)
#define ROI_TOP 100
#define LINE_PIXEL_THRESHOLD 50U
#define OTSU_MIN_CONTRAST_VARIANCE 150.0F
#define LINE_HALF_WIDTH_MM  13.0F
#define MIN_ROW_PIXELS      3U

typedef enum
{
    BRANCH_NONE = 0,
    BRANCH_LEFT,
    BRANCH_RIGHT
} branch_t;

extern branch_t branch_choice;
extern uint8_t gray[PIXELS];

/* Otsu trên dải hàng [v_top, v_bot], ảnh grayscale 8-bit */
uint8_t otsu_strip(const uint8_t* img, uint32_t v_top, uint32_t v_bot);
void get_yuy2(uint8_t* buffer);
void yuy2_to_grayscale(const uint8_t* src, uint8_t* dst);
void grayscale_to_yuy2(const uint8_t *src, uint8_t *dst);
int calculate_line_error(const uint8_t* image, float* e_y, float* e_phi);
bool pixel_to_ground(float u, float v, float* x, float* y);

#endif
#ifndef YUY2_GRAPHIC_H
#define YUY2_GRAPHIC_H

#include <stdint.h>
#include "camera.h"
#include "main.h"

#define FONT_W        5
#define FONT_H        7
#define FONT_FIRST    32
#define FONT_LAST     126

/**
 * @brief To mau 1 pixel tai toa do (u, v) tren buffer dinh dang YUY2 (Y0 U Y1 V)
 */
void yuy2_set_pixel(uint8_t* yuy2, int32_t u, int32_t v, uint8_t y, uint8_t cb, uint8_t cr);

/**
 * @brief Ve cham tron ban kinh radius tai (cu, cv) tren buffer YUY2
 */
void yuy2_draw_circle(uint8_t* yuy2, int32_t cu, int32_t cv, int32_t radius, uint8_t y, uint8_t cb, uint8_t cr);

/**
 * @brief Ve doan thang noi (u0, v0) va (u1, v1) tren buffer YUY2 (Bresenham)
 */
void yuy2_draw_line(uint8_t* yuy2, int32_t u0, int32_t v0, int32_t u1, int32_t v1, uint8_t y, uint8_t cb, uint8_t cr);

/**
 * @brief Ve 1 ky tu ASCII tai (u, v) (goc tren-trai), phong to 'scale' lan
 */
void yuy2_draw_char(uint8_t* yuy2, int32_t u, int32_t v, char c, int32_t scale,
    uint8_t y, uint8_t cb, uint8_t cr);

/**
 * @brief Ve chuoi ky tu tai (u, v). Ho tro '\n' xuong dong, tu dong cat khi ra ngoai anh.
 */
void yuy2_draw_text(uint8_t* yuy2, int32_t u, int32_t v, const char* str, int32_t scale,
    uint8_t y, uint8_t cb, uint8_t cr);

#endif /* YUY2_GRAPHIC_H */
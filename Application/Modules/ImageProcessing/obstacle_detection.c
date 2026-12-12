#include "obstacle_detection.h"

#define MAX_TRACKS 16
#define CENTER_U   (IMAGE_WIDTH / 2)

typedef struct
{
    int16_t  a, b;       /* mép trái/phải đang theo dõi */
    uint16_t rows;       /* số hàng khớp */
    int16_t  v_base;     /* hàng thấp nhất (chân) */
    uint32_t dsum;       /* tổng độ tối */
    uint8_t  miss;       /* số hàng liên tiếp không khớp */
} track_t;

typedef struct
{
    uint32_t score_l, score_r;
    int      u_l, u_r;
} best_t;

/* Mép xa của sân: nơi độ sáng trung bình hàng tăng lên khi đi xuống (điểm bắt đầu dốc). */
static int floor_top(const uint8_t *img)
{
    uint32_t rs[OBS_FLOOR_HI + 5];
    for (int v = OBS_FLOOR_LO - 4; v <= OBS_FLOOR_HI + 4; v++)
    {
        uint32_t s = 0U;
        const uint8_t *row = &img[v * IMAGE_WIDTH];
        for (int u = 20; u < IMAGE_WIDTH - 20; u++) s += row[u];
        rs[v] = s;
    }
    int32_t sv[OBS_FLOOR_HI - OBS_FLOOR_LO];
    int32_t smax = 1;
    for (int v = OBS_FLOOR_LO; v < OBS_FLOOR_HI; v++)
    {
        int32_t below = (int32_t)(rs[v+1] + rs[v+2] + rs[v+3] + rs[v+4]);
        int32_t above = (int32_t)(rs[v-4] + rs[v-3] + rs[v-2] + rs[v-1]);
        sv[v - OBS_FLOOR_LO] = below - above;
        if (sv[v - OBS_FLOOR_LO] > smax) smax = sv[v - OBS_FLOOR_LO];
    }
    const int32_t thr = (smax * 4) / 10;
    for (int v = OBS_FLOOR_LO; v < OBS_FLOOR_HI; v++)
        if (sv[v - OBS_FLOOR_LO] >= thr) return v;
    return OBS_FLOOR_LO;
}

static void finish(const track_t *t, int ft, best_t *best)
{
    const int w = t->b - t->a + 1;
    if (t->rows < OBS_MIN_ROWS || t->rows > OBS_MAX_ROWS) return;
    if (t->v_base >= OBS_V_BOT - 2) return;                         /* dính mép dưới: là vạch */
    if ((int)t->rows * 100 < OBS_ASPECT_PCT * w) return;           /* dẹt quá */
    if (t->dsum < (uint32_t)(OBS_MIN_DEPTH * t->rows)) return;     /* quá nhạt */
    if (t->v_base < ft + OBS_FLOOR_MARGIN) return;                 /* chân nằm trên mép sân: là nền */

    const int uc2 = t->a + t->b;                                    /* 2 * tâm */
    if (uc2 > 2 * CENTER_U)
    {
        if (t->dsum > best->score_r) { best->score_r = t->dsum; best->u_r = uc2; }
    }
    else
    {
        if (t->dsum > best->score_l) { best->score_l = t->dsum; best->u_l = uc2; }
    }
}

obstacle_side_t detect_obstacle(const uint8_t *img)
{
    track_t act[MAX_TRACKS];
    int n_act = 0;
    best_t best = {0U, 0U, 0, 0};
    const int ft = floor_top(img);

    uint32_t pre[IMAGE_WIDTH + 1];
    uint8_t  dark[IMAGE_WIDTH];
    uint16_t depth_sum_run[IMAGE_WIDTH];  /* tái dùng làm bộ đệm độ tối */

    for (int v = OBS_V_BOT; v >= OBS_V_TOP; v--)
    {
        const uint8_t *row = &img[v * IMAGE_WIDTH];

        pre[0] = 0U;
        for (int u = 0; u < IMAGE_WIDTH; u++) pre[u + 1] = pre[u] + row[u];

        for (int u = 0; u < IMAGE_WIDTH; u++)
        {
            int l = u - OBS_WIN_HALF; if (l < 0) l = 0;
            int r = u + OBS_WIN_HALF; if (r >= IMAGE_WIDTH) r = IMAGE_WIDTH - 1;
            const int mean = (int)((pre[r + 1] - pre[l]) / (uint32_t)(r - l + 1));
            const int d = mean - (int)row[u];
            dark[u] = (uint8_t)(((int)row[u] * 100 < mean * OBS_RATIO_PCT) && (d >= OBS_MIN_ABS_DIFF));
            depth_sum_run[u] = (uint16_t)(d > 0 ? d : 0);
        }

        /* các đoạn tối của hàng này */
        int ra[MAX_TRACKS * 2], rb[MAX_TRACKS * 2], rd[MAX_TRACKS * 2];
        bool used[MAX_TRACKS * 2];
        int nr = 0;
        for (int u = 0; u < IMAGE_WIDTH; )
        {
            if (!dark[u]) { u++; continue; }
            const int a = u;
            uint32_t ds = 0U;
            while (u < IMAGE_WIDTH && dark[u]) { ds += depth_sum_run[u]; u++; }
            const int w = u - a;
            if (w >= OBS_MIN_PX && w <= OBS_MAX_PX && nr < MAX_TRACKS * 2)
            {
                ra[nr] = a; rb[nr] = u - 1; rd[nr] = (int)(ds / (uint32_t)w); used[nr] = false; nr++;
            }
        }

        /* ghép với track đang theo dõi */
        track_t nxt[MAX_TRACKS];
        int n_nxt = 0;
        for (int i = 0; i < n_act; i++)
        {
            track_t t = act[i];
            int hit = -1;
            for (int j = 0; j < nr; j++)
            {
                if (used[j]) continue;
                const bool cl = (ra[j] == 0), cr = (rb[j] == IMAGE_WIDTH - 1);
                const bool okl = (abs(ra[j] - t.a) <= OBS_TRACK_TOL_PX) || cl;
                const bool okr = (abs(rb[j] - t.b) <= OBS_TRACK_TOL_PX) || cr;
                if ((okl && okr) || ((okl || okr) && (cl || cr))) { hit = j; break; }
            }
            if (hit >= 0)
            {
                used[hit] = true;
                t.rows++; t.dsum += (uint32_t)rd[hit]; t.miss = 0;
                if (ra[hit] != 0 && rb[hit] != IMAGE_WIDTH - 1) { t.a = (int16_t)ra[hit]; t.b = (int16_t)rb[hit]; }
                if (n_nxt < MAX_TRACKS) nxt[n_nxt++] = t;
            }
            else
            {
                t.miss++;
                if (t.miss <= 1U) { if (n_nxt < MAX_TRACKS) nxt[n_nxt++] = t; }
                else finish(&t, ft, &best);
            }
        }
        for (int j = 0; j < nr; j++)
        {
            if (used[j] || n_nxt >= MAX_TRACKS) continue;
            track_t t = { (int16_t)ra[j], (int16_t)rb[j], 1U, (int16_t)v, (uint32_t)rd[j], 0U };
            nxt[n_nxt++] = t;
        }
        for (int i = 0; i < n_nxt; i++) act[i] = nxt[i];
        n_act = n_nxt;
    }
    for (int i = 0; i < n_act; i++) finish(&act[i], ft, &best);

    if (best.score_l == 0U && best.score_r == 0U) return OBSTACLE_NONE;

    const bool right = best.score_r >= best.score_l;
    const uint32_t s0 = right ? best.score_r : best.score_l;
    const uint32_t so = right ? best.score_l : best.score_r;
    const int uc2 = right ? best.u_r : best.u_l;

    if (so != 0U && s0 * 10U < (uint32_t)OBS_DOMINANCE_X10 * so) return OBSTACLE_UNSURE;
    if (abs(uc2 - 2 * CENTER_U) < 2 * OBS_DEAD_PX) return OBSTACLE_UNSURE;
    return right ? OBSTACLE_RIGHT : OBSTACLE_LEFT;
}
/*
 * XU4 - Procedural Ultima IV cloth map renderer
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Generates a stylized cloth map of Britannia from the 256x256 world terrain
 * grid: slate-blue seas with stippled coastal shallows, dark-ink shorelines,
 * olive meadows and woods, cream foothills with sketched terracotta mountains,
 * pale rivers, miniature castles/towns/bridges, the seven cloth-map moongates,
 * a parchment title cartouche and a 16-point compass rose.
 */

#include "clothmap.h"
#include "image32.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace {

static const int GRID = 256;
static const float PI_F = 3.14159265358979323846f;

struct Col {
    float r, g, b;
};

static inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

static inline float smoothstep(float e0, float e1, float x) {
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline Col mixCol(Col a, Col b, float t) {
    t = clampf(t, 0.0f, 1.0f);
    return { lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t) };
}

static inline uint8_t toByte(float v) {
    int iv = (int)(v + 0.5f);
    if (iv < 0) return 0;
    if (iv > 255) return 255;
    return (uint8_t)iv;
}

static inline uint32_t hash2(int x, int y, uint32_t seed = 0) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline float hash01(int x, int y, uint32_t seed = 0) {
    return (hash2(x, y, seed) & 0x00ffffffu) * (1.0f / 16777216.0f);
}

static float vnoise(float x, float y, uint32_t seed = 0) {
    int xi = (int)floorf(x);
    int yi = (int)floorf(y);
    float xf = x - xi;
    float yf = y - yi;
    float u = xf * xf * (3.0f - 2.0f * xf);
    float v = yf * yf * (3.0f - 2.0f * yf);
    float a = hash01(xi,     yi,     seed);
    float b = hash01(xi + 1, yi,     seed);
    float c = hash01(xi,     yi + 1, seed);
    float d = hash01(xi + 1, yi + 1, seed);
    return lerpf(lerpf(a, b, u), lerpf(c, d, u), v);
}

static float fbm2(float x, float y, uint32_t seed = 0) {
    return 0.65f * vnoise(x, y, seed) +
           0.35f * vnoise(x * 2.07f + 13.1f, y * 2.03f + 7.7f, seed + 17u);
}

// Antialiased alpha blend onto Image32 (byte order R, G, B, A).
static inline void blendPixel(Image32* img, int x, int y, Col c, float a) {
    if (x < 0 || y < 0 || x >= img->w || y >= img->h || a <= 0.001f)
        return;
    a = clampf(a, 0.0f, 1.0f);
    uint8_t* p = (uint8_t*)img->pixels + ((size_t)y * img->w + x) * 4;
    float inv = 1.0f - a;
    p[0] = toByte(p[0] * inv + c.r * a);
    p[1] = toByte(p[1] * inv + c.g * a);
    p[2] = toByte(p[2] * inv + c.b * a);
    p[3] = 255;
}

static inline void setPixel(Image32* img, int x, int y, Col c) {
    if (x < 0 || y < 0 || x >= img->w || y >= img->h)
        return;
    uint8_t* p = (uint8_t*)img->pixels + ((size_t)y * img->w + x) * 4;
    p[0] = toByte(c.r);
    p[1] = toByte(c.g);
    p[2] = toByte(c.b);
    p[3] = 255;
}

static float segDist(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax;
    float dy = by - ay;
    float dd = dx * dx + dy * dy;
    float t = (dd > 1e-6f) ? clampf(((px - ax) * dx + (py - ay) * dy) / dd, 0.0f, 1.0f) : 0.0f;
    return hypotf(px - (ax + t * dx), py - (ay + t * dy));
}

static void drawLine(Image32* img, float x0, float y0, float x1, float y1,
                     float width, Col c, float alpha = 1.0f) {
    float r = width * 0.5f + 1.0f;
    int minX = (int)floorf((x0 < x1 ? x0 : x1) - r);
    int maxX = (int)ceilf((x0 > x1 ? x0 : x1) + r);
    int minY = (int)floorf((y0 < y1 ? y0 : y1) - r);
    int maxY = (int)ceilf((y0 > y1 ? y0 : y1) + r);
    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= img->w) maxX = img->w - 1;
    if (maxY >= img->h) maxY = img->h - 1;
    float half = width * 0.5f;
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            float d = segDist(x + 0.5f, y + 0.5f, x0, y0, x1, y1);
            if (d < half + 1.0f) {
                float cov = clampf(half + 0.5f - d, 0.0f, 1.0f);
                blendPixel(img, x, y, c, cov * alpha);
            }
        }
    }
}

static void fillDisc(Image32* img, float cx, float cy, float radius,
                     Col c, float alpha = 1.0f) {
    int minX = (int)floorf(cx - radius - 1.0f);
    int maxX = (int)ceilf(cx + radius + 1.0f);
    int minY = (int)floorf(cy - radius - 1.0f);
    int maxY = (int)ceilf(cy + radius + 1.0f);
    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= img->w) maxX = img->w - 1;
    if (maxY >= img->h) maxY = img->h - 1;
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            float d = hypotf(x + 0.5f - cx, y + 0.5f - cy);
            if (d < radius + 1.0f) {
                float cov = clampf(radius + 0.5f - d, 0.0f, 1.0f);
                blendPixel(img, x, y, c, cov * alpha);
            }
        }
    }
}

static void strokeRing(Image32* img, float cx, float cy, float radius,
                       float width, Col c, float alpha = 1.0f) {
    float outer = radius + width * 0.5f + 1.0f;
    int minX = (int)floorf(cx - outer);
    int maxX = (int)ceilf(cx + outer);
    int minY = (int)floorf(cy - outer);
    int maxY = (int)ceilf(cy + outer);
    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= img->w) maxX = img->w - 1;
    if (maxY >= img->h) maxY = img->h - 1;
    float half = width * 0.5f;
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            float d = fabsf(hypotf(x + 0.5f - cx, y + 0.5f - cy) - radius);
            if (d < half + 1.0f) {
                float cov = clampf(half + 0.5f - d, 0.0f, 1.0f);
                blendPixel(img, x, y, c, cov * alpha);
            }
        }
    }
}

static void fillTri(Image32* img, float x0, float y0, float x1, float y1,
                    float x2, float y2, Col c, float alpha = 1.0f) {
    float minXf = x0; if (x1 < minXf) minXf = x1; if (x2 < minXf) minXf = x2;
    float maxXf = x0; if (x1 > maxXf) maxXf = x1; if (x2 > maxXf) maxXf = x2;
    float minYf = y0; if (y1 < minYf) minYf = y1; if (y2 < minYf) minYf = y2;
    float maxYf = y0; if (y1 > maxYf) maxYf = y1; if (y2 > maxYf) maxYf = y2;
    int minX = (int)floorf(minXf) - 1;
    int maxX = (int)ceilf(maxXf) + 1;
    int minY = (int)floorf(minYf) - 1;
    int maxY = (int)ceilf(maxYf) + 1;
    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= img->w) maxX = img->w - 1;
    if (maxY >= img->h) maxY = img->h - 1;

    float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (fabsf(area) < 1e-4f)
        return;
    float sign = (area > 0.0f) ? 1.0f : -1.0f;
    float l01 = hypotf(x1 - x0, y1 - y0);
    float l12 = hypotf(x2 - x1, y2 - y1);
    float l20 = hypotf(x0 - x2, y0 - y2);

    for (int y = minY; y <= maxY; ++y) {
        float py = y + 0.5f;
        for (int x = minX; x <= maxX; ++x) {
            float px = x + 0.5f;
            float e0 = sign * ((x1 - x0) * (py - y0) - (y1 - y0) * (px - x0)) / l01;
            float e1 = sign * ((x2 - x1) * (py - y1) - (y2 - y1) * (px - x1)) / l12;
            float e2 = sign * ((x0 - x2) * (py - y2) - (y0 - y2) * (px - x2)) / l20;
            float d = e0;
            if (e1 < d) d = e1;
            if (e2 < d) d = e2;
            if (d > -0.8f) {
                float cov = clampf(d + 0.5f, 0.0f, 1.0f);
                blendPixel(img, x, y, c, cov * alpha);
            }
        }
    }
}

static void fillRectAA(Image32* img, float x0, float y0, float w, float h,
                       Col c, float alpha = 1.0f) {
    int minX = (int)floorf(x0);
    int maxX = (int)ceilf(x0 + w);
    int minY = (int)floorf(y0);
    int maxY = (int)ceilf(y0 + h);
    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= img->w) maxX = img->w - 1;
    if (maxY >= img->h) maxY = img->h - 1;
    for (int y = minY; y <= maxY; ++y) {
        float cy = clampf((y + 1.0f < y0 + h ? y + 1.0f : y0 + h) -
                          (y > y0 ? (float)y : y0), 0.0f, 1.0f);
        if (cy <= 0.0f) continue;
        for (int x = minX; x <= maxX; ++x) {
            float cx = clampf((x + 1.0f < x0 + w ? x + 1.0f : x0 + w) -
                              (x > x0 ? (float)x : x0), 0.0f, 1.0f);
            if (cx > 0.0f)
                blendPixel(img, x, y, c, cx * cy * alpha);
        }
    }
}

static inline bool isWaterTile(uint8_t t) {
    return t == CT_SEA || t == CT_WATER || t == CT_SHALLOWS;
}

static inline float sampleBilinear(const std::vector<float>& grid, float x, float y) {
    x = clampf(x, 0.0f, (float)(GRID - 1));
    y = clampf(y, 0.0f, (float)(GRID - 1));
    int x0 = (int)x;
    int y0 = (int)y;
    int x1 = (x0 + 1 < GRID) ? x0 + 1 : x0;
    int y1 = (y0 + 1 < GRID) ? y0 + 1 : y0;
    float fx = x - x0;
    float fy = y - y0;
    float a = grid[y0 * GRID + x0];
    float b = grid[y0 * GRID + x1];
    float c = grid[y1 * GRID + x0];
    float d = grid[y1 * GRID + x1];
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}

static void blurField(const std::vector<float>& src, std::vector<float>& dst,
                      float centerW, float orthoW, float diagW) {
    dst.resize(GRID * GRID);
    for (int y = 0; y < GRID; ++y) {
        int ym = (y > 0) ? y - 1 : 0;
        int yp = (y + 1 < GRID) ? y + 1 : GRID - 1;
        for (int x = 0; x < GRID; ++x) {
            int xm = (x > 0) ? x - 1 : 0;
            int xp = (x + 1 < GRID) ? x + 1 : GRID - 1;
            float sum = src[y * GRID + x] * centerW
                      + (src[ym * GRID + x] + src[yp * GRID + x] +
                         src[y * GRID + xm] + src[y * GRID + xp]) * orthoW
                      + (src[ym * GRID + xm] + src[ym * GRID + xp] +
                         src[yp * GRID + xm] + src[yp * GRID + xp]) * diagW;
            dst[y * GRID + x] = sum;
        }
    }
}

static bool inBox(int x, int y, int x0, int y0, int x1, int y1) {
    return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

static uint8_t neighborLandTerrain(const uint8_t* grid, int x, int y) {
    int counts[16] = { 0 };
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            if (dx == 0 && dy == 0) continue;
            int nx = x + dx;
            int ny = y + dy;
            if (nx < 0 || ny < 0 || nx >= GRID || ny >= GRID) continue;
            uint8_t t = grid[ny * GRID + nx];
            if (t >= CT_SWAMP && t <= CT_MOUNTAINS)
                counts[t] += (abs(dx) + abs(dy) <= 1) ? 3 : 1;
        }
    }
    uint8_t best = CT_GRASS;
    int bestC = 0;
    for (int t = CT_SWAMP; t <= CT_MOUNTAINS; ++t) {
        if (counts[t] > bestC) {
            bestC = counts[t];
            best = (uint8_t)t;
        }
    }
    return best;
}

// Draw one sketched terracotta/ochre mountain peak with warm rust-brown ridgelines.
static void drawMountainPeak(Image32* img, float cx, float cy,
                             float w, float h, uint32_t seed) {
    float skew = (hash01((int)cx, (int)cy, seed) - 0.5f) * 0.34f * w;
    float tipX = cx + skew;
    float tipY = cy - h;
    float leftX = cx - w * 0.56f;
    float rightX = cx + w * 0.56f;
    float baseY = cy + h * 0.14f;

    Col litSlope   = { 238, 210, 154 };
    Col shadeSlope = { 198, 114,  88 };
    Col deepShade  = { 172,  88,  68 };
    Col ink        = { 126,  66,  52 };

    // Sunlit NW face & shaded SE face split down a slightly crooked ridge.
    float midX = cx + skew * 0.30f;
    fillTri(img, tipX, tipY, leftX, baseY, midX, baseY + h * 0.08f, litSlope, 0.88f);
    fillTri(img, tipX, tipY, midX, baseY + h * 0.08f, rightX, baseY, shadeSlope, 0.90f);
    // Subtle darker core shadow along the eastern flank.
    fillTri(img, tipX, tipY + h * 0.16f,
            lerpf(midX, rightX, 0.22f), baseY + h * 0.03f,
            rightX, baseY, deepShade, 0.42f);

    // Warm hand-inked mountain outlines and central ridge.
    float stroke = clampf(w * 0.068f, 1.0f, 1.6f);
    drawLine(img, leftX, baseY, tipX, tipY, stroke, ink, 0.62f);
    drawLine(img, tipX, tipY, rightX, baseY, stroke * 1.05f, ink, 0.72f);
    drawLine(img, tipX, tipY, midX, baseY + h * 0.05f, stroke * 0.75f, ink, 0.48f);

    // Tiny hatching ticks on the shaded slope.
    for (int i = 0; i < 2; ++i) {
        float t = 0.36f + i * 0.28f;
        float sx = lerpf(tipX, midX, t);
        float sy = lerpf(tipY, baseY, t);
        float ex = lerpf(tipX, rightX, t + 0.18f);
        float ey = lerpf(tipY, baseY, t + 0.18f);
        drawLine(img, sx, sy, ex, ey, stroke * 0.62f, ink, 0.38f);
    }
}

// Draw a miniature inked bridge spanning a narrow river.
static void drawBridgeIcon(Image32* img, float cx, float cy, float s, bool horizontal) {
    Col stone = { 236, 224, 186 };
    Col ink   = {  36,  34,  30 };
    float len = s * 1.15f;
    float wid = s * 0.52f;
    if (horizontal) {
        fillRectAA(img, cx - len * 0.5f, cy - wid * 0.5f, len, wid, stone, 0.95f);
        drawLine(img, cx - len * 0.55f, cy - wid * 0.55f, cx + len * 0.55f, cy - wid * 0.55f, s * 0.18f, ink, 0.92f);
        drawLine(img, cx - len * 0.55f, cy + wid * 0.55f, cx + len * 0.55f, cy + wid * 0.55f, s * 0.18f, ink, 0.92f);
    } else {
        fillRectAA(img, cx - wid * 0.5f, cy - len * 0.5f, wid, len, stone, 0.95f);
        drawLine(img, cx - wid * 0.55f, cy - len * 0.55f, cx - wid * 0.55f, cy + len * 0.55f, s * 0.18f, ink, 0.92f);
        drawLine(img, cx + wid * 0.55f, cy - len * 0.55f, cx + wid * 0.55f, cy + len * 0.55f, s * 0.18f, ink, 0.92f);
    }
}

// Draw a miniature inked medieval town cluster (matching the cloth map).
static void drawTownIcon(Image32* img, float cx, float cy, float s) {
    Col wall  = { 242, 232, 198 };
    Col roof  = { 152,  92,  76 };
    Col ink   = {  30,  28,  26 };
    float lw = clampf(s * 0.16f, 1.1f, 2.0f);

    // Subtle ground shadow.
    drawLine(img, cx - s * 1.45f, cy + s * 0.85f, cx + s * 1.45f, cy + s * 0.85f, lw * 1.1f, ink, 0.45f);

    // Three clustered cottages/towers.
    struct House { float dx, dy, w, h, rh; };
    const House houses[3] = {
        { -0.78f,  0.05f, 0.88f, 0.75f, 0.55f },
        {  0.76f,  0.10f, 0.84f, 0.70f, 0.52f },
        {  0.00f, -0.18f, 0.95f, 0.98f, 0.68f },
    };
    for (int i = 0; i < 3; ++i) {
        float x = cx + houses[i].dx * s;
        float y = cy + houses[i].dy * s;
        float w = houses[i].w * s;
        float h = houses[i].h * s;
        float rh = houses[i].rh * s;
        fillRectAA(img, x - w * 0.5f, y, w, h, wall, 0.96f);
        fillTri(img, x - w * 0.62f, y + 0.5f, x, y - rh, x + w * 0.62f, y + 0.5f, roof, 0.94f);
        drawLine(img, x - w * 0.5f, y, x - w * 0.5f, y + h, lw, ink, 0.92f);
        drawLine(img, x + w * 0.5f, y, x + w * 0.5f, y + h, lw, ink, 0.92f);
        drawLine(img, x - w * 0.5f, y + h, x + w * 0.5f, y + h, lw, ink, 0.92f);
        drawLine(img, x - w * 0.62f, y + 0.5f, x, y - rh, lw, ink, 0.95f);
        drawLine(img, x, y - rh, x + w * 0.62f, y + 0.5f, lw, ink, 0.95f);
    }
    // Tiny central door.
    fillRectAA(img, cx - s * 0.14f, cy + s * 0.35f, s * 0.28f, s * 0.45f, ink, 0.88f);
}

// Draw a miniature walled keep (Empath Abbey, Lycaeum, Serpent's Hold).
static void drawKeepIcon(Image32* img, float cx, float cy, float s) {
    Col wall = { 244, 232, 194 };
    Col shade = { 206, 190, 150 };
    Col flag = { 184,  64,  62 };
    Col ink  = {  28,  26,  24 };
    float lw = clampf(s * 0.16f, 1.2f, 2.2f);

    // Base curtain wall.
    float cw = s * 2.5f;
    float ch = s * 1.25f;
    float by = cy + s * 0.85f;
    fillRectAA(img, cx - cw * 0.5f, by - ch, cw, ch, wall, 0.96f);
    fillRectAA(img, cx + cw * 0.15f, by - ch, cw * 0.35f, ch, shade, 0.45f);

    // Left, center, and right towers.
    struct Tower { float dx, w, h; bool pennant; };
    const Tower towers[3] = {
        { -1.15f, 0.72f, 1.85f, false },
        {  1.15f, 0.72f, 1.85f, false },
        {  0.00f, 0.92f, 2.35f, true  },
    };
    for (int i = 0; i < 3; ++i) {
        float tx = cx + towers[i].dx * s;
        float tw = towers[i].w * s;
        float th = towers[i].h * s;
        fillRectAA(img, tx - tw * 0.5f, by - th, tw, th, wall, 0.98f);
        drawLine(img, tx - tw * 0.5f, by - th, tx - tw * 0.5f, by, lw, ink, 0.95f);
        drawLine(img, tx + tw * 0.5f, by - th, tx + tw * 0.5f, by, lw, ink, 0.95f);
        drawLine(img, tx - tw * 0.55f, by - th, tx + tw * 0.55f, by - th, lw, ink, 0.95f);
        if (towers[i].pennant) {
            float fy = by - th - s * 0.75f;
            drawLine(img, tx, by - th, tx, fy, lw * 0.8f, ink, 0.92f);
            fillTri(img, tx, fy, tx + s * 0.65f, fy + s * 0.22f, tx, fy + s * 0.44f, flag, 0.95f);
        }
    }
    drawLine(img, cx - cw * 0.55f, by, cx + cw * 0.55f, by, lw * 1.1f, ink, 0.95f);
    drawLine(img, cx - cw * 0.5f, by - ch, cx + cw * 0.5f, by - ch, lw * 0.9f, ink, 0.85f);
    // Gate arch.
    fillRectAA(img, cx - s * 0.22f, by - s * 0.65f, s * 0.44f, s * 0.65f, ink, 0.90f);
    fillDisc(img, cx, by - s * 0.65f, s * 0.22f, ink, 0.90f);
}

// Draw Castle Britannia: the larger iconic royal castle with red pennants.
static void drawCastleBritannia(Image32* img, float cx, float cy, float s) {
    Col wall  = { 246, 234, 194 };
    Col shade = { 210, 192, 148 };
    Col roof  = { 156,  94,  76 };
    Col flag  = { 192,  60,  58 };
    Col ink   = {  26,  24,  22 };
    float lw = clampf(s * 0.17f, 1.3f, 2.4f);

    float by = cy + s * 1.05f;
    float cw = s * 4.2f;
    float ch = s * 1.75f;

    // Main outer curtain wall.
    fillRectAA(img, cx - cw * 0.5f, by - ch, cw, ch, wall, 0.97f);
    fillRectAA(img, cx + cw * 0.12f, by - ch, cw * 0.38f, ch, shade, 0.42f);

    // Five castle towers (inner spire tallest).
    struct Spire { float dx, w, h, spireH; bool pennant; };
    const Spire spires[5] = {
        { -1.95f, 0.82f, 2.45f, 0.85f, false },
        {  1.95f, 0.82f, 2.45f, 0.85f, false },
        { -0.95f, 0.88f, 3.05f, 1.05f, true  },
        {  0.95f, 0.88f, 2.90f, 0.95f, true  },
        {  0.00f, 1.15f, 3.55f, 1.30f, true  },
    };
    for (int i = 0; i < 5; ++i) {
        float tx = cx + spires[i].dx * s;
        float tw = spires[i].w * s;
        float th = spires[i].h * s;
        float sh = spires[i].spireH * s;
        fillRectAA(img, tx - tw * 0.5f, by - th, tw, th, wall, 0.98f);
        fillTri(img, tx - tw * 0.62f, by - th + 0.5f, tx, by - th - sh,
                tx + tw * 0.62f, by - th + 0.5f, roof, 0.94f);
        drawLine(img, tx - tw * 0.5f, by - th, tx - tw * 0.5f, by, lw, ink, 0.94f);
        drawLine(img, tx + tw * 0.5f, by - th, tx + tw * 0.5f, by, lw, ink, 0.94f);
        drawLine(img, tx - tw * 0.62f, by - th + 0.5f, tx, by - th - sh, lw, ink, 0.95f);
        drawLine(img, tx, by - th - sh, tx + tw * 0.62f, by - th + 0.5f, lw, ink, 0.95f);
        if (spires[i].pennant) {
            float fy = by - th - sh - s * 0.85f;
            drawLine(img, tx, by - th - sh, tx, fy, lw * 0.8f, ink, 0.95f);
            fillTri(img, tx, fy, tx + s * 0.80f, fy + s * 0.25f, tx, fy + s * 0.50f, flag, 0.96f);
        }
    }

    drawLine(img, cx - cw * 0.55f, by, cx + cw * 0.55f, by, lw * 1.15f, ink, 0.96f);
    drawLine(img, cx - cw * 0.5f, by - ch, cx + cw * 0.5f, by - ch, lw * 0.9f, ink, 0.88f);
    // Main arched gate & windows.
    fillRectAA(img, cx - s * 0.34f, by - s * 0.95f, s * 0.68f, s * 0.95f, ink, 0.92f);
    fillDisc(img, cx, by - s * 0.95f, s * 0.34f, ink, 0.92f);
    fillRectAA(img, cx - s * 1.45f, by - s * 1.15f, s * 0.24f, s * 0.42f, ink, 0.82f);
    fillRectAA(img, cx + s * 1.21f, by - s * 1.15f, s * 0.24f, s * 0.42f, ink, 0.82f);
}

/*
 * Draw a clean circular moon-phase icon matching the cloth map.
 * phase 0: New Moon (all dark)
 * phase 1: Waxing Crescent (right sliver lit)
 * phase 2: First Quarter (right half lit)
 * phase 3: Waxing Gibbous (mostly lit, thin left shadow)
 * phase 4: Full Moon (all lit)
 * phase 5: Waning Gibbous (mostly lit, thin right shadow)
 * phase 6: Last Quarter (left half lit)
 * phase 7: Waning Crescent (left sliver lit)
 */
static void drawMoonPhaseIcon(Image32* img, float cx, float cy, float radius, int phase) {
    Col lit  = { 246, 242, 226 };
    Col dark = {  24,  26,  28 };
    Col rim  = {  20,  22,  24 };
    float rimW = clampf(radius * 0.22f, 2.0f, 3.6f);
    float innerR = radius - rimW * 0.45f;

    // Subtle light halo outside the dark rim so it reads crisply on dark woods or sea.
    strokeRing(img, cx, cy, radius + rimW * 0.45f, rimW * 0.65f, { 236, 232, 212 }, 0.35f);

    int minX = (int)floorf(cx - radius - rimW - 1.0f);
    int maxX = (int)ceilf(cx + radius + rimW + 1.0f);
    int minY = (int)floorf(cy - radius - rimW - 1.0f);
    int maxY = (int)ceilf(cy + radius + rimW + 1.0f);
    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= img->w) maxX = img->w - 1;
    if (maxY >= img->h) maxY = img->h - 1;

    for (int y = minY; y <= maxY; ++y) {
        float dy = (y + 0.5f - cy) / innerR;
        for (int x = minX; x <= maxX; ++x) {
            float dx = (x + 0.5f - cx) / innerR;
            float r = hypotf(dx, dy);
            if (r > 1.0f + (rimW + 1.5f) / innerR)
                continue;

            float innerCov = clampf((1.0f - r) * innerR + 0.5f, 0.0f, 1.0f);
            if (innerCov > 0.0f) {
                float y2 = 1.0f - dy * dy;
                float edge = (y2 > 0.0f) ? sqrtf(y2) : 0.0f;
                float litFrac = 0.0f;
                switch (phase & 7) {
                    case 0: // New Moon
                        litFrac = 0.0f;
                        break;
                    case 1: // Waxing Crescent (right sliver lit)
                        litFrac = smoothstep(0.38f * edge - 0.12f, 0.38f * edge + 0.12f, dx);
                        break;
                    case 2: // First Quarter (right half lit)
                        litFrac = smoothstep(-0.08f, 0.08f, dx);
                        break;
                    case 3: // Waxing Gibbous (thin left dark crescent)
                        litFrac = smoothstep(-0.46f * edge - 0.12f, -0.46f * edge + 0.12f, dx);
                        break;
                    case 4: // Full Moon
                        litFrac = 1.0f;
                        break;
                    case 5: // Waning Gibbous (thin right dark crescent)
                        litFrac = 1.0f - smoothstep(0.46f * edge - 0.12f, 0.46f * edge + 0.12f, dx);
                        break;
                    case 6: // Last Quarter (left half lit)
                        litFrac = 1.0f - smoothstep(-0.08f, 0.08f, dx);
                        break;
                    case 7: // Waning Crescent (left sliver lit)
                        litFrac = 1.0f - smoothstep(-0.38f * edge - 0.12f, -0.38f * edge + 0.12f, dx);
                        break;
                }
                Col mc = mixCol(dark, lit, litFrac);
                blendPixel(img, x, y, mc, innerCov);
            }
        }
    }
    strokeRing(img, cx, cy, radius, rimW, rim, 0.96f);
}

// Draw a decorative shield crest (Serpent on left, Ankh on right of cartouche).
static void drawCartoucheShield(Image32* img, float cx, float cy, float s, bool ankh) {
    Col gold  = { 210, 186, 122 };
    Col shade = { 176, 152,  94 };
    Col ink   = {  34,  30,  26 };
    float w = s * 10.5f;
    float h = s * 13.5f;
    float lw = clampf(s * 0.42f, 1.5f, 3.2f);

    int minX = (int)floorf(cx - w);
    int maxX = (int)ceilf(cx + w);
    int minY = (int)floorf(cy - h);
    int maxY = (int)ceilf(cy + h);
    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= img->w) maxX = img->w - 1;
    if (maxY >= img->h) maxY = img->h - 1;

    // Classic heater shield shape.
    for (int y = minY; y <= maxY; ++y) {
        float ny = (y + 0.5f - cy) / (h * 0.55f); // -1..1
        if (ny < -0.95f || ny > 1.05f) continue;
        float halfW = (ny < 0.0f) ? 1.0f : sqrtf(clampf(1.0f - ny * ny * 0.96f, 0.0f, 1.0f));
        float rowHalf = halfW * w * 0.5f;
        for (int x = minX; x <= maxX; ++x) {
            float dx = fabsf(x + 0.5f - cx);
            float distEdge = rowHalf - dx;
            float topDist = (y + 0.5f) - (cy - h * 0.48f);
            float botDist = (cy + h * 0.54f) - (y + 0.5f);
            float d = distEdge;
            if (topDist < d) d = topDist;
            if (botDist < d) d = botDist;
            if (d > -1.0f) {
                float cov = clampf(d + 0.5f, 0.0f, 1.0f);
                if (d < lw)
                    blendPixel(img, x, y, ink, cov * 0.94f);
                else {
                    Col fill = (x + 0.5f > cx) ? mixCol(gold, shade, 0.35f) : gold;
                    blendPixel(img, x, y, fill, cov * 0.96f);
                }
            }
        }
    }

    if (ankh) {
        // Ankh emblem.
        float r = s * 2.1f;
        strokeRing(img, cx, cy - s * 2.2f, r, lw * 0.95f, ink, 0.92f);
        drawLine(img, cx, cy - s * 0.1f, cx, cy + s * 4.4f, lw * 1.05f, ink, 0.92f);
        drawLine(img, cx - s * 2.6f, cy + s * 1.0f, cx + s * 2.6f, cy + s * 1.0f, lw * 0.95f, ink, 0.92f);
    } else {
        // Silver Serpent S-curve emblem.
        float pts[7][2] = {
            { cx + s * 1.5f, cy - s * 3.4f },
            { cx - s * 1.6f, cy - s * 2.5f },
            { cx - s * 1.5f, cy - s * 0.6f },
            { cx + s * 1.6f, cy + s * 0.5f },
            { cx + s * 1.5f, cy + s * 2.3f },
            { cx - s * 1.2f, cy + s * 3.5f },
            { cx - s * 2.0f, cy + s * 4.0f },
        };
        for (int i = 0; i < 6; ++i)
            drawLine(img, pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], lw * 1.1f, ink, 0.90f);
        fillDisc(img, pts[0][0], pts[0][1], lw * 0.7f, ink, 0.92f);
    }
}

// Draw a pointed oak/laurel leaf along a vine tangent.
static void drawLeaf(Image32* img, float x, float y, float ang,
                     float len, float wid, Col fill, Col ink, float lw) {
    float ca = cosf(ang), sa = sinf(ang);
    float nx = -sa, ny = ca;
    float tipX = x + ca * len;
    float tipY = y + sa * len;
    float midX = x + ca * len * 0.48f;
    float midY = y + sa * len * 0.48f;
    float lX = midX + nx * wid, lY = midY + ny * wid;
    float rX = midX - nx * wid, rY = midY - ny * wid;
    fillTri(img, x, y, lX, lY, tipX, tipY, fill, 0.92f);
    fillTri(img, x, y, tipX, tipY, rX, rY, mixCol(fill, { 68, 90, 44 }, 0.25f), 0.92f);
    drawLine(img, x, y, lX, lY, lw * 0.55f, ink, 0.72f);
    drawLine(img, lX, lY, tipX, tipY, lw * 0.55f, ink, 0.72f);
    drawLine(img, x, y, rX, rY, lw * 0.55f, ink, 0.72f);
    drawLine(img, rX, rY, tipX, tipY, lw * 0.55f, ink, 0.72f);
    drawLine(img, x, y, tipX, tipY, lw * 0.42f, ink, 0.45f);
}

// Draw the southeast parchment title cartouche ("THE LANDS OF BRITANNIA")
// and ornate 16-point compass rose beneath it.
static void drawCartoucheAndCompass(Image32* img, float scale) {
    // Cartouche center in map tiles: (174, 173).
    float cx = 174.0f * scale;
    float cy = 173.0f * scale;
    float rx = 38.0f * scale;
    float ry = 22.5f * scale;

    Col parchCore  = { 244, 228, 168 };
    Col parchEdge  = { 212, 188, 124 };
    Col goldTrim   = { 188, 154,  88 };
    Col leafLight  = { 134, 162,  86 };
    Col leafMid    = { 104, 134,  66 };
    Col branchCol  = { 112,  78,  50 };
    Col ink        = {  34,  30,  26 };
    Col swordCol   = { 222, 228, 234 };
    Col hiltGold   = { 214, 182, 102 };
    Col ribbonRed  = { 190,  86,  86 };
    float lw = clampf(scale * 0.34f, 1.5f, 2.8f);

    int minX = (int)floorf(cx - rx - 14.0f * scale);
    int maxX = (int)ceilf(cx + rx + 14.0f * scale);
    int minY = (int)floorf(cy - ry - 14.0f * scale);
    int maxY = (int)ceilf(cy + ry + 14.0f * scale);
    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= img->w) maxX = img->w - 1;
    if (maxY >= img->h) maxY = img->h - 1;

    // Crossed sword behind the cartouche (blade left-to-right, hilt on right).
    float sx0 = cx - rx * 1.24f, sy0 = cy + ry * 0.40f;
    float sx1 = cx + rx * 1.24f, sy1 = cy - ry * 0.24f;
    drawLine(img, sx0, sy0, sx1, sy1, scale * 1.45f, ink, 0.85f);
    drawLine(img, sx0, sy0, sx1, sy1, scale * 0.95f, swordCol, 0.95f);
    drawLine(img, cx + rx * 1.04f, cy - ry * 0.44f, cx + rx * 1.12f, cy + ry * 0.04f,
             scale * 1.05f, ink, 0.90f);
    drawLine(img, cx + rx * 1.04f, cy - ry * 0.44f, cx + rx * 1.12f, cy + ry * 0.04f,
             scale * 0.65f, hiltGold, 0.96f);
    fillDisc(img, sx1 + scale * 0.4f, sy1 - scale * 0.1f, scale * 1.25f, hiltGold, 0.98f);
    strokeRing(img, sx1 + scale * 0.4f, sy1 - scale * 0.1f, scale * 1.25f, lw * 0.7f, ink, 0.92f);

    // Pennant drape tucked behind lower-right edge.
    fillTri(img, cx + rx * 0.62f, cy + ry * 0.30f,
            cx + rx * 0.96f, cy + ry * 0.56f,
            cx + rx * 0.50f, cy + ry * 0.98f, ribbonRed, 0.86f);
    drawLine(img, cx + rx * 0.96f, cy + ry * 0.56f,
             cx + rx * 0.50f, cy + ry * 0.98f, lw * 0.65f, ink, 0.72f);

    // Classic cartographic scalloped parchment cartouche body.
    for (int y = minY; y <= maxY; ++y) {
        float dy = (y + 0.5f - cy) / ry;
        for (int x = minX; x <= maxX; ++x) {
            float dx = (x + 0.5f - cx) / rx;
            float ang = atan2f(dy, dx);
            float wobble = 0.036f * cosf(ang * 4.0f) + 0.018f * cosf(ang * 8.0f);
            float r = hypotf(dx, dy) / (1.0f + wobble);
            if (r > 1.09f) continue;

            float pxDist = (1.0f - r) * ry;
            if (pxDist < 0.0f && pxDist > -scale * 1.5f) {
                float sh = clampf(1.0f + pxDist / (scale * 1.5f), 0.0f, 1.0f);
                blendPixel(img, x, y, { 18, 42, 66 }, sh * 0.36f);
                continue;
            }
            if (pxDist >= -0.8f) {
                float cov = clampf(pxDist + 0.5f, 0.0f, 1.0f);
                float grain = (fbm2((x + 0.5f) * 0.03f, (y + 0.5f) * 0.03f, 91u) - 0.5f) * 12.0f;
                float edgeT = smoothstep(0.65f, 1.0f, r);
                Col pc = mixCol(parchCore, parchEdge, edgeT);
                pc.r += grain;
                pc.g += grain * 0.9f;
                pc.b += grain * 0.6f;

                if (pxDist < lw * 1.15f)
                    blendPixel(img, x, y, ink, cov * 0.92f);
                else if (pxDist < scale * 1.45f)
                    blendPixel(img, x, y, mixCol(pc, goldTrim, 0.55f), cov * 0.97f);
                else if (fabsf(pxDist - scale * 1.55f) < lw * 0.48f)
                    blendPixel(img, x, y, mixCol(pc, ink, 0.72f), cov * 0.96f);
                else if (fabsf(pxDist - scale * 2.25f) < lw * 0.30f)
                    blendPixel(img, x, y, mixCol(pc, branchCol, 0.45f), cov * 0.94f);
                else
                    blendPixel(img, x, y, pc, cov * 0.98f);
            }
        }
    }

    // Graceful laurel/vine leaf clusters hugging the left contour.
    for (int i = 0; i < 11; ++i) {
        float t = i / 10.0f;
        float ang = PI_F * 0.66f + t * PI_F * 0.68f;
        float wobble = 0.036f * cosf(ang * 4.0f) + 0.018f * cosf(ang * 8.0f);
        float bx = cx + cosf(ang) * rx * (1.0f + wobble);
        float by = cy + sinf(ang) * ry * (1.0f + wobble);
        float tang = atan2f(cosf(ang) * ry, -sinf(ang) * rx);
        drawLeaf(img, bx, by, tang + 0.42f, scale * 3.6f, scale * 1.35f, leafLight, ink, lw);
        drawLeaf(img, bx, by, tang - 0.48f, scale * 3.1f, scale * 1.15f, leafMid,   ink, lw);
    }

    // Cartographer's divider/caliper crown at top center of the cartouche.
    float topX = cx;
    float topY = cy - ry * 1.04f;
    drawLine(img, topX, topY - scale * 2.4f, topX - scale * 3.8f, topY + scale * 2.8f, scale * 1.25f, ink, 0.88f);
    drawLine(img, topX, topY - scale * 2.4f, topX + scale * 3.8f, topY + scale * 2.8f, scale * 1.25f, ink, 0.88f);
    drawLine(img, topX, topY - scale * 2.4f, topX - scale * 3.8f, topY + scale * 2.8f, scale * 0.78f, hiltGold, 0.96f);
    drawLine(img, topX, topY - scale * 2.4f, topX + scale * 3.8f, topY + scale * 2.8f, scale * 0.78f, hiltGold, 0.96f);
    fillDisc(img, topX, topY - scale * 2.2f, scale * 2.2f, hiltGold, 0.98f);
    strokeRing(img, topX, topY - scale * 2.2f, scale * 2.2f, lw * 0.8f, ink, 0.92f);
    strokeRing(img, topX, topY - scale * 2.2f, scale * 1.05f, lw * 0.55f, ink, 0.78f);

    // Serpent shield (upper left) and Ankh shield (upper right).
    drawCartoucheShield(img, cx - rx * 0.92f, cy - ry * 0.42f, scale * 0.80f, false);
    drawCartoucheShield(img, cx + rx * 0.92f, cy - ry * 0.42f, scale * 0.80f, true);

    // --- Ornate 16-Point Compass Rose beneath the cartouche ---
    float crx = 174.0f * scale;
    float cry = 213.0f * scale;
    float cRad = 12.8f * scale;

    Col gold   = { 220, 182,  92 };
    Col rose   = { 192,  88,  86 };
    Col blue   = {  82, 134, 174 };
    Col cream  = { 244, 234, 198 };

    // Outer parchment compass bezel.
    fillDisc(img, crx, cry, cRad * 1.02f, cream, 0.96f);
    strokeRing(img, crx, cry, cRad * 1.02f, lw * 1.0f, ink, 0.94f);
    strokeRing(img, crx, cry, cRad * 0.84f, lw * 0.8f, ink, 0.88f);

    // Graduated ring ticks (32 radial ticks between inner & outer rings).
    for (int i = 0; i < 32; ++i) {
        float a = i * (PI_F * 2.0f / 32.0f);
        float r0 = cRad * 0.84f;
        float r1 = cRad * 1.02f;
        drawLine(img, crx + cosf(a) * r0, cry + sinf(a) * r0,
                 crx + cosf(a) * r1, cry + sinf(a) * r1,
                 lw * ((i % 4 == 0) ? 0.85f : 0.48f), ink, 0.82f);
    }

    // 8 minor (half-wind) points.
    for (int i = 0; i < 8; ++i) {
        float a = (i * 2 + 1) * (PI_F / 8.0f);
        float tipX = crx + cosf(a) * cRad * 0.76f;
        float tipY = cry + sinf(a) * cRad * 0.76f;
        float b1X  = crx + cosf(a - PI_F / 12.0f) * cRad * 0.24f;
        float b1Y  = cry + sinf(a - PI_F / 12.0f) * cRad * 0.24f;
        float b2X  = crx + cosf(a + PI_F / 12.0f) * cRad * 0.24f;
        float b2Y  = cry + sinf(a + PI_F / 12.0f) * cRad * 0.24f;
        fillTri(img, crx, cry, b1X, b1Y, tipX, tipY, blue, 0.92f);
        fillTri(img, crx, cry, tipX, tipY, b2X, b2Y, cream, 0.92f);
        drawLine(img, b1X, b1Y, tipX, tipY, lw * 0.55f, ink, 0.85f);
        drawLine(img, tipX, tipY, b2X, b2Y, lw * 0.55f, ink, 0.85f);
    }

    // 4 intercardinal (NE, SE, SW, NW) points.
    for (int i = 0; i < 4; ++i) {
        float a = (i * 2 + 1) * (PI_F / 4.0f);
        float tipX = crx + cosf(a) * cRad * 0.90f;
        float tipY = cry + sinf(a) * cRad * 0.90f;
        float b1X  = crx + cosf(a - PI_F / 8.0f) * cRad * 0.26f;
        float b1Y  = cry + sinf(a - PI_F / 8.0f) * cRad * 0.26f;
        float b2X  = crx + cosf(a + PI_F / 8.0f) * cRad * 0.26f;
        float b2Y  = cry + sinf(a + PI_F / 8.0f) * cRad * 0.26f;
        fillTri(img, crx, cry, b1X, b1Y, tipX, tipY, rose, 0.95f);
        fillTri(img, crx, cry, tipX, tipY, b2X, b2Y, cream, 0.95f);
        drawLine(img, b1X, b1Y, tipX, tipY, lw * 0.65f, ink, 0.90f);
        drawLine(img, tipX, tipY, b2X, b2Y, lw * 0.65f, ink, 0.90f);
    }

    // 4 cardinal (N, E, S, W) major points.
    for (int i = 0; i < 4; ++i) {
        float a = i * (PI_F * 0.5f) - PI_F * 0.5f;
        float tipX = crx + cosf(a) * cRad * 1.00f;
        float tipY = cry + sinf(a) * cRad * 1.00f;
        float b1X  = crx + cosf(a - PI_F / 7.0f) * cRad * 0.28f;
        float b1Y  = cry + sinf(a - PI_F / 7.0f) * cRad * 0.28f;
        float b2X  = crx + cosf(a + PI_F / 7.0f) * cRad * 0.28f;
        float b2Y  = cry + sinf(a + PI_F / 7.0f) * cRad * 0.28f;
        fillTri(img, crx, cry, b1X, b1Y, tipX, tipY, gold, 0.98f);
        fillTri(img, crx, cry, tipX, tipY, b2X, b2Y, (i == 0) ? rose : cream, 0.98f);
        drawLine(img, b1X, b1Y, tipX, tipY, lw * 0.75f, ink, 0.94f);
        drawLine(img, tipX, tipY, b2X, b2Y, lw * 0.75f, ink, 0.94f);
        drawLine(img, crx, cry, tipX, tipY, lw * 0.55f, ink, 0.75f);
    }

    // Central compass boss and tiny North finial cross.
    fillDisc(img, crx, cry, cRad * 0.16f, gold, 0.98f);
    strokeRing(img, crx, cry, cRad * 0.16f, lw * 0.65f, ink, 0.94f);
    drawLine(img, crx, cry - cRad * 1.00f, crx, cry - cRad * 1.24f, lw * 0.85f, ink, 0.92f);
    drawLine(img, crx - cRad * 0.12f, cry - cRad * 1.14f,
             crx + cRad * 0.12f, cry - cRad * 1.14f, lw * 0.75f, ink, 0.92f);
}

} // namespace

void clothMapRender(Image32* img, const uint8_t terrain[256 * 256],
                    const ClothMoongate* gates, int gateCount) {
    if (!img || !img->pixels || img->w < GRID || img->h < GRID)
        return;

    const float scale = (float)img->w / (float)GRID;

    // 1. Copy terrain and apply original cloth-map omissions.
    std::vector<uint8_t> clean(GRID * GRID);
    memcpy(clean.data(), terrain, GRID * GRID);

    for (int y = 0; y < GRID; ++y) {
        for (int x = 0; x < GRID; ++x) {
            if (inBox(x, y, 170, 119, 183, 134) || // Mid-sea unnamed islet
                inBox(x, y, 129, 147, 142, 166) || // Buccaneer's Den
                inBox(x, y, 180, 160, 193, 176) || // Magincia
                inBox(x, y, 210, 175, 255, 255) || // Isle of the Avatar / Abyss
                inBox(x, y, 188, 235, 208, 255))   // Skull-of-Mondain islets
            {
                clean[y * GRID + x] = CT_SEA;
            }
        }
    }

    // Collect visible cloth-map landmarks & strip hidden single-tile features.
    struct Mark { int x, y; uint8_t type; bool horiz; };
    std::vector<Mark> marks;
    int lcbX = -1, lcbY = -1;

    for (int y = 0; y < GRID; ++y) {
        for (int x = 0; x < GRID; ++x) {
            uint8_t& t = clean[y * GRID + x];
            // Omit hidden Cove (136, 90), Vesper (201, 59) and White Stone (64, 79).
            if ((x == 136 && y == 90) || (x == 201 && y == 59) ||
                (x == 64 && y == 79) || t == CT_SECRET) {
                t = neighborLandTerrain(clean.data(), x, y);
                continue;
            }
            if (t == CT_LCB) {
                if (lcbX < 0 || (x == 86 && y == 107)) {
                    lcbX = x;
                    lcbY = y;
                }
                t = CT_GRASS;
            } else if (t == CT_CASTLE || t == CT_CITY || t == CT_TOWN) {
                marks.push_back({ x, y, t, false });
                t = CT_GRASS;
            } else if (t == CT_BRIDGE) {
                bool wLeft  = (x > 0)        && isWaterTile(clean[y * GRID + x - 1]);
                bool wRight = (x + 1 < GRID) && isWaterTile(clean[y * GRID + x + 1]);
                bool wUp    = (y > 0)        && isWaterTile(clean[(y - 1) * GRID + x]);
                bool wDown  = (y + 1 < GRID) && isWaterTile(clean[(y + 1) * GRID + x]);
                bool horiz  = (wUp || wDown) && !(wLeft && wRight);
                marks.push_back({ x, y, CT_BRIDGE, horiz });
            }
        }
    }

    // 2. Flood-fill open ocean from (0, 0) through SEA and WATER.
    std::vector<uint8_t> ocean(GRID * GRID, 0);
    std::vector<int> queue;
    queue.reserve(GRID * GRID);
    if (clean[0] == CT_SEA || clean[0] == CT_WATER) {
        ocean[0] = 1;
        queue.push_back(0);
    }
    for (size_t head = 0; head < queue.size(); ++head) {
        int idx = queue[head];
        int x = idx & 255;
        int y = idx >> 8;
        const int dx[4] = { -1, 1, 0, 0 };
        const int dy[4] = { 0, 0, -1, 1 };
        for (int d = 0; d < 4; ++d) {
            int nx = (x + dx[d]) & 255;
            int ny = (y + dy[d]) & 255;
            int nidx = ny * GRID + nx;
            if (!ocean[nidx] && (clean[nidx] == CT_SEA || clean[nidx] == CT_WATER)) {
                ocean[nidx] = 1;
                queue.push_back(nidx);
            }
        }
    }

    // Separate open water bodies (ocean, bays, Lock Lake, NE ring lake)
    // from narrow 1-tile inland rivers.
    std::vector<uint8_t> isOpenWater(GRID * GRID, 0);
    std::vector<uint8_t> isRiver(GRID * GRID, 0);
    for (int y = 0; y < GRID; ++y) {
        for (int x = 0; x < GRID; ++x) {
            uint8_t t = clean[y * GRID + x];
            if (t == CT_SEA || t == CT_WATER) {
                isOpenWater[y * GRID + x] = 1;
            } else if (t == CT_SHALLOWS) {
                // Check if part of any 2x2 all-water block (wide bay/lake).
                bool wide = false;
                for (int oy = -1; oy <= 0 && !wide; ++oy) {
                    for (int ox = -1; ox <= 0 && !wide; ++ox) {
                        int bx = x + ox, by = y + oy;
                        if (bx >= 0 && by >= 0 && bx + 1 < GRID && by + 1 < GRID) {
                            if (isWaterTile(clean[by * GRID + bx]) &&
                                isWaterTile(clean[by * GRID + bx + 1]) &&
                                isWaterTile(clean[(by + 1) * GRID + bx]) &&
                                isWaterTile(clean[(by + 1) * GRID + bx + 1]))
                                wide = true;
                        }
                    }
                }
                int oceanN = 0, waterN = 0;
                const int dx[4] = { -1, 1, 0, 0 };
                const int dy[4] = { 0, 0, -1, 1 };
                for (int d = 0; d < 4; ++d) {
                    int nx = x + dx[d], ny = y + dy[d];
                    if (nx < 0 || ny < 0 || nx >= GRID || ny >= GRID) continue;
                    if (ocean[ny * GRID + nx]) ++oceanN;
                    if (isWaterTile(clean[ny * GRID + nx])) ++waterN;
                }
                if (wide || (oceanN > 0 && waterN >= 2))
                    isOpenWater[y * GRID + x] = 1;
                else
                    isRiver[y * GRID + x] = 1;
            } else if (t == CT_BRIDGE) {
                isRiver[y * GRID + x] = 1;
            }
        }
    }

    // 3. Build smooth scalar terrain fields and Euclidean sea-distance field.
    std::vector<float> landRaw(GRID * GRID, 0.0f);
    std::vector<float> forestRaw(GRID * GRID, 0.0f);
    std::vector<float> hillsRaw(GRID * GRID, 0.0f);
    std::vector<float> mountRaw(GRID * GRID, 0.0f);
    std::vector<float> swampRaw(GRID * GRID, 0.0f);
    std::vector<float> seaDist(GRID * GRID, 24.0f);

    for (int i = 0; i < GRID * GRID; ++i) {
        if (!isOpenWater[i]) {
            landRaw[i] = 1.0f;
            seaDist[i] = 0.0f;
            uint8_t t = clean[i];
            if (t == CT_BRUSH)     forestRaw[i] = 0.55f;
            if (t == CT_FOREST)    forestRaw[i] = 1.00f;
            if (t == CT_HILLS)     hillsRaw[i]  = 1.00f;
            if (t == CT_MOUNTAINS) { hillsRaw[i] = 0.90f; mountRaw[i] = 1.00f; }
            if (t == CT_SWAMP)     swampRaw[i]  = 1.00f;
        }
    }

    // 2-pass Chamfer distance transform into open water for coastal stippling.
    for (int y = 0; y < GRID; ++y) {
        for (int x = 0; x < GRID; ++x) {
            float d = seaDist[y * GRID + x];
            if (x > 0)            d = fminf(d, seaDist[y * GRID + x - 1] + 1.0f);
            if (y > 0)            d = fminf(d, seaDist[(y - 1) * GRID + x] + 1.0f);
            if (x > 0 && y > 0)   d = fminf(d, seaDist[(y - 1) * GRID + x - 1] + 1.414f);
            if (x + 1 < GRID && y > 0) d = fminf(d, seaDist[(y - 1) * GRID + x + 1] + 1.414f);
            seaDist[y * GRID + x] = d;
        }
    }
    for (int y = GRID - 1; y >= 0; --y) {
        for (int x = GRID - 1; x >= 0; --x) {
            float d = seaDist[y * GRID + x];
            if (x + 1 < GRID)             d = fminf(d, seaDist[y * GRID + x + 1] + 1.0f);
            if (y + 1 < GRID)             d = fminf(d, seaDist[(y + 1) * GRID + x] + 1.0f);
            if (x + 1 < GRID && y + 1 < GRID) d = fminf(d, seaDist[(y + 1) * GRID + x + 1] + 1.414f);
            if (x > 0 && y + 1 < GRID)    d = fminf(d, seaDist[(y + 1) * GRID + x - 1] + 1.414f);
            seaDist[y * GRID + x] = d;
        }
    }

    // Gently round coastlines (keeping 1-tile islets > 0.50 so none disappear).
    std::vector<float> landField, forestField, hillsField, mountField, swampField, tmp;
    blurField(landRaw, landField, 0.52f, 0.09f, 0.03f);
    blurField(forestRaw, tmp, 0.36f, 0.11f, 0.05f);
    blurField(tmp, forestField, 0.36f, 0.11f, 0.05f);
    blurField(hillsRaw, tmp, 0.36f, 0.11f, 0.05f);
    blurField(tmp, hillsField, 0.36f, 0.11f, 0.05f);
    blurField(mountRaw, mountField, 0.44f, 0.10f, 0.04f);
    blurField(swampRaw, swampField, 0.40f, 0.10f, 0.05f);

    // 4. Pixel-level terrain & stippled sea rendering.
    const Col deepSea    = {  46, 108, 156 };
    const Col midSea     = {  58, 122, 168 };
    const Col shoreMist  = { 196, 224, 238 };
    const Col grassCol   = { 160, 184, 106 };
    const Col forestCol  = { 122, 148,  76 };
    const Col swampCol   = { 130, 156, 108 };
    const Col hillCream  = { 240, 224, 164 };
    const Col mountBed   = { 228, 200, 148 };
    const Col coastInk   = {  28,  32,  28 };

    const float invScale = 1.0f / scale;
    const float inkWidth = clampf(scale * 0.25f, 1.3f, 2.4f);

    for (int py = 0; py < img->h; ++py) {
        float my = (py + 0.5f) * invScale - 0.5f;
        for (int px = 0; px < img->w; ++px) {
            float mx = (px + 0.5f) * invScale - 0.5f;

            // Gentle deterministic hand-drawn wobble on the coastline & biomes.
            float nCoast = (fbm2(mx * 0.38f, my * 0.38f, 11u) - 0.5f) * 0.22f;
            float nLarge = (fbm2(mx * 0.11f, my * 0.11f, 23u) - 0.5f);
            float lf = sampleBilinear(landField, mx, my) + nCoast;

            // Estimate screen-space gradient of landField for uniform pen width.
            float lfX = sampleBilinear(landField, mx + invScale, my) -
                        sampleBilinear(landField, mx - invScale, my);
            float lfY = sampleBilinear(landField, mx, my + invScale) -
                        sampleBilinear(landField, mx, my - invScale);
            float grad = hypotf(lfX, lfY) * 0.5f;
            float sdPx = (lf - 0.5f) / fmaxf(grad, 0.04f);

            Col c;
            if (lf < 0.5f) {
                // Ocean with stippled pale-blue coastal halo.
                float sd = sampleBilinear(seaDist, mx, my) + nLarge * 2.6f;
                float halo = clampf(1.0f - sd / 11.5f, 0.0f, 1.0f);
                halo = halo * halo * (1.22f - 0.22f * halo);
                // Multi-scale cloth stipple dots (2px grain).
                float sp1 = hash01(px >> 1, py >> 1, 41u);
                float sp2 = hash01((px + 1) >> 1, (py + 1) >> 1, 59u);
                float sp = 0.60f * sp1 + 0.40f * sp2;
                float stipple = smoothstep(halo - 0.26f, halo + 0.16f, sp);
                float mistAmt = clampf(halo * 0.45f + (1.0f - stipple) * halo * 0.84f, 0.0f, 0.94f);
                // Keep immediate shoreline softly bright.
                if (sd < 1.5f)
                    mistAmt = fmaxf(mistAmt, 0.68f * (1.0f - sd / 1.5f) + 0.26f);
                Col seaBase = mixCol(deepSea, midSea, clampf(0.4f + nLarge * 0.7f, 0.0f, 1.0f));
                c = mixCol(seaBase, shoreMist, mistAmt);
            } else {
                // Land: smooth painterly olive grass, mossy woods, cream foothills.
                float ff = clampf(sampleBilinear(forestField, mx, my) + nLarge * 0.18f, 0.0f, 1.0f);
                float hf = clampf(sampleBilinear(hillsField,  mx, my) + nLarge * 0.12f, 0.0f, 1.0f);
                float mf = clampf(sampleBilinear(mountField,  mx, my), 0.0f, 1.0f);
                float sf = clampf(sampleBilinear(swampField,  mx, my), 0.0f, 1.0f);

                c = grassCol;
                c = mixCol(c, forestCol, smoothstep(0.18f, 0.82f, ff));
                c = mixCol(c, swampCol,  smoothstep(0.20f, 0.75f, sf) * 0.75f);
                c = mixCol(c, hillCream, smoothstep(0.16f, 0.72f, hf));
                c = mixCol(c, mountBed,  smoothstep(0.30f, 0.85f, mf) * 0.65f);

                // Subtle watercolor mottling.
                float mottle = nLarge * 11.0f + (vnoise(mx * 0.65f, my * 0.65f, 37u) - 0.5f) * 8.0f;
                c.r += mottle;
                c.g += mottle * 0.95f;
                c.b += mottle * 0.70f;
            }

            // Crisp dark-ink coastline outline.
            float edgeDist = fabsf(sdPx);
            if (edgeDist < inkWidth) {
                float inkA = clampf(inkWidth - edgeDist, 0.0f, 1.0f) * 0.92f;
                c = mixCol(c, coastInk, inkA);
            }

            setPixel(img, px, py, c);
        }
    }

    // 5. Smooth meandering pale-blue inland rivers.
    // Relax each river node toward its connected neighbors so 90-degree tile
    // zigzags become natural flowing curves.
    std::vector<float> rvx(GRID * GRID, 0.0f), rvy(GRID * GRID, 0.0f);
    for (int y = 0; y < GRID; ++y) {
        for (int x = 0; x < GRID; ++x) {
            rvx[y * GRID + x] = x + 0.5f + (hash01(x, y, 101u) - 0.5f) * 0.28f;
            rvy[y * GRID + x] = y + 0.5f + (hash01(x, y, 103u) - 0.5f) * 0.28f;
        }
    }
    for (int iter = 0; iter < 3; ++iter) {
        std::vector<float> nxv = rvx, nyv = rvy;
        for (int y = 1; y < GRID - 1; ++y) {
            for (int x = 1; x < GRID - 1; ++x) {
                int idx = y * GRID + x;
                if (!isRiver[idx]) continue;
                float sx = 0.0f, sy = 0.0f;
                int cnt = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (dx == 0 && dy == 0) continue;
                        int nidx = (y + dy) * GRID + (x + dx);
                        if (isRiver[nidx] || (dx * dy == 0 && isOpenWater[nidx])) {
                            sx += rvx[nidx];
                            sy += rvy[nidx];
                            ++cnt;
                        }
                    }
                }
                if (cnt >= 2) {
                    nxv[idx] = lerpf(rvx[idx], sx / cnt, 0.45f);
                    nyv[idx] = lerpf(rvy[idx], sy / cnt, 0.45f);
                }
            }
        }
        rvx.swap(nxv);
        rvy.swap(nyv);
    }

    const Col riverEdge = { 132, 158, 134 };
    const Col riverCore = { 218, 236, 240 };
    for (int y = 0; y < GRID; ++y) {
        for (int x = 0; x < GRID; ++x) {
            if (!isRiver[y * GRID + x])
                continue;
            float x0 = rvx[y * GRID + x] * scale;
            float y0 = rvy[y * GRID + x] * scale;
            const int ndx[4] = { 1, 0, 1, -1 };
            const int ndy[4] = { 0, 1, 1,  1 };
            bool connected = false;
            for (int d = 0; d < 4; ++d) {
                int nx = x + ndx[d], ny = y + ndy[d];
                if (nx < 0 || ny < 0 || nx >= GRID || ny >= GRID) continue;
                bool targetRiver = isRiver[ny * GRID + nx] != 0;
                bool targetWater = (d < 2) && (isOpenWater[ny * GRID + nx] != 0);
                if (d >= 2 && (isRiver[y * GRID + nx] || isRiver[ny * GRID + x]))
                    continue;
                if (targetRiver || targetWater) {
                    float x1 = rvx[ny * GRID + nx] * scale;
                    float y1 = rvy[ny * GRID + nx] * scale;
                    drawLine(img, x0, y0, x1, y1, scale * 0.50f, riverEdge, 0.42f);
                    drawLine(img, x0, y0, x1, y1, scale * 0.27f, riverCore, 0.90f);
                    connected = true;
                }
            }
            const int mdx[2] = { -1, 0 };
            const int mdy[2] = {  0, -1 };
            for (int d = 0; d < 2; ++d) {
                int nx = x + mdx[d], ny = y + mdy[d];
                if (nx >= 0 && ny >= 0 && isOpenWater[ny * GRID + nx]) {
                    float x1 = (nx + 0.5f) * scale;
                    float y1 = (ny + 0.5f) * scale;
                    drawLine(img, x0, y0, x1, y1, scale * 0.48f, riverEdge, 0.40f);
                    drawLine(img, x0, y0, x1, y1, scale * 0.26f, riverCore, 0.88f);
                    connected = true;
                }
            }
            if (!connected)
                fillDisc(img, x0, y0, scale * 0.22f, riverCore, 0.84f);
        }
    }

    // 6. Sketched terracotta mountain peaks (north-to-south for natural overlap)
    //    and subtle hill strokes in foothills.
    for (int y = 2; y < GRID - 2; ++y) {
        for (int x = 2; x < GRID - 2; ++x) {
            uint8_t t = clean[y * GRID + x];
            if (t == CT_MOUNTAINS) {
                float keep = hash01(x, y, 211u);
                if (keep > 0.62f)
                    continue;
                float jx = (hash01(x, y, 223u) - 0.5f) * 0.90f;
                float jy = (hash01(x, y, 227u) - 0.5f) * 0.75f;
                float pw = scale * (2.0f + hash01(x, y, 229u) * 1.7f);
                float ph = scale * (1.4f + hash01(x, y, 233u) * 1.3f);
                drawMountainPeak(img, (x + 0.5f + jx) * scale,
                                 (y + 0.65f + jy) * scale, pw, ph, 241u);
            } else if (t == CT_HILLS && hash01(x, y, 251u) < 0.22f) {
                float hx = (x + 0.5f + (hash01(x, y, 257u) - 0.5f) * 0.6f) * scale;
                float hy = (y + 0.6f + (hash01(x, y, 263u) - 0.5f) * 0.5f) * scale;
                float hw = scale * 1.05f;
                float hh = scale * 0.42f;
                Col hillInk = { 174, 128, 92 };
                drawLine(img, hx - hw, hy, hx - hw * 0.2f, hy - hh, scale * 0.14f, hillInk, 0.42f);
                drawLine(img, hx - hw * 0.2f, hy - hh, hx + hw, hy, scale * 0.14f, hillInk, 0.48f);
            }
        }
    }

    // 7. Miniature inked bridges, towns, keeps, and Castle Britannia.
    for (const Mark& m : marks) {
        if (m.type == CT_BRIDGE)
            drawBridgeIcon(img, rvx[m.y * GRID + m.x] * scale,
                           rvy[m.y * GRID + m.x] * scale, scale, m.horiz);
    }
    for (const Mark& m : marks) {
        if (m.type == CT_CITY || m.type == CT_TOWN) {
            // Subtle offset where a town sits right beside a castle or moon disc
            // so both icons remain distinct.
            float ox = 0.0f, oy = 0.0f;
            if (m.x == 82 && m.y == 106)      { ox = -1.4f; oy =  0.3f; } // Britain beside Castle Britannia
            else if (m.x == 36 && m.y == 222) { ox = -1.2f; oy = -1.1f; } // Jhelom beside its moon
            else if (m.x == 22 && m.y == 128) { ox =  0.2f; oy =  1.6f; } // Skara Brae south of its moon
            drawTownIcon(img, (m.x + 0.5f + ox) * scale, (m.y + 0.5f + oy) * scale, scale * 1.15f);
        }
    }
    for (const Mark& m : marks) {
        if (m.type == CT_CASTLE)
            drawKeepIcon(img, (m.x + 0.5f) * scale, (m.y + 0.5f) * scale, scale * 1.25f);
    }
    if (lcbX >= 0) {
        drawCastleBritannia(img, (lcbX + 0.5f) * scale, (lcbY + 0.2f) * scale, scale * 1.35f);
    }

    // 8. The 7 cloth-map moongates (phases 0..6; Phase 7 Magincia is omitted).
    for (int i = 0; i < gateCount; ++i) {
        if (gates[i].phase >= 7)
            continue;
        float gx = (gates[i].x + 0.5f) * scale;
        float gy = (gates[i].y + 0.5f) * scale;
        drawMoonPhaseIcon(img, gx, gy, scale * 1.85f, gates[i].phase);
    }

    // 9. Southeast ocean parchment title cartouche and ornate compass rose.
    drawCartoucheAndCompass(img, scale);

    // 10. Subtle woven linen cloth texture & stitched dark-indigo outer hem.
    const int hemW = (int)fmaxf(scale * 1.5f, 6.0f);
    for (int py = 0; py < img->h; ++py) {
        float warp = sinf(py * 1.5707963f) * 1.6f;
        uint8_t* row = (uint8_t*)img->pixels + (size_t)py * img->w * 4;
        for (int px = 0; px < img->w; ++px) {
            uint8_t* p = row + px * 4;
            int edge = px;
            if (py < edge) edge = py;
            if (img->w - 1 - px < edge) edge = img->w - 1 - px;
            if (img->h - 1 - py < edge) edge = img->h - 1 - py;

            float weft = cosf(px * 1.5707963f) * 1.4f;
            float fiber = warp + weft + (hash01(px, py, 307u) - 0.5f) * 3.8f;

            if (edge < hemW) {
                float stitch = ((px + py) & 3) == 0 ? 9.0f : -4.0f;
                float r = 28.0f + stitch + fiber * 0.5f;
                float g = 50.0f + stitch + fiber * 0.5f;
                float b = 78.0f + stitch + fiber * 0.5f;
                if (edge == hemW - 1 || edge == hemW - 2) {
                    r *= 0.65f; g *= 0.65f; b *= 0.65f;
                }
                p[0] = toByte(r);
                p[1] = toByte(g);
                p[2] = toByte(b);
            } else {
                p[0] = toByte(p[0] + fiber);
                p[1] = toByte(p[1] + fiber * 0.96f);
                p[2] = toByte(p[2] + fiber * 0.88f);
            }
        }
    }
}

// Stage background, note art, hit effects and HUD
#define RGBA(r,g,b,a) RGBA8(r, g, b, a)

static void quad4(float x1, float y1, unsigned c1, float x2, float y2, unsigned c2,
                  float x3, float y3, unsigned c3, float x4, float y4, unsigned c4) {
    vita2d_color_vertex *v = vita2d_pool_memalign(4 * sizeof(*v), sizeof(*v));
    if (!v) return;
    v[0] = (vita2d_color_vertex){x1, y1, 0.5f, c1}; v[1] = (vita2d_color_vertex){x2, y2, 0.5f, c2};
    v[2] = (vita2d_color_vertex){x3, y3, 0.5f, c3}; v[3] = (vita2d_color_vertex){x4, y4, 0.5f, c4};
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, 4);
}
static void vgrad(float x, float y, float w, float h, unsigned top, unsigned bot) {
    quad4(x, y, top, x + w, y, top, x, y + h, bot, x + w, y + h, bot);
}
static unsigned fade(unsigned c, float a) {
    if (a < 0) a = 0;
    if (a > 1) a = 1;
    return (c & 0x00FFFFFF) | (unsigned)((c >> 24) * a) << 24;
}
static void ring(float cx, float cy, float rx, float ry, float thick, unsigned c) {
    for (int i = 0; i < 24; i++) {
        float a = i * 6.2832f / 24, b = (i + 1) * 6.2832f / 24;
        quad(cx + cosf(a) * rx, cy + sinf(a) * ry, cx + cosf(b) * rx, cy + sinf(b) * ry,
             cx + cosf(a) * (rx - thick), cy + sinf(a) * (ry - thick),
             cx + cosf(b) * (rx - thick), cy + sinf(b) * (ry - thick), c);
    }
}

static void draw_stage(double t, const float *fl, const int *down, int n) {
    float p = level;
    vgrad(0, 0, 960, 300, RGBA(8, 6, 32, 255), RGBA(52, 24, 100, 255));
    vgrad(0, 300, 960, 244, RGBA(52, 24, 100, 255), RGBA(16, 8, 46, 255));
    for (int i = 0; i < 70; i++) {          // twinkling stars
        float x = (i * 137) % 960, y = (i * 71) % 260, a = 0.5f + 0.5f * sinf(t * 2 + i);
        vita2d_draw_rectangle(x, y, i % 9 ? 2 : 3, i % 9 ? 2 : 3, RGBA(210, 220, 255, (int)(60 + 150 * a)));
    }
    for (int i = 0; i < 3; i++)             // glowing halo on the horizon
        ring(480, 150, 150 + i * 55 + p * 30, 150 + i * 55 + p * 30, 3 + p * 5,
             RGBA(150, 110, 255, 90 - i * 25));
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < 4; i++) {       // light beams that pulse with the music
            float x = 480 + side * (250 + i * 65), sway = sinf(t * 0.7 + i) * 60;
            unsigned c = i & 1 ? RGBA(255, 80, 200, (int)(25 + p * 90)) : RGBA(70, 190, 255, (int)(25 + p * 90));
            quad4(x - 5, 544, c, x + 25, 544, c, x + sway * side - 40, 40, fade(c, 0), x + sway * side + 60, 40, fade(c, 0));
        }
    // glass highway with a fade into the distance
    float s0 = 0.06f, s1 = 1.22f;
    quad4(px(0, s0), py(s0), RGBA(20, 14, 60, 0), px(LANES, s0), py(s0), RGBA(20, 14, 60, 0),
          px(0, s1), py(s1), RGBA(14, 10, 40, 225), px(LANES, s1), py(s1), RGBA(14, 10, 40, 225));
    for (int i = 0; i <= LANES; i += 2) {
        int edge = i == 0 || i == LANES;
        float w = edge ? 0.07f : 0.012f;
        unsigned c = edge ? RGBA(120, 220, 255, 230) : RGBA(170, 160, 255, 110);
        quad4(px(i - w, s0), py(s0), fade(c, 0), px(i + w, s0), py(s0), fade(c, 0),
              px(i - w, s1), py(s1), c, px(i + w, s1), py(s1), c);
    }
    for (int i = 0; i < n; i++)             // lane glow under each finger
        if (down[i]) {
            float l = fl[i] - 0.8f, r = fl[i] + 0.8f;
            quad4(px(l, 0.35f), py(0.35f), RGBA(120, 200, 255, 0), px(r, 0.35f), py(0.35f), RGBA(120, 200, 255, 0),
                  px(l, 1.03f), py(1.03f), RGBA(150, 220, 255, 150), px(r, 1.03f), py(1.03f), RGBA(150, 220, 255, 150));
        }
    strip(0, LANES, 0.962f, 1.038f, RGBA(120, 90, 255, 90));
    strip(0, LANES, 0.962f, 0.968f, RGBA(255, 150, 230, 255));
    strip(0, LANES, 1.032f, 1.038f, RGBA(130, 220, 255, 255));
}

#include "skin.h"

static void draw_head(int width, double ahead, float lane, unsigned int c, int arrow) {
    float s = scale_at(ahead), l = lane + 0.12f, r = lane + width - 0.12f, k = NK;
    int kind = c == RGBA(255, 210, 60, 255) ? K_CRIT : c == RGBA(255, 90, 190, 255) ? K_FLICK :
               c == RGBA(80, 220, 255, 255) ? K_TAP : c == RGBA(150, 255, 190, 190) ? K_TRACE : K_SLIDE;
    if (skin_note(kind, width, lane, s)) {
        if (arrow) skin_arrow(kind == K_CRIT, width, lane, s);
        return;
    }
    // k scales only the thickness (depth) of the note; its left/right edges stay on the lane
    strip(l - 0.15f, r + 0.15f, s * (1 - 0.065f * k), s * (1 + 0.065f * k), fade(c, 0.3f));   // glow
    strip(l, r, s * (1 - 0.042f * k), s * (1 + 0.042f * k), c);                                // body
    strip(l + 0.2f, r - 0.2f, s * (1 - 0.022f * k), s * (1 + 0.012f * k), RGBA(255, 255, 255, 225));
    strip(l, l + 0.18f, s * (1 - 0.042f * k), s * (1 + 0.042f * k), RGBA(255, 255, 255, 180)); // end caps
    strip(r - 0.18f, r, s * (1 - 0.042f * k), s * (1 + 0.042f * k), RGBA(255, 255, 255, 180));
    if (arrow) {
        float mid = lane + width / 2.0f, y = py(s) - 16 * s * k, af = arrow_f();
        quad(px(mid - 1.1f * af, s), y, px(mid, s), y - 18 * s * af, px(mid, s), y - 46 * s * af, px(mid + 1.1f * af, s), y, c);
    }
}

typedef struct { float x, w; double t; unsigned color; } Burst;
static Burst bursts[24];
static int next_burst;
static void burst(float lane, float width, unsigned color, double now) {
    bursts[next_burst] = (Burst){px(lane + width / 2, 1), width * LW / 2, now, color};
    next_burst = (next_burst + 1) % 24;
}
static void draw_bursts(double now) {
    for (int i = 0; i < 24; i++) {
        Burst *b = &bursts[i];
        float k = (now - b->t) / 0.35;
        if (!b->color || k < 0 || k >= 1) continue;
        float o = 1 - k, out = 1 - o * o, x = b->x, w = b->w * (1 + out * 0.35f);
        unsigned c = fade(b->color, o);
        quad4(x - w, JY - 190 * o - 30, fade(c, 0), x + w, JY - 190 * o - 30, fade(c, 0),   // pillar
              x - b->w, JY, c, x + b->w, JY, c);
        ring(x, JY, 30 + 100 * out, 12 + 38 * out, 7 * o + 1, c);                           // shockwave
        ring(x, JY, 15 + 55 * out, 6 + 22 * out, 5 * o + 1, fade(RGBA(255, 255, 255, 255), o));
        for (int j = 0; j < 10; j++) {                                                      // sparks
            float a = 3.1416f + 3.1416f * (j + 0.5f) / 10, d = 40 + 110 * out + (j % 3) * 18;
            float sx = x + cosf(a) * d, sy = JY + sinf(a) * d * 0.8f + 60 * k * k, z = 7 * o;
            quad(sx - z, sy, sx, sy - z, sx, sy + z, sx + z, sy, j & 1 ? c : fade(RGBA(255, 255, 255, 255), o));
        }
    }
}

static void centered(float y, unsigned color, float size, const char *s) {
    float x = 480 - vita2d_pgf_text_width(font, size, s) / 2;
    vita2d_pgf_draw_text(font, x + 2, y + 2, RGBA(0, 0, 0, color >> 24), size, s);
    vita2d_pgf_draw_text(font, x, y, color, size, s);
}
static void draw_hud(long long score, int combo, const char *word, double age,
                     double last_ms, float progress) {
    char line[64];
    vita2d_draw_rectangle(16, 14, 300, 66, RGBA(10, 6, 32, 190));
    vita2d_draw_rectangle(16, 14, 5, 66, RGBA(255, 120, 220, 255));
    snprintf(line, sizeof line, "SCORE  %07lld", score);
    vita2d_pgf_draw_text(font, 32, 44, WHITE, 1.2f, line);
    vita2d_draw_rectangle(32, 58, 268, 10, RGBA(255, 255, 255, 40));
    vgrad(32, 58, 268 * score / 1000000.0f, 10, RGBA(140, 240, 255, 255), RGBA(150, 110, 255, 255));
    vgrad(0, 0, 960 * (progress < 0 ? 0 : progress > 1 ? 1 : progress), 5,
          RGBA(255, 140, 230, 255), RGBA(130, 220, 255, 255));
    if (combo > 1) {
        float pop = age < 0.12 ? (0.12 - age) * 4 : 0;
        snprintf(line, sizeof line, "%d", combo);
        float size = 2.4f + pop, w = vita2d_pgf_text_width(font, size, line);
        vita2d_pgf_draw_text(font, 870 - w / 2, 220, RGBA(255, 255, 255, 255), size, line);
        vita2d_pgf_draw_text(font, 838, 250, RGBA(190, 180, 255, 255), 1.0f, "COMBO");
    }
    if (age >= 0 && age < 0.5) {
        unsigned c = *word == 'P' ? RGBA(150, 240, 255, 255) : *word == 'M' ? RGBA(170, 150, 180, 255)
                   : word[1] == 'R' ? RGBA(255, 130, 220, 255) : RGBA(130, 255, 160, 255);
        float a = age > 0.3 ? (0.5 - age) * 5 : 1;
        centered(350, fade(c, a), age < 0.08 ? 2.1f - age * 4 : 1.8f, word);
        if (last_ms != 0) {
            snprintf(line, sizeof line, "%+.0f ms", last_ms);
            centered(378, fade(GREY, a), 0.9f, line);
        }
    }
}

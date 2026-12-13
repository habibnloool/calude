// Count-in drawn from shapes, so it stays sharp at any size
static void disc(float x, float y, float r, unsigned c) {
    for (int i = 0; i < 8; i++) {
        float a = i * 0.7854f, m = a + 0.3927f, b = a + 0.7854f;
        quad(x, y, x + cosf(a) * r, y + sinf(a) * r, x + cosf(b) * r, y + sinf(b) * r,
             x + cosf(m) * r, y + sinf(m) * r, c);
    }
}
static void line_to(float x1, float y1, float x2, float y2, float r, unsigned c) {
    float dx = x2 - x1, dy = y2 - y1, d = sqrtf(dx * dx + dy * dy);
    if (d < 0.01f) return;
    float nx = -dy / d * r, ny = dx / d * r;
    quad(x1 + nx, y1 + ny, x2 + nx, y2 + ny, x1 - nx, y1 - ny, x2 - nx, y2 - ny, c);
    disc(x1, y1, r, c);
    disc(x2, y2, r, c);
}
// arc in degrees, clockwise on screen
static void arc(float cx, float cy, float rad, float a0, float a1, float r, unsigned c) {
    float px0 = 0, py0 = 0;
    for (int i = 0; i <= 18; i++) {
        float a = (a0 + (a1 - a0) * i / 18) * 0.0174533f;
        float x = cx + cosf(a) * rad, y = cy + sinf(a) * rad;
        if (i) line_to(px0, py0, x, y, r, c);
        px0 = x; py0 = y;
    }
}
// glyph is '1', '2', '3', 'G' or 'O'; (cx, cy) is its centre, h its height
static void glyph(char g, float cx, float cy, float h, float r, unsigned c) {
    float u = h / 1.6f, x = cx - u / 2, y = cy - h / 2;
    if (g == '1') {
        line_to(x + .2f * u, y + .35f * u, x + .6f * u, y, r, c);
        line_to(x + .6f * u, y, x + .6f * u, y + h, r, c);
    } else if (g == '2') {
        arc(x + .5f * u, y + .45f * u, .45f * u, 180, 390, r, c);
        line_to(x + .89f * u, y + .675f * u, x + .08f * u, y + h, r, c);
        line_to(x + .08f * u, y + h, x + .95f * u, y + h, r, c);
    } else if (g == '3') {
        arc(x + .5f * u, y + .4f * u, .4f * u, 200, 450, r, c);
        arc(x + .5f * u, y + 1.2f * u, .4f * u, 270, 520, r, c);
    } else {
        arc(cx, cy, h * .42f, g == 'O' ? 0 : 0, g == 'O' ? 360 : 315, r, c);
        if (g == 'G') line_to(cx + h * .42f, cy, cx + h * .06f, cy, r, c);
    }
}
static void draw_count(double now) {
    if (now >= 0.6) return;
    float cy = 232;
    if (now >= 0) {                                  // "GO" bursts outward and fades
        float k = now / 0.6, grow = 1 + k * 0.5f;
        unsigned c = fade(RGBA(255, 255, 255, 255), 1 - k * k);
        ring(480, cy, 100 + 260 * k, 100 + 260 * k, 8 * (1 - k) + 1, fade(RGBA(130, 220, 255, 255), 1 - k));
        glyph('G', 480 - 62 * grow, cy, 110 * grow, 9 * (1 - k), c);
        glyph('O', 480 + 62 * grow, cy, 110 * grow, 9 * (1 - k), c);
        return;
    }
    int n = (int)ceil(-now);
    if (n > 3) n = 3;
    float in = n + now;                              // 0..1 within this second
    if (in < 0) in = 0;
    float pop = in < 0.18f ? 1 + (0.18f - in) * 2.2f : 1;
    vita2d_draw_rectangle(0, 0, 960, 544, RGBA(6, 3, 22, 130));
    disc(480, cy, 118, RGBA(24, 14, 60, 235));
    ring(480, cy, 126, 126, 6, RGBA(120, 100, 190, 120));
    arc(480, cy, 123, -90, -90 + 360 * (1 - in), 4, RGBA(130, 220, 255, 255));
    ring(480, cy, 130 + in * 70, 130 + in * 70, 3, fade(RGBA(255, 140, 230, 255), 1 - in));
    glyph('0' + n, 483, cy + 5, 120 * pop, 13 * pop, RGBA(110, 50, 170, 255));   // shadow
    glyph('0' + n, 480, cy, 120 * pop, 13 * pop, RGBA(255, 120, 215, 255));
    glyph('0' + n, 480, cy, 120 * pop, 6 * pop, RGBA(255, 255, 255, 255));
    centered(410, RGBA(215, 210, 255, 255), 1.2f, "GET READY");
}

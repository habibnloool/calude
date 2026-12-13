// Sonolus skins: a PNG atlas plus a list of named sprites
typedef struct { float u0, v0, u1, v1, m[8][8]; int ok; } Spr;   // m: corner transform
static vita2d_texture *atlas;
static int atlas_w, atlas_h;     // size of the original image, which sprite positions refer to

// loads a PNG, halving it until it fits in 2048 x 2048 so it cannot exhaust graphics memory.
// Uses stb_image: the prebuilt libpng overflows the stack with this toolchain.
static vita2d_texture *load_atlas(const char *path) {
    int w, h, channels;
    if (!stbi_info(path, &w, &h, &channels) || w > 4096 || h > 4096) return NULL;
    unsigned char *px_ = stbi_load(path, &w, &h, &channels, 4);
    if (!px_) return NULL;
    int f = 1;
    while (w / f > 2048 || h / f > 2048) f *= 2;
    vita2d_texture *t = vita2d_create_empty_texture(w / f, h / f);
    if (t && vita2d_texture_get_datap(t)) {
        unsigned char *out = vita2d_texture_get_datap(t);
        int stride = vita2d_texture_get_stride(t);
        for (int y = 0; y < h / f; y++)
            for (int x = 0; x < w / f; x++) {
                unsigned sum[4] = {0};
                for (int j = 0; j < f; j++)
                    for (int i = 0; i < f; i++)
                        for (int c = 0; c < 4; c++) sum[c] += px_[((size_t)(y * f + j) * w + x * f + i) * 4 + c];
                for (int c = 0; c < 4; c++) out[y * stride + x * 4 + c] = sum[c] / (f * f);
            }
        atlas_w = w; atlas_h = h;
    }
    free(px_);
    return t;
}
enum { K_TAP, K_FLICK, K_SLIDE, K_CRIT, K_TRACE, K_N };
static Spr sk_note[K_N][3], sk_arrow[2][6], sk_conn[2][2];       // [crit][held]

static const char *corner_keys[8] = {"x1", "y1", "x2", "y2", "x3", "y3", "x4", "y4"};

// first name present in the skin wins
static void find_sprite(cJSON *list, Spr *s, int tw, int th, const char *a, const char *b, const char *c) {
    const char *want[] = {a, b, c};
    for (int w = 0; w < 3 && !s->ok; w++) {
        cJSON *e;
        if (!want[w]) continue;
        cJSON_ArrayForEach(e, list) {
            cJSON *n = cJSON_GetObjectItem(e, "name");
            if (!cJSON_IsString(n) || strcmp(n->valuestring, want[w])) continue;
            double x = cJSON_GetNumberValue(cJSON_GetObjectItem(e, "x")), y = cJSON_GetNumberValue(cJSON_GetObjectItem(e, "y"));
            double sw = cJSON_GetNumberValue(cJSON_GetObjectItem(e, "w")), sh = cJSON_GetNumberValue(cJSON_GetObjectItem(e, "h"));
            if (!(sw > 0 && sh > 0 && x >= 0 && y >= 0)) continue;
            s->u0 = (x + .5) / tw; s->u1 = (x + sw - .5) / tw; s->v0 = (y + .5) / th; s->v1 = (y + sh - .5) / th;
            cJSON *tr = cJSON_GetObjectItem(e, "transform");
            for (int i = 0; i < 8; i++) {
                cJSON *row = cJSON_GetObjectItem(tr, corner_keys[i]);
                for (int j = 0; j < 8; j++) {
                    cJSON *v = cJSON_GetObjectItem(row, corner_keys[j]);
                    s->m[i][j] = row ? (v ? v->valuedouble : 0) : i == j;
                }
            }
            s->ok = 1;
            break;
        }
    }
}

// in = bottom-left, top-left, top-right, bottom-right (x,y pairs); uvmid keeps one texture row
static void draw_spr(const Spr *s, const float *in, int cols, int uvmid, unsigned int color) {
    float o[8];
    for (int i = 0; i < 8; i++) {
        o[i] = 0;
        for (int j = 0; j < 8; j++) o[i] += s->m[i][j] * in[j];
    }
    vita2d_texture_vertex *v = vita2d_pool_memalign((cols + 1) * 2 * sizeof(*v), sizeof(*v));
    if (!v) return;
    float mid = (s->v0 + s->v1) / 2;
    for (int i = 0; i <= cols; i++) {
        float k = (float)i / cols, u = s->u0 + (s->u1 - s->u0) * k;
        v[i * 2] = (vita2d_texture_vertex){o[2] + (o[4] - o[2]) * k, o[3] + (o[5] - o[3]) * k, .5f, u, uvmid ? mid : s->v0};
        v[i * 2 + 1] = (vita2d_texture_vertex){o[0] + (o[6] - o[0]) * k, o[1] + (o[7] - o[1]) * k, .5f, u, uvmid ? mid : s->v1};
    }
    vita2d_draw_array_textured(atlas, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, (cols + 1) * 2, color);
}
static void lane_quad(float *q, float l1, float r1, float s1, float l2, float r2, float s2) {
    float v[8] = {px(l1, s1), py(s1), px(l2, s2), py(s2), px(r2, s2), py(s2), px(r1, s1), py(s1)};
    memcpy(q, v, sizeof v);
}

// returns 0 if the skin has no sprite for this note
static int skin_note(int kind, int width, float lane, float s) {
    if (!atlas) return 0;
    const Spr *p = sk_note[sk_note[kind][1].ok ? kind : K_TAP];
    if (!p[1].ok) return 0;
    float k = NK, capf = k < 1 ? 0.4f + 0.6f * k : 1;
    float cap = (width > 1.2f ? .5f : width * .3f) * capf, top = s * (1 - .065f * k), bot = s * (1 + .065f * k), q[8];
    lane_quad(q, lane + cap, lane + width - cap, bot, lane + cap, lane + width - cap, top);
    draw_spr(&p[1], q, 6, 0, 0xFFFFFFFF);
    if (p[0].ok) { lane_quad(q, lane, lane + cap, bot, lane, lane + cap, top); draw_spr(&p[0], q, 1, 0, 0xFFFFFFFF); }
    if (p[2].ok) { lane_quad(q, lane + width - cap, lane + width, bot, lane + width - cap, lane + width, top); draw_spr(&p[2], q, 1, 0, 0xFFFFFFFF); }
    return 1;
}
static void skin_arrow(int crit, int width, float lane, float s) {
    int n = (width + 1) / 2;
    n = n < 1 ? 1 : n > 6 ? 6 : n;
    const Spr *a = &sk_arrow[crit][n - 1];
    if (!atlas || !a->ok) return;
    float w = n * LW * s * arrow_f(), x = px(lane + width / 2.0f, s), y = py(s) - 8 * s * NK;
    float h = w * (a->v1 - a->v0) * atlas_h / ((a->u1 - a->u0) * atlas_w);
    float q[8] = {x - w / 2, y, x - w / 2, y - h, x + w / 2, y - h, x + w / 2, y};
    draw_spr(a, q, 1, 0, 0xFFFFFFFF);
}
static int skin_connector(int crit, int held, float l1, float w1, float s1, float l2, float w2, float s2) {
    const Spr *c = &sk_conn[crit][held && sk_conn[crit][1].ok];
    if (!atlas || !c->ok) return 0;
    float q[8];
    float i1 = trim(w1), i2 = trim(w2);
    lane_quad(q, l1 + .1f + i1, l1 + w1 - .1f - i1, s1, l2 + .1f + i2, l2 + w2 - .1f - i2, s2);
    draw_spr(c, q, 4, 1, RGBA8(255, 255, 255, held ? 230 : 190));
    return 1;
}

static void clear_skin(void) {
    if (atlas) { vita2d_wait_rendering_done(); vita2d_free_texture(atlas); atlas = NULL; }
    memset(sk_note, 0, sizeof sk_note); memset(sk_arrow, 0, sizeof sk_arrow); memset(sk_conn, 0, sizeof sk_conn);
}

// returns the number of note parts found
static int load_skin(const char *dir) {
    char path[300];
    clear_skin();
    snprintf(path, sizeof path, "%s/texture.png", dir);
    atlas = load_atlas(path);
    snprintf(path, sizeof path, "%s/data.gz", dir);
    char *json = gunzip_file(path);
    cJSON *root = json ? cJSON_Parse(json) : NULL, *list = cJSON_GetObjectItem(root, "sprites");
    int found = 0;
    if (atlas && list) {
        vita2d_texture_set_filters(atlas, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
        int tw = atlas_w, th = atlas_h;
        const char *fam[K_N] = {"Normal Note", "Flick Note", "Slide Note", "Critical Note", "Trace Note Green"};
        const char *old[K_N] = {"Note Cyan", "Note Red", "Note Green", "Note Yellow", "Note Green"};
        const char *fall[K_N] = {"#NOTE_HEAD_CYAN", "#NOTE_HEAD_RED", "#NOTE_HEAD_GREEN", "#NOTE_HEAD_YELLOW", NULL};
        const char *part[3] = {"Left", "Middle", "Right"};
        char a[96], b[96];
        for (int k = 0; k < K_N; k++)
            for (int p = 0; p < 3; p++) {
                snprintf(a, sizeof a, "Sekai %s %s", fam[k], part[p]);
                snprintf(b, sizeof b, "Sekai %s %s", old[k], part[p]);
                find_sprite(list, &sk_note[k][p], tw, th, a, b, p == 1 ? fall[k] : NULL);
                found += sk_note[k][p].ok;
            }
        for (int crit = 0; crit < 2; crit++) {
            for (int n = 0; n < 6; n++) {
                snprintf(a, sizeof a, "Sekai %sFlick Arrow Up %d", crit ? "Critical " : "", n + 1);
                snprintf(b, sizeof b, "Sekai Flick Arrow %s Up %d", crit ? "Yellow" : "Red", n + 1);
                find_sprite(list, &sk_arrow[crit][n], tw, th, a, b, NULL);
                found += sk_arrow[crit][n].ok;
            }
            for (int held = 0; held < 2; held++) {
                snprintf(a, sizeof a, "Sekai %s Active Slide Connection %s", crit ? "Critical" : "Normal", held ? "Active" : "Normal");
                snprintf(b, sizeof b, "Sekai Active Slide Connection %s%s", crit ? "Yellow" : "Green", held ? " Active" : "");
                find_sprite(list, &sk_conn[crit][held], tw, th, a, b,
                            crit ? "#NOTE_CONNECTION_YELLOW_SEAMLESS" : "#NOTE_CONNECTION_GREEN_SEAMLESS");
                found += sk_conn[crit][held].ok;
            }
        }
    }
    cJSON_Delete(root);
    free(json);
    if (!found) clear_skin();
    return found;
}

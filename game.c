// Sonolus-server rhythm player for PS Vita (Next SEKAI levels)
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/audioout.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/dirent.h>
#include <vita2d.h>
#include <mpg123.h>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_THREAD_LOCALS
#include "stb_image.h"
#include <math.h>
#include <stdio.h>
#include "chart.h"

#define GRAIN 512
// Note speed 1.0 to 12.0 (stored in tenths), same timing formula as the Next SEKAI engine
static int speed = 60;
static double approach_s;
#define APPROACH approach_s
static void set_speed(int v) {
    speed = v < 10 ? 10 : v > 120 ? 120 : v;
    approach_s = 0.35 + 3.65 * pow((120 - speed) / 110.0, 1.31);
}
// one step per press, repeating while held
static int speed_input(unsigned int held, unsigned int down, unsigned int up) {
    static int frames;
    int dir = (held & up ? 1 : 0) - (held & down ? 1 : 0);
    if (!dir) { frames = 0; return 0; }
    frames++;
    if (frames == 1 || (frames > 20 && frames % 3 == 0)) { set_speed(speed + dir); return 1; }
    return 0;
}
static void save_speed(void) {
    FILE *f = fopen("ux0:data/rhythm/speed.txt", "w");
    if (f) { fprintf(f, "%d\n", speed); fclose(f); }
}

// Note size (visual thickness only) 30% to 150%, steps of 5, saved in size.txt.
// Lane positions, widths, timing and hit detection never use this value.
#define NSIZE_MIN 30
#define NSIZE_MAX 150
#define NSIZE_DEF 100
static int note_size = NSIZE_DEF;
#define NK (note_size / 100.0f)
static void set_size(int v) {
    v = (v + 2) / 5 * 5;
    note_size = v < NSIZE_MIN ? NSIZE_MIN : v > NSIZE_MAX ? NSIZE_MAX : v;
}
// one step per press, repeating while held (dec/inc are button masks)
static int size_input(unsigned int held, unsigned int dec, unsigned int inc) {
    static int frames;
    int dir = (held & inc ? 1 : 0) - (held & dec ? 1 : 0);
    if (!dir) { frames = 0; return 0; }
    frames++;
    if (frames == 1 || (frames > 20 && frames % 3 == 0)) { set_size(note_size + 5 * dir); return 1; }
    return 0;
}
static void save_size(void) {
    FILE *f = fopen("ux0:data/rhythm/size.txt", "w");
    if (f) { fprintf(f, "%d\n", note_size); fclose(f); }
}
// 1.0 at the default size. Slide trails and arrows follow the note size gently so they stay readable.
static float trail_f(void) { return NK < 1 ? 0.5f + 0.5f * NK : 1; }
static float arrow_f(void) { return 0.6f + 0.4f * NK; }
static float trim(float w) { return w * (1 - trail_f()) * 0.5f; }   // inset per side, in lanes

#define LANES 12
#define JY 450.0f
#define VY 20.0f
#define LW 72.0f
#define LEFT (480.0f - LW * LANES / 2)
int _newlib_heap_size_user = 160 * 1024 * 1024;
static vita2d_pgf *font;
#define WHITE RGBA8(255, 255, 255, 255)
#define GOLD RGBA8(255, 220, 90, 255)
#define GREY RGBA8(170, 170, 200, 255)

static volatile int running, restart;
static volatile float level;
static SceUID lock;
static long long played;
static SceUInt64 stamp;
static mpg123_handle *mp3;
static long rate = 44100;
static double bgm_offset;

// 3 second count-in, rounded to whole audio blocks
#define LEAD_SAMPLES ((3 * rate / GRAIN) * GRAIN)
#include "extra.h"

static int audio_thread(SceSize args, void *argp) {
    static short buf[2][GRAIN * 2];
    int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, GRAIN, rate, SCE_AUDIO_OUT_MODE_STEREO);
    long long pos = 0;
    int b = 0;
    restart = 1;
    while (running) {
        if (restart) {
            pos = -(long long)LEAD_SAMPLES;
            mpg123_seek(mp3, bgm_offset > 0 ? (off_t)(bgm_offset * rate) : 0, SEEK_SET);
            restart = 0;
        }
        size_t got = 0;
        memset(buf[b], 0, sizeof buf[b]);
        while (pos >= 0 && got < sizeof buf[b]) {
            size_t d = 0;
            int r = mpg123_read(mp3, (void *)((char *)buf[b] + got), sizeof buf[b] - got, &d);
            got += d;
            if (r != MPG123_OK && r != MPG123_NEW_FORMAT) break;
        }
        long sum = 0;
        for (int i = 0; i < GRAIN * 2; i += 8) sum += abs(buf[b][i]);
        float v = sum / (GRAIN / 4.0f) / 9000.0f;
        level = v > level ? (v > 1 ? 1 : v) : level * 0.93f;
        static int beat;
        int now_beat = pos < 0 ? (int)((-pos + rate - 1) / rate) : 0;
        if (now_beat != beat) { sfx[now_beat ? S_COUNT : S_GO]++; beat = now_beat; }
        mix_sfx(buf[b], GRAIN, rate);
        pos += GRAIN;
        sceAudioOutOutput(port, buf[b]);
        sceKernelLockMutex(lock, 1, NULL);
        played = pos;
        stamp = sceKernelGetProcessTimeWide();
        sceKernelUnlockMutex(lock, 1);
        b ^= 1;
    }
    sceAudioOutReleasePort(port);
    return 0;
}

static double song_time(void) {
    sceKernelLockMutex(lock, 1, NULL);
    long long p = played;
    SceUInt64 s = stamp;
    sceKernelUnlockMutex(lock, 1);
    double since = (sceKernelGetProcessTimeWide() - s) / 1e6;
    if (since > (double)GRAIN / rate) since = (double)GRAIN / rate;
    return (double)(p - 2 * GRAIN) / rate + since;
}

static double note_end(const Note *q) { return q->t[q->n - 1]; }

static float interp(const Note *q, const float *v, double t) {
    for (int i = 1; i < q->n; i++)
        if (t < q->t[i]) {
            double k = (t - q->t[i - 1]) / (q->t[i] - q->t[i - 1]);
            if (k < 0) k = 0;
            return v[i - 1] + (v[i] - v[i - 1]) * (float)k;
        }
    return v[q->n - 1];
}
static float lane_at(const Note *q, double t) { return interp(q, q->lane, t); }
static float wid_at(const Note *q, double t) { return interp(q, q->wid, t); }

static int over(float finger, float lane, float w, float slack) {
    return finger >= lane - slack && finger <= lane + w + slack;
}

static void quad(float x1, float y1, float x2, float y2,
                 float x3, float y3, float x4, float y4, unsigned int c) {
    vita2d_color_vertex *v = vita2d_pool_memalign(4 * sizeof(*v), sizeof(*v));
    if (!v) return;
    float p[8] = {x1, y1, x2, y2, x3, y3, x4, y4};
    for (int i = 0; i < 4; i++)
        v[i] = (vita2d_color_vertex){p[i * 2], p[i * 2 + 1], 0.5f, c};
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, 4);
}

// scale 1 = judgment line, smaller = further away
static float px(float lane, float s) { return 480 + (LEFT + lane * LW - 480) * s; }
static float py(float s) { return VY + (JY - VY) * s; }

static void strip(float l, float r, float s1, float s2, unsigned int c) {
    quad(px(l, s1), py(s1), px(r, s1), py(s1), px(l, s2), py(s2), px(r, s2), py(s2), c);
}

// exponential approach curve: 1 at the judgment line, 1.06^-45 where notes appear
static float scale_at(double ahead) {
    if (ahead < -0.06) ahead = -0.06;
    return powf(1.06f, -45.0f * (float)(ahead / APPROACH));
}

#include "fx.h"
#include "count.h"
static void hit_sound(const Note *q, double d, double now) {
    int flick = q->type == FLICK || (q->type == HOLD && q->end == END_FLICK && q->held && now > q->t[0] + 0.15);
    d = fabs(d);
    sfx[flick ? (q->crit ? S_GOLDFLICK : S_FLICK) : q->type == TRACE ? S_TRACE :
        q->crit ? S_GOLD : d <= 0.042 ? S_PERFECT : d <= 0.083 ? S_GREAT : S_GOOD]++;
}
static unsigned a_hit(double d) {
    d = fabs(d);
    return d <= 0.042 ? RGBA(110, 225, 255, 235) : d <= 0.083 ? RGBA(255, 110, 215, 225) : RGBA(120, 255, 150, 215);
}
static int offset_ms;

// draws one note: hold body, heads and arrows (shared by gameplay and the options preview)
static void draw_note(const Note *q, double now) {
    if (q->type == HOLD) {
        double a = q->held && now > q->t[0] ? now : q->t[0];
        double b = note_end(q);
        if (b > now + APPROACH) b = now + APPROACH;
        for (int k = 0; k < 32 && b > a; k++) {
            double t1 = a + (b - a) * k / 32, t2 = a + (b - a) * (k + 1) / 32;
            float s1 = scale_at(t1 - now), s2 = scale_at(t2 - now);
            float l1 = lane_at(q, t1), l2 = lane_at(q, t2);
            float w1 = wid_at(q, t1), w2 = wid_at(q, t2);
            if (!skin_connector(q->crit, q->held, l1, w1, s1, l2, w2, s2)) {
                float i1 = trim(w1), i2 = trim(w2);
                quad(px(l1 + .2f + i1, s1), py(s1), px(l1 + w1 - .2f - i1, s1), py(s1),
                     px(l2 + .2f + i2, s2), py(s2), px(l2 + w2 - .2f - i2, s2), py(s2),
                     q->held ? RGBA8(120, 255, 200, 190) : RGBA8(90, 230, 170, 110));
                quad(px(l1 + w1 * .4f, s1), py(s1), px(l1 + w1 * .6f, s1), py(s1),
                     px(l2 + w2 * .4f, s2), py(s2), px(l2 + w2 * .6f, s2), py(s2), RGBA8(255, 255, 255, 60));
            }
        }
        int gold = q->crit;
        unsigned int c = gold ? RGBA8(255, 210, 60, 255) : RGBA8(90, 255, 170, 255);
        int live = q->held && now > q->t[0];
        draw_head(live ? (int)wid_at(q, now) : (int)q->wid[0], live ? 0 : q->t[0] - now,
                  live ? lane_at(q, now) : q->lane[0], c, 0);
        if (note_end(q) - now <= APPROACH)
            draw_head((int)q->wid[q->n - 1], note_end(q) - now, q->lane[q->n - 1],
                      q->end == END_FLICK ? RGBA8(255, 90, 190, 255) : c, q->end == END_FLICK);
    } else {
        draw_head((int)q->wid[0], q->t[0] - now, q->lane[0],
                  q->crit ? RGBA8(255, 210, 60, 255) :
                  q->type == FLICK ? RGBA8(255, 90, 190, 255) : q->type == TRACE ? RGBA8(150, 255, 190, 190) : RGBA8(80, 220, 255, 255),
                  q->type == FLICK);
    }
}

static const char *play(const char *dir) {
    char path[256];
    snprintf(path, sizeof path, "%s/level.gz", dir);
    char *json = gunzip_file(path);
    int bad = !json || parse_level(json, &bgm_offset);
    free(json);
    if (bad) return "Could not read this chart";
    snprintf(path, sizeof path, "%s/song.mp3", dir);
    mp3 = mpg123_new(NULL, NULL);
    int ch, enc;
    if (mpg123_open(mp3, path) != MPG123_OK || mpg123_getformat(mp3, &rate, &ch, &enc) != MPG123_OK) {
        mpg123_delete(mp3);
        return "Could not read this song";
    }
    mpg123_format_none(mp3);
    mpg123_format(mp3, rate, MPG123_STEREO, MPG123_ENC_SIGNED_16);
    double last = 0;
    int total = 0;
    for (int i = 0; i < count; i++) {
        if (note_end(&notes[i]) > last) last = note_end(&notes[i]);
        total += notes[i].type == HOLD ? 1 + !notes[i].softhead + notes[i].nt : 1;
    }
    played = -(long long)LEAD_SAMPLES; stamp = sceKernelGetProcessTimeWide(); running = 1;
    SceUID th = sceKernelCreateThread("audio", audio_thread, 0x10000100, 0x10000, 0, 0, NULL);
    sceKernelStartThread(th, 0, NULL);
    sceKernelDelayThread(60000);

    int perfect = 0, great = 0, good = 0, miss = 0, combo = 0, best = 0;
    const char *word = "";
    double word_at = -9, last_ms = 0;
    memset(bursts, 0, sizeof bursts);
    level = 0;
    static float hist[256][6];
    static int cooling[256];
    int prev_ids[8], prev_n = 0;
    unsigned int old = ~0u;
    int speed_before = speed, size_before = note_size;
    for (;;) {
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);
        unsigned int hit = pad.buttons & ~old;
        old = pad.buttons;
        if (hit & (SCE_CTRL_SELECT | SCE_CTRL_CIRCLE)) break;
        if (hit & SCE_CTRL_UP && tap_volume < 3) tap_volume++;
        if (hit & SCE_CTRL_DOWN && tap_volume > 0) tap_volume--;
        speed_input(pad.buttons, SCE_CTRL_LTRIGGER, SCE_CTRL_RTRIGGER);
        size_input(pad.buttons, SCE_CTRL_SQUARE, SCE_CTRL_TRIANGLE);   // Square thinner, Triangle thicker
        if (hit & SCE_CTRL_LEFT) offset_ms -= 5;
        if (hit & SCE_CTRL_RIGHT) offset_ms += 5;
        if (hit & SCE_CTRL_START) {
            restart = 1;
            while (restart) sceKernelDelayThread(1000);
            sceKernelDelayThread(60000);
            for (int i = 0; i < count; i++) notes[i].held = notes[i].done = notes[i].headed = notes[i].ti = 0;
            perfect = great = good = miss = combo = best = 0;
            word_at = -9;
            memset(bursts, 0, sizeof bursts);
        }
        double now = song_time() - offset_ms / 1000.0;
        SceTouchData td;
        sceTouchPeek(SCE_TOUCH_PORT_FRONT, &td, 1);
        int ids[8], n = td.reportNum > 8 ? 8 : td.reportNum;
        float fl[8];
        int isnew[8], flick[8], down[8];
        for (int i = 0; i < n; i++) {
            int id = ids[i] = td.report[i].id & 255;
            float x = td.report[i].x / 2.0f, y = td.report[i].y / 2.0f;
            fl[i] = (x - LEFT) / LW;
            down[i] = y > 250;
            isnew[i] = 1;
            for (int k = 0; k < prev_n; k++) if (prev_ids[k] == id) isnew[i] = 0;
            if (isnew[i]) { for (int k = 0; k < 6; k++) hist[id][k] = y; cooling[id] = 0; }
            int rising = hist[id][5] - y > 24;
            flick[i] = rising && !cooling[id];
            cooling[id] = rising;
            for (int k = 5; k > 0; k--) hist[id][k] = hist[id][k - 1];
            hist[id][0] = y;
        }
        memcpy(prev_ids, ids, sizeof(int) * n);
        prev_n = n;

#define JUDGE(d) do { double a_ = fabs(d); last_ms = (d) * 1000; word_at = now; \
    if (a_ <= 0.042) { perfect++; word = "PERFECT"; } \
    else if (a_ <= 0.083) { great++; word = "GREAT"; } \
    else { good++; word = "GOOD"; } \
    if (++combo > best) best = combo; } while (0)
#define HIT(d, q_) do { JUDGE(d); burst(lane_at(q_, now), wid_at(q_, now), \
    a_hit(d), now); hit_sound(q_, d, now); } while (0)
#define MISSED() do { miss++; combo = 0; word = "MISS"; word_at = now; last_ms = 0; } while (0)

        // new touches: taps and hold starts
        for (int i = 0; i < n; i++) {
            if (!isnew[i] || !down[i]) continue;
            Note *pick = NULL;
            for (int j = 0; j < count; j++) {
                Note *q = &notes[j];
                if (q->done || q->held || q->type == FLICK || q->type == TRACE || q->softhead || fabs(now - q->t[0]) > 0.125) continue;
                if (!over(fl[i], q->lane[0], q->wid[0], 0.6f)) continue;
                if (!pick || q->t[0] < pick->t[0]) pick = q;
            }
            if (!pick) { sfx[S_EMPTY]++; continue; }
            HIT(now - pick->t[0], pick);
            if (pick->type == HOLD) { pick->held = 1; pick->lost = now; }
            else pick->done = 1;
        }

        for (int j = 0; j < count; j++) {
            Note *q = &notes[j];
            if (q->done) continue;
            double end = note_end(q);
            if (q->type == FLICK) {
                for (int i = 0; i < n && !q->done; i++)
                    if (flick[i] && down[i] && fabs(now - q->t[0]) <= 0.125 &&
                        over(fl[i], q->lane[0], q->wid[0], 1.0f)) {
                        q->done = 1; flick[i] = 0; HIT(now - q->t[0], q);
                    }
            }
            if (q->type == TRACE) {
                for (int i = 0; i < n && !q->done; i++)
                    if (down[i] && now >= q->t[0] - 0.02 && now <= q->t[0] + 0.1 &&
                        over(fl[i], q->lane[0], q->wid[0], 0.8f)) { q->done = 1; HIT(0.0, q); }
            }
            if (q->type == HOLD && q->softhead && !q->headed && now >= q->t[0]) {
                q->headed = 1; q->held = 1; q->lost = now;
            }
            if (q->done) continue;
            if (q->type == HOLD && q->held) {
                int on = 0;
                for (int i = 0; i < n; i++) {
                    if (!down[i] || !over(fl[i], lane_at(q, now), wid_at(q, now), 1.0f)) continue;
                    on = 1;
                    q->lost = now;
                    if (q->end == END_FLICK && flick[i] && fabs(now - end) <= 0.15) {
                        q->done = 1; flick[i] = 0; HIT(now - end, q); break;
                    }
                }
                while (q->ti < q->nt && now >= q->tick[q->ti]) {
                    if (now - q->lost < 0.1) { sfx[q->crit ? S_GOLDTICK : S_TICK]++; perfect++; if (++combo > best) best = combo; }
                    else MISSED();
                    q->ti++;
                }
                if (q->done) continue;
                if (q->end == END_THROUGH && now >= end) {
                    q->done = 1;
                    if (now - q->lost < 0.1) HIT(0.0, q); else MISSED();
                } else if (q->end == END_FLICK) {
                    if (now - q->lost > 0.15 || now > end + 0.15) { q->done = 1; MISSED(); }
                } else if (!on && q->lost >= end - 0.125) {
                    // released near the end: judge the release timing
                    q->done = 1; HIT(now - end, q);
                } else if ((!on && now - q->lost > 0.15) || now > end + 0.125) {
                    q->done = 1; MISSED();   // let go too early, or held too long
                }
            } else if (now - q->t[0] > 0.125) {
                q->done = 1; MISSED();
            }
        }

        vita2d_start_drawing();
        vita2d_clear_screen();
        draw_stage(now, fl, down, n);

        for (int j = count - 1; j >= 0; j--) {
            Note *q = &notes[j];
            if (q->done || q->t[0] - now > APPROACH) continue;
            draw_note(q, now);
        }

        int holding = 0;
        for (int j = 0; j < count; j++) {   // sparkle while a hold is kept down
            Note *q = &notes[j];
            if (q->type != HOLD || !q->held || q->done || now - q->lost > 0.05 || now < q->t[0]) continue;
            if (holding < 2) holding = q->crit ? 2 : 1;
            float x = px(lane_at(q, now) + wid_at(q, now) / 2, 1), r = 46 + 10 * sinf(now * 22);
            ring(x, JY, r, r * 0.4f, 6, RGBA(140, 255, 210, 220));
        }
        hold_on = holding;
        draw_bursts(now);
        char line[200];
        long long live = total ? (1000000LL * perfect + 700000LL * great + 400000LL * good) / total : 0;
        draw_hud(live, combo, word, now - word_at, last_ms, now / last);
        snprintf(line, sizeof line, "Speed %d.%d (L/R)  Size %d%% (Sq/Tri)  offset %+d ms  volume %d (up/down)  START restart  O back",
                 speed / 10, speed % 10, note_size, offset_ms, tap_volume);
        vita2d_pgf_draw_text(font, 12, 536, RGBA(170, 170, 200, 150), 0.7f, line);
        draw_count(now);
        if (now > last + 1.5) {
            vita2d_draw_rectangle(230, 110, 500, 300, RGBA8(10, 10, 24, 240));
            long long score = total ? (1000000LL * perfect + 700000LL * great + 400000LL * good) / total : 0;
            const char *label[] = {"Score", "Max combo", "Perfect", "Great", "Good", "Miss"};
            long long val[] = {score, best, perfect, great, good, miss};
            for (int i = 0; i < 6; i++) {
                snprintf(line, sizeof line, "%s:  %lld", label[i], val[i]);
                vita2d_pgf_draw_text(font, 350, 160 + i * 36, i ? WHITE : GOLD, 1.3f, line);
            }
            vita2d_pgf_draw_text(font, 350, 390, GREY, 1.0f, "START replay    O back");
        }
        vita2d_end_drawing();
        vita2d_swap_buffers();
    }
    if (speed != speed_before) save_speed();
    if (note_size != size_before) save_size();
    hold_on = 0;
    running = 0;
    sceKernelWaitThreadEnd(th, NULL, NULL);
    sceKernelDeleteThread(th);
    mpg123_close(mp3);
    mpg123_delete(mp3);
    return "";
}

#include "online.h"

// Original synthesized sounds, designed from scratch
enum { S_PERFECT, S_GREAT, S_GOOD, S_GOLD, S_FLICK, S_GOLDFLICK, S_TICK, S_GOLDTICK,
       S_TRACE, S_COUNT, S_GO, S_EMPTY, S_N };
static volatile int sfx[S_N], tap_volume = 2, hold_on;   // hold_on: 0 none, 1 normal, 2 gold

#include "pack.h"

static float tone(float t, float f) { return sinf(6.2832f * f * t); }

static void mix_sfx(short *out, int frames, int rate) {
    static int heard[S_N], at[S_N], on[S_N];
    static const float len[S_N] = {.11f, .10f, .08f, .30f, .20f, .34f, .07f, .11f, .05f, .12f, .35f, .03f};
    static unsigned noise = 1;
    static float low, hum, t_hum, loop_at;
    static float pos_[S_N];
    for (int k = 0; k < S_N; k++)
        if (heard[k] != sfx[k]) { heard[k] = sfx[k]; at[k] = 0; on[k] = 1; pos_[k] = 0; }
    for (int i = 0; i < frames; i++) {
        noise = noise * 1103515245 + 12345;
        float hiss = ((int)(noise >> 16 & 255) - 128) / 128.0f, mix = 0;
        low += (hiss - low) * 0.25f;                     // softened noise
        for (int k = 0; k < S_N; k++) {
            if (!on[k]) continue;
            if (clips[k].pcm) {
                int j = (int)pos_[k];
                if (j >= clips[k].n) { on[k] = 0; continue; }
                mix += clips[k].pcm[j] / (tap_volume ? 2.0f * 4000 : 1e9f);   // pack level at volume 2
                pos_[k] += (float)clips[k].rate / rate;
                continue;
            }
            float t = (float)at[k]++ / rate, e = 1 - t / len[k];
            if (e <= 0) { on[k] = 0; continue; }
            float a = t < .002f ? t * 500 : 1, p = e * e * e, v = 0;
            float thump = tone(t, 240 - 700 * t) * (t < .05f ? 1 - t * 20 : 0);
            if (k == S_PERFECT) v = thump * .8f + (tone(t, 1175) + .5f * tone(t, 1760)) * p * .5f;
            if (k == S_GREAT)   v = thump * .7f + tone(t, 988) * p * .55f;
            if (k == S_GOOD)    v = thump * .7f + tone(t, 660) * p * .4f;
            if (k == S_GOLD)    v = thump * .7f + (tone(t, 1319) + tone(t, 1661) * .7f + tone(t, 1976) * .6f) * e * e * .33f;
            if (k == S_FLICK)   v = (low * .9f + tone(t, 500 + 3500 * t) * .45f) * sinf(3.1416f * t / len[k]);
            if (k == S_GOLDFLICK)
                v = (low * .7f + tone(t, 600 + 3000 * t) * .35f) * sinf(3.1416f * t / len[k])
                    + (tone(t, 2093) + tone(t, 2637) * .7f) * e * e * .25f;
            if (k == S_TICK)     v = tone(t, 1480) * p * .45f;
            if (k == S_GOLDTICK) v = (tone(t, 1976) + tone(t, 2960) * .5f) * p * .4f;
            if (k == S_TRACE)    v = tone(t, 2350) * p * .35f;
            if (k == S_COUNT)    v = tone(t, 660) * e * .6f;
            if (k == S_GO)       v = (tone(t, 1320) + tone(t, 1980) * .5f) * e * .5f;
            if (k == S_EMPTY)    v = low * p * .35f;
            mix += v * a;
        }
        static int kind = 1;
        if (hold_on) kind = hold_on;
        hum += ((hold_on ? 1.0f : 0.0f) - hum) * 0.002f;   // gentle fade in and out
        const Clip *loop = &clips[kind == 2 ? C_GOLDHOLD : C_HOLD];
        if (hum > 0.001f && loop->pcm) {
            mix += loop->pcm[(int)loop_at % loop->n] * hum / (2.0f * 4000);
            loop_at += (float)loop->rate / rate;
            if (loop_at >= loop->n) loop_at -= loop->n;
        } else if (hum > 0.001f) {
            float f = kind == 2 ? 659 : 440;
            t_hum += 1.0f / rate;
            if (t_hum >= 1) t_hum -= 1;                    // whole-number pitches wrap cleanly
            mix += (tone(t_hum, f) + .5f * tone(t_hum, f * 2)) * (.8f + .2f * tone(t_hum, 8)) * hum * .09f;
        }
        int add = mix * tap_volume * 4000;
        for (int c = 0; c < 2; c++) {
            int m = out[i * 2 + c] + add;
            out[i * 2 + c] = m > 32767 ? 32767 : m < -32768 ? -32768 : m;
        }
    }
}

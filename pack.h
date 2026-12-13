// Sound packs from a Sonolus server. Clips replace the built-in sounds; missing ones fall back.
#include "zipread.h"
typedef struct { short *pcm; int n; long rate; } Clip;
enum { C_HOLD = S_N, C_GOLDHOLD, C_N };
static Clip clips[C_N];
static const char *clip_names[C_N] = {
    [S_PERFECT] = "#PERFECT", [S_GREAT] = "#GREAT", [S_GOOD] = "#GOOD",
    [S_GOLD] = "Sekai Critical Tap", [S_FLICK] = "#PERFECT_ALTERNATIVE",
    [S_GOLDFLICK] = "Sekai Critical Flick", [S_TICK] = "Sekai Tick",
    [S_GOLDTICK] = "Sekai Critical Tick", [S_TRACE] = "Sekai Trace",
    [C_HOLD] = "#HOLD", [C_GOLDHOLD] = "Sekai Critical Hold",
};

static void clear_clips(void) {
    for (int i = 0; i < C_N; i++) { free(clips[i].pcm); clips[i] = (Clip){0}; }
}

// MP3 or 16-bit WAV bytes -> mono samples
static int decode_clip(const unsigned char *d, size_t n, Clip *c) {
    const int limit = 48000 * 15;
    if (n > 44 && !memcmp(d, "RIFF", 4)) {
        int ch = 0;
        for (size_t p = 12; p + 8 <= n; p += 8 + le32(d + p + 4) + (le32(d + p + 4) & 1)) {
            size_t len = le32(d + p + 4);
            if (len > n - p - 8) len = n - p - 8;
            if (!memcmp(d + p, "fmt ", 4) && len >= 16) {
                if (le16(d + p + 8) != 1 || le16(d + p + 22) != 16) return 0;
                ch = le16(d + p + 10); c->rate = le32(d + p + 12);
            } else if (!memcmp(d + p, "data", 4) && ch) {
                int frames = len / (2 * ch);
                c->n = frames > limit ? limit : frames;
                c->pcm = malloc(c->n * 2 + 2);
                for (int i = 0; c->pcm && i < c->n; i++) c->pcm[i] = le16(d + p + 8 + i * 2 * ch);
                return c->pcm != NULL;
            }
        }
        return 0;
    }
    const char *tmp = "ux0:data/rhythm/clip.tmp";
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    fwrite(d, 1, n, f);
    fclose(f);
    mpg123_handle *m = mpg123_new(NULL, NULL);
    int ch, enc, ok = 0;
    if (mpg123_open(m, tmp) == MPG123_OK && mpg123_getformat(m, &c->rate, &ch, &enc) == MPG123_OK &&
        enc == MPG123_ENC_SIGNED_16) {
        c->pcm = malloc(limit * 2);
        short buf[4096];
        size_t done;
        while (c->pcm && c->n < limit) {
            int r = mpg123_read(m, (void *)buf, sizeof buf, &done);
            for (size_t i = 0; i < done / 2 / ch && c->n < limit; i++) c->pcm[c->n++] = buf[i * ch];
            if (r != MPG123_OK && r != MPG123_NEW_FORMAT) break;
        }
        ok = c->n > 0;
    }
    mpg123_delete(m);
    remove(tmp);
    return ok;
}

// returns how many sounds were loaded from the folder
static int load_pack(const char *dir) {
    char path[300];
    clear_clips();
    snprintf(path, sizeof path, "%s/data.gz", dir);
    char *json = gunzip_file(path);
    snprintf(path, sizeof path, "%s/audio.zip", dir);
    FILE *f = fopen(path, "rb");
    unsigned char *z = NULL;
    long size = 0;
    if (f) {
        fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
        if (size > 0 && size < 16 << 20 && (z = malloc(size)) && fread(z, 1, size, f) != (size_t)size) size = 0;
        fclose(f);
    }
    int loaded = 0;
    cJSON *root = json ? cJSON_Parse(json) : NULL, *e;
    cJSON_ArrayForEach(e, cJSON_GetObjectItem(root, "clips")) {
        cJSON *name = cJSON_GetObjectItem(e, "name"), *file = cJSON_GetObjectItem(e, "filename");
        if (!z || !cJSON_IsString(name) || !cJSON_IsString(file)) continue;
        for (int i = 0; i < C_N; i++) {
            if (!clip_names[i] || clips[i].pcm || strcmp(name->valuestring, clip_names[i])) continue;
            size_t len;
            unsigned char *d = zip_get(z, size, file->valuestring, &len);
            if (d && decode_clip(d, len, &clips[i])) loaded++;
            else { free(clips[i].pcm); clips[i] = (Clip){0}; }
            free(d);
        }
    }
    cJSON_Delete(root);
    free(json);
    free(z);
    return loaded;
}

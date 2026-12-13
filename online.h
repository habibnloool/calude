// Server browsing, downloads and the song menu
#include <curl/curl.h>
#include <pthread.h>
#include <openssl/ssl.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/err.h>
#include <psp2/sysmodule.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/ime_dialog.h>
#include <psp2/common_dialog.h>
#include <psp2/apputil.h>

#define ROOT "ux0:data/rhythm"
#define LEVELS ROOT "/levels"
static char server[200] = "https://sonolus.sekai.best";

typedef struct { char name[96], title[160], info[64], data[256], bgm[256]; } Item;
static Item items[200];
static int nitems, pages = 1, page;
static char keywords[128], status[200];

static void frame_text(const char *a, const char *b) {
    vita2d_start_drawing();
    vita2d_clear_screen();
    vita2d_pgf_draw_text(font, 60, 240, WHITE, 1.3f, a);
    vita2d_pgf_draw_text(font, 60, 290, GREY, 1.0f, b);
    vita2d_end_drawing();
    vita2d_swap_buffers();
}

typedef struct { char *s; size_t n; } Mem;
static size_t to_mem(char *p, size_t a, size_t b, void *u) {
    Mem *m = u;
    char *s = realloc(m->s, m->n + a * b + 1);
    if (!s) return 0;
    memcpy(s + m->n, p, a * b);
    m->s = s; m->n += a * b; s[m->n] = 0;
    return a * b;
}
static const char *what = "";
static int progress(void *u, curl_off_t total, curl_off_t now, curl_off_t a, curl_off_t b) {
    static SceUInt64 last;
    SceCtrlData pad;
    sceCtrlPeekBufferPositive(0, &pad, 1);
    if (pad.buttons & SCE_CTRL_CIRCLE) return 1;
    if (sceKernelGetProcessTimeWide() - last > 100000) {
        last = sceKernelGetProcessTimeWide();
        char line[80];
        snprintf(line, sizeof line, "%d KB   (O to cancel)", (int)(now / 1024));
        frame_text(what, line);
    }
    return 0;
}

// Certificate list: bundled in the VPK (app0:), or a copy kept on the memory card as a fallback.
#define CA_COPY ROOT "/cacert.pem"
static int readable(const char *p) { FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
static const char *ca_file(void) {
    return readable("app0:cacert.pem") ? "app0:cacert.pem" : readable(CA_COPY) ? CA_COPY : "app0:cacert.pem";
}
#include "cacert_data.h"
// Makes sure a certificate file exists: the VPK's copy if present, otherwise the one built into the app,
// written to the memory card. Rewritten if the existing copy has the wrong size.
static void keep_ca_copy(void) {
    if (readable("app0:cacert.pem")) return;
    FILE *chk = fopen(CA_COPY, "rb");
    long have = -1;
    if (chk) { fseek(chk, 0, SEEK_END); have = ftell(chk); fclose(chk); }
    if (have == (long)ca_embedded_len) return;
    FILE *out = fopen(CA_COPY, "wb");
    if (out) { fwrite(ca_embedded, 1, ca_embedded_len, out); fclose(out); }
}

// Diagnostics shown under the song list after a network error, and an opt-in switch for HTTPS certificate checking.
static char net_detail[300], net_ver[200];
static int insecure;   // 1 = do not verify certificates (Options menu, saved in insecure.txt)
static void save_insecure(void) {
    FILE *f = fopen(ROOT "/insecure.txt", "w");
    if (f) { fprintf(f, "%d\n", insecure); fclose(f); }
}

// Loads the built-in certificate bundle into the connection's trust store ourselves, one certificate at a time,
// so a single certificate the SSL library dislikes cannot make the whole load fail (libcurl's own loader aborts).
static int ca_added, ca_total;
static char ca_err[160];
static void ca_fill(X509_STORE *store) {
    BIO *bio = BIO_new_mem_buf((void *)ca_embedded, (int)ca_embedded_len);
    ca_added = ca_total = 0;
    ca_err[0] = 0;
    ERR_clear_error();
    if (!store || !bio) { snprintf(ca_err, sizeof ca_err, "no store/bio"); if (bio) BIO_free(bio); return; }
    X509 *x;
    while ((x = PEM_read_bio_X509(bio, NULL, NULL, NULL))) {
        ca_total++;
        if (X509_STORE_add_cert(store, x)) ca_added++;
        else {
            unsigned long e = ERR_get_error();
            if (ERR_GET_REASON(e) == X509_R_CERT_ALREADY_IN_HASH_TABLE) ca_added++;
            else if (!ca_err[0]) snprintf(ca_err, sizeof ca_err, "cert %d: %s", ca_total, ERR_error_string(e, NULL));
        }
        X509_free(x);
    }
    ERR_clear_error();
    BIO_free(bio);
    if (!ca_total && !ca_err[0]) snprintf(ca_err, sizeof ca_err, "no certificate could be read");
}
static CURLcode ca_load_cb(CURL *c, void *ssl_ctx, void *user) {
    ca_fill(SSL_CTX_get_cert_store((SSL_CTX *)ssl_ctx));
    return CURLE_OK;
}

static int http(const char *url, curl_write_callback fn, void *out) {
    char full[600];
    snprintf(full, sizeof full, "%s%s", url[0] == '/' ? server : "", url);
    CURL *c = curl_easy_init();
    curl_easy_setopt(c, CURLOPT_URL, full);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, fn);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, out);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "VitaRhythm/0.1");
    static char errbuf[CURL_ERROR_SIZE];
    errbuf[0] = 0;
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errbuf);
    ca_added = ca_total = 0; ca_err[0] = 0;
    curl_easy_setopt(c, CURLOPT_SSL_CTX_FUNCTION, ca_load_cb);   // trust store filled by ca_load_cb, no CA file involved
    if (insecure) {
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    }
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 100L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 20L);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progress);
    CURLcode r = curl_easy_perform(c);
    curl_easy_cleanup(c);
    if (r) {
        snprintf(status, sizeof status, "Network error %d: %s", r, curl_easy_strerror(r));
        snprintf(net_detail, sizeof net_detail, "%s | certs added %d of %d %s", errbuf, ca_added, ca_total, ca_err);
        snprintf(net_ver, sizeof net_ver, "%s", curl_version());
    }
    return r;
}

static int download(const char *url, const char *path) {
    char part[300];
    snprintf(part, sizeof part, "%s.part", path);
    FILE *f = fopen(part, "wb");
    if (!f) { snprintf(status, sizeof status, "Cannot write to memory card"); return -1; }
    int r = http(url, (curl_write_callback)fwrite, f);
    if (fclose(f)) r = -1;
    if (r) { remove(part); return -1; }
    remove(path);
    return rename(part, path);
}

static const char *str(cJSON *o, const char *k) {
    cJSON *v = cJSON_GetObjectItem(o, k);
    return cJSON_IsString(v) ? v->valuestring : "";
}
static void localize(const char *s, char *out, size_t n) {
    cJSON *j = strncmp(s, "##LOCALIZE:", 11) ? NULL : cJSON_Parse(s + 11);
    const char *langs[] = {"en", "ja", "zht", "ko"};
    for (int i = 0; j && i < 4; i++)
        if (*str(j, langs[i])) { s = str(j, langs[i]); break; }
    snprintf(out, n, "%s", s);
    cJSON_Delete(j);
}
static int safe_name(const char *s) {
    if (!*s) return 0;
    for (; *s; s++) if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_", *s)) return 0;
    return 1;
}

#include "packmenu.h"

static void load_page(void) {
    char url[600];
    char *esc = curl_easy_escape(NULL, keywords, 0);
    // plain list when not searching: the address known to return levels
    if (*keywords)
        snprintf(url, sizeof url, "/sonolus/levels/list?type=advanced&page=%d&keywords=%s", page, esc ? esc : "");
    else if (page)
        snprintf(url, sizeof url, "/sonolus/levels/list?page=%d", page);
    else
        snprintf(url, sizeof url, "/sonolus/levels/list");
    curl_free(esc);
    Mem m = {0};
    nitems = 0; status[0] = 0; net_detail[0] = 0; what = "Loading level list...";
    if (!http(url, to_mem, &m) && m.s) {
        cJSON *root = cJSON_Parse(m.s), *e;
        cJSON *pc = cJSON_GetObjectItem(root, "pageCount");
        pages = pc ? pc->valueint : 1;
        int got = cJSON_GetArraySize(cJSON_GetObjectItem(root, "items"));
        const char *engine = "";
        cJSON_ArrayForEach(e, cJSON_GetObjectItem(root, "items")) {
            Item *it = &items[nitems];
            engine = str(cJSON_GetObjectItem(e, "engine"), "name");
            if (nitems >= 200 || !safe_name(str(e, "name")) ||
                !strstr(str(cJSON_GetObjectItem(e, "engine"), "name"), "next-")) continue;
            snprintf(it->name, sizeof it->name, "%s", str(e, "name"));
            localize(str(e, "title"), it->title, sizeof it->title);
            const char *diff = strrchr(it->name, '-');
            cJSON *r = cJSON_GetObjectItem(e, "rating");
            snprintf(it->info, sizeof it->info, "%s %d", diff ? diff + 1 : "", r ? r->valueint : 0);
            snprintf(it->data, sizeof it->data, "%s", str(cJSON_GetObjectItem(e, "data"), "url"));
            snprintf(it->bgm, sizeof it->bgm, "%s", str(cJSON_GetObjectItem(e, "bgm"), "url"));
            nitems++;
        }
        if (!root)
            snprintf(status, sizeof status, "Unreadable reply (%d KB): %.60s", (int)(m.n / 1024), m.s);
        else if (!got)
            snprintf(status, sizeof status, "Server sent 0 levels (%d KB). Press X to retry", (int)(m.n / 1024));
        else if (!nitems)
            snprintf(status, sizeof status, "%d levels, none supported. Engine: %.40s", got, engine);
        cJSON_Delete(root);
    }
    if (!m.s && !status[0]) snprintf(status, sizeof status, "Empty reply. Press X to retry");
    free(m.s);
}

static void load_saved(void) {
    nitems = 0; status[0] = 0;
    SceUID d = sceIoDopen(LEVELS);
    SceIoDirent e;
    memset(&e, 0, sizeof e);
    while (d >= 0 && nitems < 200 && sceIoDread(d, &e) > 0) {
        char path[400];
        snprintf(path, sizeof path, LEVELS "/%s/title.txt", e.d_name);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        Item *it = &items[nitems++];
        memset(it, 0, sizeof *it);
        snprintf(it->name, sizeof it->name, "%.95s", e.d_name);
        if (fgets(it->title, sizeof it->title, f)) it->title[strcspn(it->title, "\n")] = 0;
        if (fgets(it->info, sizeof it->info, f)) it->info[strcspn(it->info, "\n")] = 0;
        fclose(f);
    }
    if (d >= 0) sceIoDclose(d);
    if (!nitems) snprintf(status, sizeof status, "Nothing downloaded yet");
}

// asks first, then removes the song's folder from the memory card
static void delete_item(const Item *it) {
    unsigned int old = ~0u;
    for (;;) {
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);
        unsigned int hit = pad.buttons & ~old;
        old = pad.buttons;
        if (hit & SCE_CTRL_CIRCLE) return;
        if (hit & SCE_CTRL_CROSS) break;
        frame_text("Delete this song from your Vita?", "X delete     O keep");
    }
    const char *files[] = {"level.gz", "song.mp3", "title.txt", "level.gz.part", "song.mp3.part"};
    char dir[220], path[260];
    if (!*it->name || strchr(it->name, '/') || !strcmp(it->name, ".") || !strcmp(it->name, "..")) return;
    snprintf(dir, sizeof dir, LEVELS "/%s", it->name);
    for (int i = 0; i < 5; i++) {
        snprintf(path, sizeof path, "%s/%s", dir, files[i]);
        sceIoRemove(path);
    }
    sceIoRmdir(dir);
}

static void open_item(const Item *it) {
    char dir[200], path[256];
    snprintf(dir, sizeof dir, LEVELS "/%s", it->name);
    sceIoMkdir(dir, 0777);
    snprintf(path, sizeof path, "%s/title.txt", dir);
    FILE *f = fopen(path, "r");
    if (f) fclose(f);
    else {
        status[0] = 0;
        what = "Downloading chart...";
        snprintf(path, sizeof path, "%s/level.gz", dir);
        if (download(it->data, path)) return;
        what = "Downloading song...";
        snprintf(path, sizeof path, "%s/song.mp3", dir);
        if (download(it->bgm, path)) return;
        snprintf(path, sizeof path, "%s/title.txt", dir);
        if ((f = fopen(path, "w"))) { fprintf(f, "%s\n%s\n", it->title, it->info); fclose(f); }
    }
    snprintf(status, sizeof status, "%s", play(dir));
}

// on-screen keyboard; returns 1 and fills out (UTF-8) if confirmed
static int ask_text(const SceWChar16 *title, const char *initial, int url, char *out, size_t size) {
    static SceWChar16 text[200], start[200];
    int len = 0;
    for (; initial[len] && len < 190; len++) start[len] = (unsigned char)initial[len];
    start[len] = 0;
    SceImeDialogParam p;
    sceImeDialogParamInit(&p);
    p.type = url ? SCE_IME_TYPE_BASIC_LATIN : SCE_IME_TYPE_DEFAULT;
    p.title = title;
    p.maxTextLength = url ? 180 : 40;
    p.initialText = start;
    p.inputTextBuffer = text;
    if (sceImeDialogInit(&p) < 0) return 0;
    while (sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED) {
        vita2d_start_drawing();
        vita2d_clear_screen();
        vita2d_end_drawing();
        vita2d_common_dialog_update();
        vita2d_swap_buffers();
    }
    SceImeDialogResult res = {0};
    sceImeDialogGetResult(&res);
    sceImeDialogTerm();
    if (res.button != SCE_IME_DIALOG_BUTTON_ENTER) return 0;
    char *o = out;
    for (SceWChar16 *s = text; *s && o < out + size - 4; s++) {
        unsigned c = *s;
        if (c < 0x80) *o++ = c;
        else if (c < 0x800) { *o++ = 0xC0 | c >> 6; *o++ = 0x80 | (c & 63); }
        else { *o++ = 0xE0 | c >> 12; *o++ = 0x80 | (c >> 6 & 63); *o++ = 0x80 | (c & 63); }
    }
    *o = 0;
    return 1;
}

// accepts "host", "https://host/" or a page link such as https://host/levels/info
static void set_server(const char *typed) {
    char u[200];
    while (*typed == ' ') typed++;
    if (!*typed) return;
    snprintf(u, sizeof u, "%s%s", strstr(typed, "://") ? "" : "https://", typed);
    u[strcspn(u, " ?#")] = 0;
    char *host = strstr(u, "://") + 3;
    const char *pages_[] = {"/sonolus", "/levels", "/effects"};
    for (int i = 0; i < 3; i++) {
        char *p = strstr(host, pages_[i]);
        if (p && (p[strlen(pages_[i])] == '/' || !p[strlen(pages_[i])])) *p = 0;
    }
    size_t n = strlen(u);
    while (n && u[n - 1] == '/') u[--n] = 0;
    strcpy(server, u);
    FILE *f = fopen(ROOT "/server.txt", "w");
    if (f) { fprintf(f, "%s\n", server); fclose(f); }
}

// Options > "Test connection": checks threads, OpenSSL certificate loading and one real HTTPS request, shown on screen
static void net_test(void) {
    static char L[14][220];
    int n = 0;
#define LINE(...) do { if (n < 14) snprintf(L[n++], 220, __VA_ARGS__); } while (0)
    frame_text("Testing connection...", "please wait");
    LINE("%s", curl_version());
    pthread_mutex_t m; pthread_rwlock_t rw;
    int a = pthread_mutex_init(&m, NULL), b = pthread_mutex_lock(&m), c = pthread_mutex_unlock(&m);
    int d = pthread_rwlock_init(&rw, NULL), e = pthread_rwlock_wrlock(&rw), f = pthread_rwlock_unlock(&rw);
    LINE("1 threads: mutex %d/%d/%d  rwlock %d/%d/%d  (0 = ok)", a, b, c, d, e, f);
    ERR_clear_error();
    X509_STORE *st = X509_STORE_new();
    ca_fill(st);
    LINE("2 plain store: %s, certs %d of %d %s", st ? "created" : "FAILED", ca_added, ca_total, ca_err);
    if (st) X509_STORE_free(st);
    SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
    LINE("3 SSL_CTX: %s", ctx ? "created" : "FAILED");
    if (ctx) {
        ca_fill(SSL_CTX_get_cert_store(ctx));
        LINE("4 ssl store: certs %d of %d %s", ca_added, ca_total, ca_err);
        SSL_CTX_free(ctx);
    }
    Mem mem = {0};
    what = "Testing..."; status[0] = 0;
    int r = http("/sonolus/info", to_mem, &mem);
    LINE("5 HTTPS request (check %s): code %d, %d bytes", insecure ? "OFF" : "ON", r, (int)mem.n);
    if (r) { LINE("6 %.200s", status); LINE("7 %.200s", net_detail); }
    free(mem.s);
    status[0] = 0;
#undef LINE
    unsigned int old = ~0u;
    for (;;) {
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);
        unsigned int hit = pad.buttons & ~old;
        old = pad.buttons;
        if (hit & SCE_CTRL_CIRCLE) return;
        vita2d_start_drawing();
        vita2d_clear_screen();
        vita2d_pgf_draw_text(font, 30, 34, GOLD, 1.2f, "Connection test");
        for (int i = 0; i < n; i++) vita2d_pgf_draw_text(font, 20, 70 + i * 30, WHITE, 0.62f, L[i]);
        vita2d_pgf_draw_text(font, 30, 530, GREY, 0.9f, "O back");
        vita2d_end_drawing();
        vita2d_swap_buffers();
    }
}

// Options (START): live note preview, size, speed and the sound pack / skin browsers
static void options_menu(void) {
    static Note pv[6];
    static const char *label[6] = {"Note size", "Note speed", "Sound packs", "Skins", "HTTPS certificate check", "Test connection"};
    int sel = 0, dirty_size = 0, dirty_speed = 0;
    unsigned int old = ~0u;
    for (;;) {
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);
        unsigned int hit = pad.buttons & ~old;
        old = pad.buttons;
        if (hit & (SCE_CTRL_CIRCLE | SCE_CTRL_START)) break;
        if (hit & SCE_CTRL_UP) sel = (sel + 5) % 6;
        if (hit & SCE_CTRL_DOWN) sel = (sel + 1) % 6;
        if (sel == 0 && size_input(pad.buttons, SCE_CTRL_LEFT, SCE_CTRL_RIGHT)) dirty_size = 1;
        if (sel == 1 && speed_input(pad.buttons, SCE_CTRL_LEFT, SCE_CTRL_RIGHT)) dirty_speed = 1;
        if (sel == 0 && hit & SCE_CTRL_TRIANGLE) { set_size(NSIZE_DEF); dirty_size = 1; }
        if (!(pad.buttons & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT))) {
            if (dirty_size) { save_size(); dirty_size = 0; }
            if (dirty_speed) { save_speed(); dirty_speed = 0; }
        }
        if (sel == 4 && hit & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT | SCE_CTRL_CROSS)) { insecure = !insecure; save_insecure(); }
        if (hit & SCE_CTRL_CROSS && (sel == 2 || sel == 3)) { asset_menu(sel == 3); old = ~0u; continue; }
        if (hit & SCE_CTRL_CROSS && sel == 5) { net_test(); old = ~0u; continue; }

        // preview notes sit on the judgment line; the two holds trail back from it
        memset(pv, 0, sizeof pv);
        for (int i = 0; i < 6; i++) {
            Note *q = &pv[i];
            q->type = i == 1 ? FLICK : i == 3 ? TRACE : i >= 4 ? HOLD : TAP;
            q->crit = i == 2;
            q->n = 1; q->lane[0] = 2 * i; q->wid[0] = 2;
            if (q->type == HOLD) {
                q->n = 2; q->t[1] = APPROACH * 0.12;
                q->lane[1] = q->lane[0]; q->wid[1] = 2;
                q->end = i == 5 ? END_FLICK : END_RELEASE;
            }
        }
        vita2d_start_drawing();
        vita2d_clear_screen();
        draw_stage(0, NULL, NULL, 0);
        vita2d_draw_rectangle(0, 0, 960, 304, RGBA8(10, 8, 30, 235));
        vita2d_pgf_draw_text(font, 30, 34, GOLD, 1.2f, "Options");
        char line[80];
        for (int i = 0; i < 6; i++) {
            int y = 76 + i * 34;
            if (i == sel) vita2d_draw_rectangle(20, y - 24, 920, 32, RGBA8(60, 60, 120, 255));
            vita2d_pgf_draw_text(font, 30, y, WHITE, 1.0f, label[i]);
            if (i == 0) {
                snprintf(line, sizeof line, "< %d%% >", note_size);
                vita2d_pgf_draw_text(font, 300, y, WHITE, 1.0f, line);
                vita2d_draw_rectangle(460, y - 12, 300, 6, RGBA8(255, 255, 255, 50));
                vita2d_draw_rectangle(460, y - 12, 300.0f * (note_size - NSIZE_MIN) / (NSIZE_MAX - NSIZE_MIN), 6, RGBA8(140, 240, 255, 255));
            } else if (i == 1) {
                snprintf(line, sizeof line, "< %d.%d >", speed / 10, speed % 10);
                vita2d_pgf_draw_text(font, 300, y, WHITE, 1.0f, line);
            } else if (i == 4) {
                vita2d_pgf_draw_text(font, 300, y, insecure ? RGBA8(255, 130, 130, 255) : WHITE, 1.0f,
                                     insecure ? "OFF (unverified - less safe)" : "ON (recommended)");
            }
        }
        vita2d_pgf_draw_text(font, 30, 292, GREY, 0.8f,
            "Up/Down choose   Left/Right change   Triangle reset size   X open   O back");
        for (int i = 5; i >= 0; i--) draw_note(&pv[i], 0);
        vita2d_end_drawing();
        vita2d_swap_buffers();
    }
    if (dirty_size) save_size();
    if (dirty_speed) save_speed();
}

int main(void) {
    vita2d_init_advanced_with_msaa(2 * 1024 * 1024, SCE_GXM_MULTISAMPLE_4X);   // smooth edges
    vita2d_set_clear_color(RGBA8(14, 14, 30, 255));
    font = vita2d_load_default_pgf();
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    SceAppUtilInitParam ip = {0};
    SceAppUtilBootParam bp = {0};
    sceAppUtilInit(&ip, &bp);
    SceCommonDialogConfigParam cfg;
    sceCommonDialogConfigParamInit(&cfg);
    sceCommonDialogSetConfigParam(&cfg);
    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    static char netmem[1 << 20];
    SceNetInitParam np = {netmem, sizeof netmem, 0};
    sceNetInit(&np);
    sceNetCtlInit();
    curl_global_init(CURL_GLOBAL_ALL);
    mpg123_init();
    lock = sceKernelCreateMutex("clock", 0, 0, NULL);
    sceIoMkdir(ROOT, 0777);
    sceIoMkdir(LEVELS, 0777);
    keep_ca_copy();
    FILE *f = fopen(ROOT "/server.txt", "r");   // optional: another server
    if (f) {
        if (fscanf(f, "%199s", server) != 1) strcpy(server, "https://sonolus.sekai.best");
        fclose(f);
    }
    int saved = 0, sel = 0;
    unsigned int old = ~0u;
    load_saved_assets();
    FILE *sf = fopen(ROOT "/speed.txt", "r");
    int sv = 60;
    if (sf) { if (fscanf(sf, "%d", &sv) != 1) sv = 60; fclose(sf); }
    set_speed(sv);
    FILE *zf = fopen(ROOT "/size.txt", "r");
    int zv = NSIZE_DEF;
    if (zf) { if (fscanf(zf, "%d", &zv) != 1) zv = NSIZE_DEF; fclose(zf); }
    set_size(zv);
    FILE *inf = fopen(ROOT "/insecure.txt", "r");
    if (inf) { if (fscanf(inf, "%d", &insecure) != 1) insecure = 0; fclose(inf); }
    int speed_dirty = 0;
    load_page();
    for (;;) {
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);
        unsigned int hit = pad.buttons & ~old;
        old = pad.buttons;
        int reload = 0;
        if (speed_input(pad.buttons, SCE_CTRL_LEFT, SCE_CTRL_RIGHT)) speed_dirty = 1;
        else if (speed_dirty && !(pad.buttons & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT))) { save_speed(); speed_dirty = 0; }
        if (hit & SCE_CTRL_START) { options_menu(); old = ~0u; continue; }
        if (hit & SCE_CTRL_SELECT) { asset_menu(1); old = ~0u; continue; }
        if (hit & SCE_CTRL_CIRCLE) {          // type a server address
            char typed[200];
            if (ask_text(u"Sonolus server address", server, 1, typed, sizeof typed)) {
                set_server(typed);
                saved = page = sel = 0; keywords[0] = 0; reload = 1;
            }
            old = ~0u;
        }
        if (hit & SCE_CTRL_UP && nitems) sel = (sel + nitems - 1) % nitems;
        if (hit & SCE_CTRL_DOWN && nitems) sel = (sel + 1) % nitems;
        if (hit & SCE_CTRL_SQUARE) { saved = !saved; sel = 0; reload = 1; }
        if (!saved && hit & SCE_CTRL_LTRIGGER && page > 0) { page--; sel = 0; reload = 1; }
        if (!saved && hit & SCE_CTRL_RTRIGGER && page + 1 < pages) { page++; sel = 0; reload = 1; }
        if (hit & SCE_CTRL_TRIANGLE && ask_text(u"Search songs", "", 0, keywords, sizeof keywords)) { saved = 0; page = sel = 0; reload = 1; }
        if (saved && nitems && hit & SCE_CTRL_LTRIGGER) {
            delete_item(&items[sel]);
            load_saved();
            if (sel >= nitems) sel = nitems ? nitems - 1 : 0;
            old = ~0u;
            continue;
        }
        if (hit & SCE_CTRL_CROSS) {
            if (nitems) { open_item(&items[sel]); old = ~0u; }
            else reload = 1;
        }
        if (reload) { saved ? load_saved() : load_page(); old = ~0u; }

        vita2d_start_drawing();
        vita2d_clear_screen();
        char line[300];
        if (saved) snprintf(line, sizeof line, "Downloaded");
        else snprintf(line, sizeof line, "%s   page %d/%d   %s", server + 8, page + 1, pages, keywords);
        vita2d_pgf_draw_text(font, 30, 34, GOLD, 1.2f, line);
        snprintf(line, sizeof line, "< Note speed %d.%d >", speed / 10, speed % 10);
        vita2d_pgf_draw_text(font, 690, 34, WHITE, 1.1f, line);
        for (int i = sel / 12 * 12; i < nitems && i < sel / 12 * 12 + 12; i++) {
            int y = 76 + (i % 12) * 34;
            if (i == sel) vita2d_draw_rectangle(20, y - 24, 920, 32, RGBA8(60, 60, 120, 255));
            snprintf(line, sizeof line, "%.60s", items[i].title);
            vita2d_pgf_draw_text(font, 30, y, WHITE, 1.0f, line);
            vita2d_pgf_draw_text(font, 780, y, GREY, 1.0f, items[i].info);
        }
        if (net_detail[0]) {
            vita2d_pgf_draw_text(font, 30, 462, GREY, 0.6f, net_detail);
            vita2d_pgf_draw_text(font, 30, 478, GREY, 0.6f, net_ver);
        }
        vita2d_pgf_draw_text(font, 30, 496, RGBA8(255, 130, 130, 255), 0.9f, status);
        vita2d_pgf_draw_text(font, 30, 530, GREY, 0.9f, saved
            ? "X play  L delete  Square online  Triangle search  START options  SELECT skins  O address"
            : "X play  Triangle search  Square saved  L/R page  START options  SELECT skins  O address");
        vita2d_end_drawing();
        vita2d_swap_buffers();
    }
    vita2d_wait_rendering_done();
    vita2d_free_pgf(font);
    vita2d_fini();
    sceKernelExitProcess(0);
    return 0;
}

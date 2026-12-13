// Browser for sound packs (START) and skins (SELECT)
#define SFXDIR ROOT "/sfx"
#define SKINDIR ROOT "/skins"
typedef struct { char name[96], title[100], data[256], audio[256]; } Pack;
static Pack packs[60];

static void asset_menu(int skins) {
    int n, sel, sp = 0, spages = 1;
reload:
    n = sel = 0;
    Mem m = {0};
    what = skins ? "Loading skins..." : "Loading sound packs..."; status[0] = 0;
    char url[64];
    snprintf(url, sizeof url, "/sonolus/%s/list", skins ? "skins" : "effects");
    if (sp) snprintf(url + strlen(url), sizeof url - strlen(url), "?page=%d", sp);
    if (!http(url, to_mem, &m) && m.s) {
        cJSON *root = cJSON_Parse(m.s), *e;
        cJSON *pc = cJSON_GetObjectItem(root, "pageCount");
        spages = pc ? pc->valueint : 1;
        cJSON_ArrayForEach(e, cJSON_GetObjectItem(root, "items")) {
            if (n >= 60 || !safe_name(str(e, "name"))) continue;
            Pack *p = &packs[n++];
            snprintf(p->name, sizeof p->name, "%s", str(e, "name"));
            localize(str(e, "title"), p->title, sizeof p->title);
            snprintf(p->data, sizeof p->data, "%s", str(cJSON_GetObjectItem(e, "data"), "url"));
            snprintf(p->audio, sizeof p->audio, "%s", str(cJSON_GetObjectItem(e, skins ? "texture" : "audio"), "url"));
        }
        cJSON_Delete(root);
        if (!n) snprintf(status, sizeof status, "The server listed none");
    }
    free(m.s);
    unsigned int old = ~0u;
    for (;;) {                       // entry 0 is the built-in set
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);
        unsigned int hit = pad.buttons & ~old;
        old = pad.buttons;
        if (hit & SCE_CTRL_CIRCLE) return;
        if (hit & SCE_CTRL_LTRIGGER && sp > 0) { sp--; goto reload; }
        if (hit & SCE_CTRL_RTRIGGER && sp + 1 < spages) { sp++; goto reload; }
        if (hit & SCE_CTRL_UP) sel = (sel + n) % (n + 1);
        if (hit & SCE_CTRL_DOWN) sel = (sel + 1) % (n + 1);
        if (hit & SCE_CTRL_CROSS) {
            if (!sel) {
                if (skins) clear_skin();
                else clear_clips();
                remove(skins ? ROOT "/skin.txt" : ROOT "/sfx.txt");
                snprintf(status, sizeof status, "Using the built-in %s", skins ? "notes" : "sounds");
                return;
            }
            Pack *p = &packs[sel - 1];
            char dir[220], path[260];
            sceIoMkdir(skins ? SKINDIR : SFXDIR, 0777);
            snprintf(dir, sizeof dir, "%s/%s", skins ? SKINDIR : SFXDIR, p->name);
            sceIoMkdir(dir, 0777);
            what = "Downloading..."; status[0] = 0;
            snprintf(path, sizeof path, "%s/data.gz", dir);
            int bad = download(p->data, path);
            snprintf(path, sizeof path, "%s/%s", dir, skins ? "texture.png" : "audio.zip");
            if (!bad) bad = download(p->audio, path);
            if (!bad) {
                frame_text(skins ? "Applying skin..." : "Applying sounds...", "Large files can take a few seconds");
                int got = skins ? load_skin(dir) : load_pack(dir);
                if (skins) snprintf(status, sizeof status, got ? "Skin applied (%d parts)" : "This skin could not be used", got);
                else snprintf(status, sizeof status, "Loaded %d of %d sounds from the pack", got, C_N - 3);
                FILE *f = got ? fopen(skins ? ROOT "/skin.txt" : ROOT "/sfx.txt", "w") : NULL;
                if (f) { fprintf(f, "%s\n", p->name); fclose(f); }
            }
            old = ~0u;
        }
        vita2d_start_drawing();
        vita2d_clear_screen();
        vita2d_pgf_draw_text(font, 30, 34, GOLD, 1.2f, skins ? "Skins" : "Sound packs");
        for (int i = sel / 12 * 12; i <= n && i < sel / 12 * 12 + 12; i++) {
            int y = 76 + (i % 12) * 34;
            if (i == sel) vita2d_draw_rectangle(20, y - 24, 920, 32, RGBA8(60, 60, 120, 255));
            vita2d_pgf_draw_text(font, 30, y, WHITE, 1.0f, i ? packs[i - 1].title : "Built-in");
        }
        vita2d_pgf_draw_text(font, 30, 496, RGBA8(255, 130, 130, 255), 0.9f, status);
        vita2d_pgf_draw_text(font, 30, 530, GREY, 0.9f, "X use this pack    L/R page    O back");
        vita2d_end_drawing();
        vita2d_swap_buffers();
    }
}

static void load_saved_assets(void) {
    for (int skins = 0; skins < 2; skins++) {
        char name[96] = "", dir[220];
        FILE *f = fopen(skins ? ROOT "/skin.txt" : ROOT "/sfx.txt", "r");
        if (!f) continue;
        if (fscanf(f, "%95s", name) == 1 && safe_name(name)) {
            snprintf(dir, sizeof dir, "%s/%s", skins ? SKINDIR : SFXDIR, name);
            if (skins) load_skin(dir);
            else load_pack(dir);
        }
        fclose(f);
    }
}

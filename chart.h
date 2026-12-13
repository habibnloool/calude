// Sonolus (Next SEKAI) level data -> Note list
#include <zlib.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
enum { TAP, FLICK, HOLD, TRACE };
enum { END_RELEASE, END_FLICK, END_THROUGH };
#define MAXN 2500
#define MAXP 256
#define MAXT 384
typedef struct {
    int type, width, n, end, crit, nt, ti, softhead, headed, held, done;
    double t[MAXP], tick[MAXT], lost;
    float lane[MAXP], wid[MAXP];
} Note;
static Note notes[MAXN];
static int count;

typedef struct { cJSON *e; const char *arch; int head, tail; } Ent;
static double bpm_b[512], bpm_v[512];
static int nbpm;

static const char *ref(cJSON *e, const char *key, double *val) {
    cJSON *d;
    cJSON_ArrayForEach(d, cJSON_GetObjectItem(e, "data")) {
        cJSON *n = cJSON_GetObjectItem(d, "name");
        if (!cJSON_IsString(n) || strcmp(n->valuestring, key)) continue;
        cJSON *v = cJSON_GetObjectItem(d, "value"), *r = cJSON_GetObjectItem(d, "ref");
        if (v && val) *val = v->valuedouble;
        return cJSON_IsString(r) ? r->valuestring : NULL;
    }
    return NULL;
}
static double num(cJSON *e, const char *k, double def) { ref(e, k, &def); return def; }
static double seconds(double beat) {
    double t = 0, b = 0, v = nbpm ? bpm_v[0] : 120;
    for (int i = 0; i < nbpm && bpm_b[i] <= beat; i++) {
        t += (bpm_b[i] - b) * 60 / v; b = bpm_b[i]; v = bpm_v[i];
    }
    return t + (beat - b) * 60 / v;
}

// name -> entity index, sorted for bsearch
typedef struct { const char *name; int i; } Name;
static int by_name(const void *a, const void *b) { return strcmp(((Name *)a)->name, ((Name *)b)->name); }
static Name *names; static int nnames;
static int find(cJSON *e, const char *key) {
    const char *r = ref(e, key, NULL);
    if (!r) return -1;
    Name k = {r, 0}, *f = bsearch(&k, names, nnames, sizeof k, by_name);
    return f ? f->i : -1;
}
static double ease(int e, double k) {
    if (e == 2) return k * k;
    if (e == 3) return 1 - (1 - k) * (1 - k);
    if (e == 4) return k < .5 ? 2 * k * k : 1 - 2 * (1 - k) * (1 - k);
    if (e == 5) return k < .5 ? .5 * (1 - (1 - 2 * k) * (1 - 2 * k)) : .5 + .5 * (2 * k - 1) * (2 * k - 1);
    return k;
}
static float left_of(cJSON *e) { return num(e, "lane", 0) - num(e, "size", 1) + 6; }

typedef struct { int ah, at, a, b; double t; } Seg;
static int by_seg(const void *x, const void *y) {
    const Seg *a = x, *b = y;
    if (a->ah != b->ah) return a->ah - b->ah;
    if (a->at != b->at) return a->at - b->at;
    return a->t < b->t ? -1 : a->t > b->t;
}
static int by_time(const void *x, const void *y) {
    double a = ((const Note *)x)->t[0], b = ((const Note *)y)->t[0];
    return a < b ? -1 : a > b;
}
static int by_double(const void *x, const void *y) {
    double a = *(const double *)x, b = *(const double *)y;
    return a < b ? -1 : a > b;
}

// returns 0 on success; *offset receives bgmOffset
static int parse_level(const char *json, double *offset) {
    cJSON *root = cJSON_Parse(json), *list = cJSON_GetObjectItem(root, "entities"), *e;
    count = 0; nbpm = 0; nnames = 0;
    if (!list) { cJSON_Delete(root); return -1; }
    cJSON *o = cJSON_GetObjectItem(root, "bgmOffset");
    *offset = o ? o->valuedouble : 0;
    int n = cJSON_GetArraySize(list), i = 0, ns = 0;
    Ent *ent = calloc(n, sizeof *ent);
    Seg *seg = calloc(n, sizeof *seg);
    names = calloc(n, sizeof *names);
    cJSON_ArrayForEach(e, list) {
        cJSON *a = cJSON_GetObjectItem(e, "archetype"), *nm = cJSON_GetObjectItem(e, "name");
        ent[i].e = e;
        ent[i].arch = cJSON_IsString(a) ? a->valuestring : "";
        if (cJSON_IsString(nm)) names[nnames++] = (Name){nm->valuestring, i};
        if (!strcmp(ent[i].arch, "#BPM_CHANGE") && nbpm < 512) {
            bpm_b[nbpm] = num(e, "#BEAT", 0); bpm_v[nbpm++] = num(e, "#BPM", 120);
        }
        i++;
    }
    qsort(names, nnames, sizeof *names, by_name);
    for (i = 1; i < nbpm; i++)
        for (int k = i; k && bpm_b[k] < bpm_b[k - 1]; k--) {
            double a = bpm_b[k], b = bpm_v[k];
            bpm_b[k] = bpm_b[k - 1]; bpm_v[k] = bpm_v[k - 1]; bpm_b[k - 1] = a; bpm_v[k - 1] = b;
        }
    for (i = 0; i < n; i++) {
        if (strcmp(ent[i].arch, "Connector")) continue;
        Seg s = {find(ent[i].e, "activeHead"), find(ent[i].e, "activeTail"),
                 find(ent[i].e, "segmentHead"), find(ent[i].e, "segmentTail"), 0};
        if (s.ah < 0 || s.at < 0 || s.a < 0 || s.b < 0) continue;   // guides
        s.t = seconds(num(ent[s.a].e, "#BEAT", 0));
        seg[ns++] = s;
    }
    qsort(seg, ns, sizeof *seg, by_seg);
    for (i = 0; i < ns && count < MAXN; ) {
        int ah = seg[i].ah, at = seg[i].at;
        Note *q = &notes[count];
        memset(q, 0, sizeof *q);
        for (; i < ns && seg[i].ah == ah && seg[i].at == at; i++) {
            cJSON *a = ent[seg[i].a].e, *b = ent[seg[i].b].e;
            double t1 = seg[i].t, t2 = seconds(num(b, "#BEAT", 0));
            float l1 = left_of(a), l2 = left_of(b), w1 = 2 * num(a, "size", 1), w2 = 2 * num(b, "size", 1);
            int kind = num(a, "connectorEase", 1), steps = kind > 1 ? 8 : 1;
            for (int s = 0; s <= steps && q->n < MAXP; s++) {
                double k = (double)s / steps, t = t1 + (t2 - t1) * k, m = ease(kind, k);
                if (q->n && t <= q->t[q->n - 1] + 1e-6) continue;
                q->t[q->n] = t; q->lane[q->n] = l1 + (l2 - l1) * m; q->wid[q->n++] = w1 + (w2 - w1) * m;
            }
        }
        if (q->n < 2) continue;
        const char *h = ent[ah].arch, *tl = ent[at].arch;
        q->type = HOLD;
        q->crit = strstr(h, "Critical") != NULL;
        q->softhead = strstr(h, "Trace") || strstr(h, "Anchor") || strstr(h, "Damage");
        q->end = strstr(tl, "Flick") ? END_FLICK : strstr(tl, "Release") || strstr(tl, "TailTap") ? END_RELEASE : END_THROUGH;
        q->width = q->wid[0];
        ent[ah].head = 1; ent[at].tail = 1;
        for (int c = 0; c < ns; c++)
            if (seg[c].ah == ah && seg[c].at == at) {
                if (strstr(ent[seg[c].a].arch, "Tick")) ent[seg[c].a].head |= 2;
            }
        // ticks: in the chain, or attached to it
        for (int k = 0; k < n && q->nt < MAXT; k++) {
            if (!strstr(ent[k].arch, "Tick")) continue;
            int p = find(ent[k].e, "attachHead"), mine = 0;
            for (int c = i - 1; c >= 0 && seg[c].ah == ah && seg[c].at == at; c--)
                if (seg[c].a == k || (p >= 0 && (seg[c].a == p || seg[c].b == p))) mine = 1;
            double t = seconds(num(ent[k].e, "#BEAT", 0));
            if (mine && t > q->t[0] && t < q->t[q->n - 1]) q->tick[q->nt++] = t;
        }
        qsort(q->tick, q->nt, sizeof(double), by_double);
        count++;
    }
    for (i = 0; i < n && count < MAXN; i++) {   // single notes
        const char *a = ent[i].arch;
        size_t len = strlen(a);
        if (len < 4 || strcmp(a + len - 4, "Note") || ent[i].head || ent[i].tail) continue;
        if (!strncmp(a, "Fake", 4) || strstr(a, "Damage") || strstr(a, "Anchor") || strstr(a, "Tick")) continue;
        cJSON *x = ent[i].e;
        Note *q = &notes[count];
        memset(q, 0, sizeof *q);
        q->type = strstr(a, "Flick") ? FLICK : strstr(a, "Trace") ? TRACE : TAP;
        q->crit = strstr(a, "Critical") != NULL;
        q->n = 1;
        q->t[0] = seconds(num(x, "#BEAT", 0));
        q->lane[0] = left_of(x); q->wid[0] = 2 * num(x, "size", 1);
        int h = find(x, "attachHead"), t = find(x, "attachTail");
        if (num(x, "isAttached", 0) && h >= 0 && t >= 0) {
            double t1 = seconds(num(ent[h].e, "#BEAT", 0)), t2 = seconds(num(ent[t].e, "#BEAT", 0));
            double m = t2 > t1 ? ease(num(ent[h].e, "connectorEase", 1), (q->t[0] - t1) / (t2 - t1)) : 0;
            q->lane[0] = left_of(ent[h].e) + (left_of(ent[t].e) - left_of(ent[h].e)) * m;
            q->wid[0] = 2 * (num(ent[h].e, "size", 1) + (num(ent[t].e, "size", 1) - num(ent[h].e, "size", 1)) * m);
        }
        q->width = q->wid[0];
        count++;
    }
    qsort(notes, count, sizeof(Note), by_time);
    free(ent); free(seg); free(names); cJSON_Delete(root);
    return count ? 0 : -1;
}

static char *gunzip_file(const char *path) {
    gzFile f = gzopen(path, "rb");      // also reads plain files
    if (!f) return NULL;
    size_t cap = 1 << 20, len = 0;
    char *s = malloc(cap);
    for (;;) {
        if (cap - len < 65536) s = realloc(s, cap *= 2);
        int r = gzread(f, s + len, cap - len - 1);
        if (r <= 0) break;
        len += r;
    }
    gzclose(f);
    s[len] = 0;
    return s;
}

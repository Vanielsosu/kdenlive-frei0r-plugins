/* Recorded sample-pack loader for the typenoise MLT producer.
 * Minimal pack.json parser (no JSON library) + libsndfile WAV loading.
 */
#include "wavpack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sndfile.h>

static char g_err[256];

typedef struct { float *data; int frames; int rate; } tn_take;
typedef struct { char key[16]; tn_take *takes; int ntakes; } tn_key;

struct tn_pack { tn_key *keys; int nkeys; int seed; };

static void set_err(const char *msg)
{
    snprintf(g_err, sizeof g_err, "%s", msg);
}

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n < 0) { fclose(f); return NULL; }
    rewind(f);
    char *buf = (char *)malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t rd = fread(buf, 1, (size_t)n, f);
    fclose(f);
    buf[rd] = 0;
    return buf;
}

/* Load a WAV/any libsndfile-decodable file, downmix all channels to mono float. */
static int load_wav_mono(const char *path, float **out, int *frames, int *rate)
{
    SF_INFO info;
    memset(&info, 0, sizeof info);
    SNDFILE *sf = sf_open(path, SFM_READ, &info);
    if (!sf) return 0; /* non-audio or unreadable */
    if (info.frames <= 0 || info.channels < 1 || info.samplerate <= 0) { sf_close(sf); return 0; }
    long n = info.frames;
    int ch = info.channels;
    float *tmp = (float *)malloc((size_t)n * (size_t)ch * sizeof(float));
    if (!tmp) { sf_close(sf); return 0; }
    sf_count_t want = (sf_count_t)((size_t)n * (size_t)ch);
    if (sf_read_float(sf, tmp, want) != want) { free(tmp); sf_close(sf); return 0; }
    sf_close(sf);
    float *mono = (float *)malloc((size_t)n * sizeof(float));
    if (!mono) { free(tmp); return 0; }
    for (long i = 0; i < n; i++) {
        float s = 0.0f;
        for (int c = 0; c < ch; c++) s += tmp[i * ch + c];
        mono[i] = s / (float)ch;
    }
    free(tmp);
    *out = mono;
    *frames = (int)n;
    *rate = info.samplerate;
    return 1;
}

static tn_key *find_key(tn_pack *p, const char *name)
{
    for (int i = 0; i < p->nkeys; i++)
        if (strcmp(p->keys[i].key, name) == 0) return &p->keys[i];
    return NULL;
}

tn_pack *tn_pack_load(const char *dir, int seed)
{
    g_err[0] = 0;
    if (!dir || !*dir) { set_err("empty pack dir"); return NULL; }

    /* Pack dir resolution: absolute or containing "/" -> as-is;
     * else $HOME/.local/share/kdenlive/typing-sound/<dir>. */
    char resolved[1024];
    if (strchr(dir, '/') != NULL || dir[0] == '/') {
        snprintf(resolved, sizeof resolved, "%s", dir);
    } else {
        const char *home = getenv("HOME");
        if (!home) { set_err("HOME not set for relative pack dir"); return NULL; }
        snprintf(resolved, sizeof resolved, "%s/.local/share/kdenlive/typing-sound/%s", home, dir);
    }
    resolved[sizeof resolved - 1] = 0;

    char manifest[1280];
    snprintf(manifest, sizeof manifest, "%s/pack.json", resolved);
    char *json = read_file(manifest);
    if (!json) { set_err("cannot read pack.json"); return NULL; }

    const char *p = strstr(json, "\"keys\"");
    if (!p) { free(json); set_err("pack.json has no \"keys\" object"); return NULL; }
    p = strchr(p + 6, '{');
    if (!p) { free(json); set_err("malformed pack.json keys object"); return NULL; }
    p++;

    tn_pack *pk = (tn_pack *)calloc(1, sizeof *pk);
    if (!pk) { free(json); set_err("out of memory"); return NULL; }
    pk->seed = seed;
    int cap = 8;
    pk->keys = (tn_key *)calloc((size_t)cap, sizeof(tn_key));
    if (!pk->keys) { free(pk); free(json); set_err("out of memory"); return NULL; }

    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',') p++;
        if (*p == '}' || *p == 0) break;
        if (*p != '"') break; /* unexpected: stop parsing */
        p++;
        const char *ks = p;
        while (*p && *p != '"') p++;
        if (!*p) break;
        int klen = (int)(p - ks);
        p++; /* skip closing quote */

        /* collect quoted filenames until ']' */
        tn_take *takes = NULL;
        int tcap = 0, tn = 0;
        const char *br = strchr(p, '[');
        if (br) {
            p = br + 1;
            for (;;) {
                while (*p && *p != '"' && *p != ']') p++;
                if (!*p) break;
                if (*p == ']') { p++; break; }
                p++;
                const char *fs = p;
                while (*p && *p != '"') p++;
                if (!*p) break;
                int flen = (int)(p - fs);
                p++;
                if (flen <= 0 || flen >= 1024) continue;
                char fpath[1400];
                snprintf(fpath, sizeof fpath, "%s/%.*s", resolved, flen, fs);
                float *data = NULL;
                int fr = 0, rt = 0;
                if (load_wav_mono(fpath, &data, &fr, &rt)) {
                    if (tn == tcap) {
                        tcap = tcap ? tcap * 2 : 4;
                        tn_take *nt = (tn_take *)realloc(takes, (size_t)tcap * sizeof(tn_take));
                        if (!nt) { free(data); continue; }
                        takes = nt;
                    }
                    takes[tn].data = data;
                    takes[tn].frames = fr;
                    takes[tn].rate = rt;
                    tn++;
                }
            }
        }

        if (klen >= 1 && klen <= 12) {
            if (pk->nkeys == cap) {
                cap *= 2;
                tn_key *nk = (tn_key *)realloc(pk->keys, (size_t)cap * sizeof(tn_key));
                if (!nk) break;
                pk->keys = nk;
            }
            tn_key *k = &pk->keys[pk->nkeys++];
            memcpy(k->key, ks, (size_t)klen);
            k->key[klen] = 0;
            k->takes = takes;
            k->ntakes = tn;
        } else {
            for (int i = 0; i < tn; i++) free(takes[i].data);
            free(takes);
        }
    }

    free(json);
    if (pk->nkeys == 0) {
        tn_pack_free(pk);
        set_err("pack.json contains no usable keys");
        return NULL;
    }
    return pk;
}

const float *tn_pack_sample(tn_pack *p, unsigned char c, int occurrence, int *frames, int *rate)
{
    if (!p || !frames || !rate) return NULL;
    char key[16];
    const char *name;
    if (c == ' ') name = "space";
    else if (c == '\n' || c == '\r') name = "enter";
    else if (c == '\b' || c == '\t') name = "backspace";
    else { key[0] = (char)c; key[1] = 0; name = key; }

    tn_key *k = find_key(p, name);
    if ((!k || k->ntakes == 0) && isalpha(c)) {
        char lk[2];
        lk[0] = (char)tolower(c);
        lk[1] = 0;
        tn_key *k2 = find_key(p, lk);
        if (k2 && (!k || k2->ntakes > 0)) k = k2;
    }
    if (!k || k->ntakes <= 0) return NULL;
    int t = (occurrence + p->seed) % k->ntakes;
    if (t < 0) t += k->ntakes;
    *frames = k->takes[t].frames;
    *rate = k->takes[t].rate;
    return k->takes[t].data;
}

const char *tn_pack_error(tn_pack *p)
{
    (void)p;
    return g_err[0] ? g_err : NULL;
}

void tn_pack_free(tn_pack *p)
{
    if (!p) return;
    for (int i = 0; i < p->nkeys; i++) {
        for (int t = 0; t < p->keys[i].ntakes; t++) free(p->keys[i].takes[t].data);
        free(p->keys[i].takes);
    }
    free(p->keys);
    free(p);
}

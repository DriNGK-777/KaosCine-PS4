#include "kc_library.h"
#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <orbis/libkernel.h>

#define KC_LIB_PATH "/data/kaoscine/continue.json"

static kc_continue_t g_lib[KC_LIB_MAX];
static int g_nlib = 0;
static int g_loaded = 0;

static void copy_s(char *dst, int cap, const char *s)
{
    size_t n;
    if (!dst || cap <= 0) return;
    if (!s) { dst[0] = '\0'; return; }
    n = strlen(s);
    if (n >= (size_t)cap) n = (size_t)cap - 1;
    memcpy(dst, s, n); dst[n] = '\0';
}

static const cJSON *og(const cJSON *o, const char *k) { return cJSON_GetObjectItemCaseSensitive(o, k); }
static const char *os(const cJSON *o, const char *k) { const cJSON *v = og(o,k); return (cJSON_IsString(v) && v->valuestring) ? v->valuestring : ""; }
static int oi(const cJSON *o, const char *k) { const cJSON *v = og(o,k); return cJSON_IsNumber(v) ? (int)v->valuedouble : 0; }
static unsigned long long ou64(const cJSON *o, const char *k) { const cJSON *v = og(o,k); return cJSON_IsNumber(v) ? (unsigned long long)v->valuedouble : 0ULL; }

static void sort_lib(void)
{
    int i,j;
    for (i = 0; i < g_nlib; i++) {
        for (j = i + 1; j < g_nlib; j++) {
            if (g_lib[j].updated > g_lib[i].updated) {
                kc_continue_t t = g_lib[i]; g_lib[i] = g_lib[j]; g_lib[j] = t;
            }
        }
    }
}

static int write_file(const char *path, const void *buf, int len)
{
    int fd = sceKernelOpen(path, 0x0201 | 0x0400, 0666); /* O_WRONLY|O_CREAT|O_TRUNC */
    if (fd < 0) return -1;
    if (len > 0) sceKernelWrite(fd, buf, (size_t)len);
    sceKernelClose(fd);
    return 0;
}

static int read_file(const char *path, uint8_t **out, int *outLen)
{
    int fd, n;
    off_t sz;
    uint8_t *buf;
    if (!out || !outLen) return -1;
    *out = NULL; *outLen = 0;
    fd = sceKernelOpen(path, 0, 0);
    if (fd < 0) return -1;
    sz = sceKernelLseek(fd, 0, 2);
    if (sz <= 0 || sz > 512 * 1024) { sceKernelClose(fd); return -1; }
    sceKernelLseek(fd, 0, 0);
    buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) { sceKernelClose(fd); return -1; }
    n = (int)sceKernelRead(fd, buf, (size_t)sz);
    sceKernelClose(fd);
    if (n != (int)sz) { free(buf); return -1; }
    buf[n] = '\0';
    *out = buf; *outLen = n;
    return 0;
}

static void save_lib(void)
{
    cJSON *root, *arr;
    char *txt;
    int i;
    root = cJSON_CreateObject();
    arr = cJSON_CreateArray();
    if (!root || !arr) { if (arr) cJSON_Delete(arr); if (root) cJSON_Delete(root); return; }
    cJSON_AddItemToObject(root, "items", arr);
    for (i = 0; i < g_nlib; i++) {
        cJSON *o = cJSON_CreateObject();
        const kc_continue_t *e = &g_lib[i];
        if (!o) break;
        cJSON_AddItemToArray(arr, o);
        cJSON_AddStringToObject(o, "type", e->type);
        cJSON_AddStringToObject(o, "id", e->id);
        cJSON_AddStringToObject(o, "videoId", e->videoId);
        cJSON_AddStringToObject(o, "name", e->name);
        cJSON_AddStringToObject(o, "poster", e->poster);
        cJSON_AddStringToObject(o, "spec", e->spec);
        cJSON_AddNumberToObject(o, "posSec", e->posSec);
        cJSON_AddNumberToObject(o, "durSec", e->durSec);
        cJSON_AddNumberToObject(o, "updated", (double)e->updated);
    }
    txt = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!txt) return;
    write_file(KC_LIB_PATH, txt, (int)strlen(txt));
    free(txt);
}

void kc_lib_load(void)
{
    uint8_t *buf = NULL;
    int len = 0;
    cJSON *root;
    const cJSON *arr;
    cJSON *it;
    if (g_loaded) return;
    g_loaded = 1;
    g_nlib = 0;
    if (read_file(KC_LIB_PATH, &buf, &len) != 0 || !buf) return;
    root = cJSON_ParseWithLength((const char *)buf, (size_t)len);
    free(buf);
    if (!root) return;
    arr = og(root, "items");
    if (cJSON_IsArray(arr)) {
        cJSON_ArrayForEach(it, arr) {
            kc_continue_t *e;
            if (g_nlib >= KC_LIB_MAX || !cJSON_IsObject(it)) continue;
            e = &g_lib[g_nlib];
            memset(e, 0, sizeof(*e));
            copy_s(e->type, sizeof(e->type), os(it, "type"));
            copy_s(e->id, sizeof(e->id), os(it, "id"));
            copy_s(e->videoId, sizeof(e->videoId), os(it, "videoId"));
            copy_s(e->name, sizeof(e->name), os(it, "name"));
            copy_s(e->poster, sizeof(e->poster), os(it, "poster"));
            copy_s(e->spec, sizeof(e->spec), os(it, "spec"));
            e->posSec = oi(it, "posSec");
            e->durSec = oi(it, "durSec");
            e->updated = ou64(it, "updated");
            if (e->type[0] && e->id[0] && e->spec[0]) g_nlib++;
        }
    }
    cJSON_Delete(root);
    sort_lib();
}

int kc_lib_count(void) { if (!g_loaded) kc_lib_load(); return g_nlib; }
const kc_continue_t *kc_lib_get(int idx)
{
    if (!g_loaded) kc_lib_load();
    if (idx < 0 || idx >= g_nlib) return NULL;
    return &g_lib[idx];
}

static int match_key(const kc_continue_t *e, const char *type, const char *id, const char *videoId)
{
    const char *vid = (videoId && videoId[0]) ? videoId : "";
    if (!e || !type || !id) return 0;
    if (strcmp(e->type, type) != 0) return 0;
    if (strcmp(e->id, id) != 0) return 0;
    return strcmp(e->videoId, vid) == 0;
}

const kc_continue_t *kc_lib_find(const char *type, const char *id, const char *videoId)
{
    int i;
    if (!g_loaded) kc_lib_load();
    for (i = 0; i < g_nlib; i++) if (match_key(&g_lib[i], type, id, videoId)) return &g_lib[i];
    return NULL;
}

void kc_lib_remove(const char *type, const char *id, const char *videoId)
{
    int i, j;
    if (!g_loaded) kc_lib_load();
    for (i = 0; i < g_nlib; i++) {
        if (!match_key(&g_lib[i], type, id, videoId)) continue;
        for (j = i; j + 1 < g_nlib; j++) g_lib[j] = g_lib[j + 1];
        g_nlib--;
        save_lib();
        return;
    }
}

void kc_lib_save_progress(const char *type, const char *id, const char *videoId,
                          const char *name, const char *poster,
                          const char *spec, int posSec, int durSec)
{
    int i, idx = -1;
    kc_continue_t *e;
    const char *vid = (videoId && videoId[0]) ? videoId : "";
    if (!type || !id || !spec || !spec[0]) return;
    if (!g_loaded) kc_lib_load();
    if (durSec > 0 && posSec >= durSec - 30) { kc_lib_remove(type, id, vid); return; }
    /* posSec==0 && durSec==0 => source-only save (remember chosen source) */
    if (posSec < 0) return;
    if (!(posSec == 0 && durSec == 0) && posSec < 10) return;
    for (i = 0; i < g_nlib; i++) if (match_key(&g_lib[i], type, id, vid)) { idx = i; break; }
    if (idx < 0) {
        if (g_nlib < KC_LIB_MAX) idx = g_nlib++;
        else {
            idx = 0;
            for (i = 1; i < g_nlib; i++) if (g_lib[i].updated < g_lib[idx].updated) idx = i;
        }
    }
    e = &g_lib[idx];
    if (posSec == 0 && durSec == 0) {
        int existed = (e->type[0] && match_key(e, type, id, vid));
        if (!existed) memset(e, 0, sizeof(*e));
        copy_s(e->type, sizeof(e->type), type);
        copy_s(e->id, sizeof(e->id), id);
        copy_s(e->videoId, sizeof(e->videoId), vid);
        copy_s(e->name, sizeof(e->name), (name && name[0]) ? name : e->name);
        copy_s(e->poster, sizeof(e->poster), (poster && poster[0]) ? poster : e->poster);
        copy_s(e->spec, sizeof(e->spec), spec);
        /* keep existing pos/dur when updating source */
        {
            unsigned long long mx = 1;
            for (i = 0; i < g_nlib; i++) if (i != idx && g_lib[i].updated >= mx) mx = g_lib[i].updated + 1;
            e->updated = mx;
        }
        sort_lib();
        save_lib();
        return;
    }
    memset(e, 0, sizeof(*e));
    copy_s(e->type, sizeof(e->type), type);
    copy_s(e->id, sizeof(e->id), id);
    copy_s(e->videoId, sizeof(e->videoId), vid);
    copy_s(e->name, sizeof(e->name), name ? name : "");
    copy_s(e->poster, sizeof(e->poster), poster ? poster : "");
    copy_s(e->spec, sizeof(e->spec), spec);
    e->posSec = posSec;
    e->durSec = durSec;
    {
        unsigned long long mx = 1;
        for (i = 0; i < g_nlib; i++) if (i != idx && g_lib[i].updated >= mx) mx = g_lib[i].updated + 1;
        e->updated = mx;
    }
    sort_lib();
    save_lib();
}


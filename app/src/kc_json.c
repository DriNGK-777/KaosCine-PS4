// KaosCine JSON parsers/builders. Standard C + vendored cJSON; no PS4 headers.
#include "kc_json.h"
#include "kc_model.h"
#include "kc_core.h"
#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_raw(char *dst, int cap, const char *s)
{
    size_t n;

    if (!dst || cap <= 0) return;
    if (!s) {
        dst[0] = '\0';
        return;
    }
    n = strlen(s);
    if (n >= (size_t)cap) n = (size_t)cap - 1;
    memcpy(dst, s, n);
    dst[n] = '\0';
}

static const cJSON *obj_get(const cJSON *obj, const char *key)
{
    return cJSON_GetObjectItemCaseSensitive(obj, key);
}

static int is_nonempty_str(const cJSON *item)
{
    return cJSON_IsString(item) && item->valuestring && item->valuestring[0] != '\0';
}

// Optional string field: truncates to cap-1, missing/wrong type -> empty.
static void copy_str(char *dst, int cap, const cJSON *item)
{
    if (!dst || cap <= 0) return;
    if (cJSON_IsString(item) && item->valuestring)
        copy_raw(dst, cap, item->valuestring);
    else
        dst[0] = '\0';
}

// Like copy_str, but also accepts numbers for releaseInfo/runtime/imdbRating.
static void copy_str_num(char *dst, int cap, const cJSON *item, int decimals)
{
    char num[512];

    if (!dst || cap <= 0) return;
    if (cJSON_IsString(item) && item->valuestring) {
        copy_raw(dst, cap, item->valuestring);
    } else if (cJSON_IsNumber(item)) {
        if (decimals == 2)
            snprintf(num, sizeof(num), "%.2f", item->valuedouble);
        else
            snprintf(num, sizeof(num), "%.0f", item->valuedouble);
        copy_raw(dst, cap, num);
    } else {
        dst[0] = '\0';
    }
}

static float parse_rating(const cJSON *item)
{
    if (cJSON_IsNumber(item)) return (float)item->valuedouble;
    if (cJSON_IsString(item) && item->valuestring) return (float)atof(item->valuestring);
    return 0.0f;
}

static uint32_t type_bit(const char *s)
{
    if (!s) return 0;
    if (strcmp(s, "movie") == 0) return KC_TYPE_MOVIE;
    if (strcmp(s, "series") == 0) return KC_TYPE_SERIES;
    if (strcmp(s, "tv") == 0 || strcmp(s, "channel") == 0) return KC_TYPE_TV;
    return 0;
}

static uint32_t parse_types_array(const cJSON *arr)
{
    uint32_t mask = 0;
    const cJSON *it;

    if (!cJSON_IsArray(arr)) return 0;
    cJSON_ArrayForEach(it, arr) {
        if (cJSON_IsString(it) && it->valuestring)
            mask |= type_bit(it->valuestring);
    }
    return mask;
}

static void parse_prefixes(const cJSON *arr, char dst[][32], int *n)
{
    const cJSON *it;

    *n = 0;
    if (!cJSON_IsArray(arr)) return;
    cJSON_ArrayForEach(it, arr) {
        if (*n >= KC_MAX_IDPREFIX) break;
        if (!is_nonempty_str(it)) continue;
        copy_raw(dst[*n], 32, it->valuestring);
        (*n)++;
    }
}

static void fill_meta(kc_meta_t *m, const cJSON *obj)
{
    const cJSON *genres;

    copy_str(m->id, (int)sizeof m->id, obj_get(obj, "id"));
    copy_str(m->type, (int)sizeof m->type, obj_get(obj, "type"));
    copy_str(m->name, (int)sizeof m->name, obj_get(obj, "name"));
    copy_str(m->poster, (int)sizeof m->poster, obj_get(obj, "poster"));
    copy_str(m->background, (int)sizeof m->background, obj_get(obj, "background"));
    copy_str(m->description, (int)sizeof m->description, obj_get(obj, "description"));
    copy_str_num(m->releaseInfo, (int)sizeof m->releaseInfo, obj_get(obj, "releaseInfo"), 0);
    copy_str_num(m->runtime, (int)sizeof m->runtime, obj_get(obj, "runtime"), 0);
    m->imdbRating = parse_rating(obj_get(obj, "imdbRating"));

    m->ngenres = 0;
    genres = obj_get(obj, "genres");
    if (cJSON_IsString(genres) && genres->valuestring) {
        copy_raw(m->genres[0], (int)sizeof m->genres[0], genres->valuestring);
        m->ngenres = 1;
    } else if (cJSON_IsArray(genres)) {
        const cJSON *it;
        cJSON_ArrayForEach(it, genres) {
            if (m->ngenres >= KC_MAX_GENRES) break;
            if (!cJSON_IsString(it) || !it->valuestring) continue;
            copy_raw(m->genres[m->ngenres], (int)sizeof m->genres[0], it->valuestring);
            m->ngenres++;
        }
    }
}

int kc_manifest_parse(const char *json, int len, const char *url, kc_manifest_t *out)
{
    cJSON *root;
    const cJSON *id, *name, *version, *resources, *catalogs, *it;

    if (!json || len <= 0 || !out) return -1;
    memset(out, 0, sizeof *out);

    root = cJSON_ParseWithLength(json, (size_t)len);
    if (!root) return -1;
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return -1;
    }

    id = obj_get(root, "id");
    name = obj_get(root, "name");
    version = obj_get(root, "version");
    resources = obj_get(root, "resources");
    if (!is_nonempty_str(id) || !is_nonempty_str(name) || !is_nonempty_str(version) ||
        !cJSON_IsArray(resources)) {
        cJSON_Delete(root);
        return -1;
    }
    if (kc_manifest_base(url, out->base, (int)sizeof out->base) != 0) {
        cJSON_Delete(root);
        return -1;
    }

    copy_str(out->id, (int)sizeof out->id, id);
    copy_str(out->name, (int)sizeof out->name, name);
    copy_str(out->version, (int)sizeof out->version, version);
    out->types = parse_types_array(obj_get(root, "types"));
    parse_prefixes(obj_get(root, "idPrefixes"), out->idPrefixes, &out->nidPrefixes);

    cJSON_ArrayForEach(it, resources) {
        kc_resource_t *r;
        if (out->nresources >= KC_MAX_RESOURCES) break;
        r = &out->resources[out->nresources];
        if (cJSON_IsString(it) && it->valuestring) {
            copy_raw(r->name, (int)sizeof r->name, it->valuestring);
            r->types = out->types;
            r->nidPrefixes = 0;
            out->nresources++;
        } else if (cJSON_IsObject(it)) {
            const cJSON *types = obj_get(it, "types");
            copy_str(r->name, (int)sizeof r->name, obj_get(it, "name"));
            if (cJSON_IsArray(types))
                r->types = parse_types_array(types);
            else
                r->types = out->types;
            parse_prefixes(obj_get(it, "idPrefixes"), r->idPrefixes, &r->nidPrefixes);
            out->nresources++;
        }
    }

    catalogs = obj_get(root, "catalogs");
    if (cJSON_IsArray(catalogs)) {
        cJSON_ArrayForEach(it, catalogs) {
            kc_catalog_t *c;
            const cJSON *ctype, *cid, *cname, *extra;
            if (out->ncatalogs >= KC_MAX_CATALOGS) break;
            if (!cJSON_IsObject(it)) continue;
            ctype = obj_get(it, "type");
            cid = obj_get(it, "id");
            if (!is_nonempty_str(ctype) || !is_nonempty_str(cid)) continue;

            c = &out->catalogs[out->ncatalogs];
            copy_str(c->type, (int)sizeof c->type, ctype);
            copy_str(c->id, (int)sizeof c->id, cid);
            cname = obj_get(it, "name");
            if (is_nonempty_str(cname))
                copy_str(c->name, (int)sizeof c->name, cname);
            else
                copy_str(c->name, (int)sizeof c->name, cid);

            c->nextra = 0;
            extra = obj_get(it, "extra");
            if (cJSON_IsArray(extra)) {
                const cJSON *e;
                cJSON_ArrayForEach(e, extra) {
                    kc_extra_t *x;
                    const cJSON *opts;
                    if (c->nextra >= 4) break;
                    if (!cJSON_IsObject(e)) continue;
                    x = &c->extra[c->nextra];
                    copy_str(x->name, (int)sizeof x->name, obj_get(e, "name"));
                    x->isRequired = cJSON_IsTrue(obj_get(e, "isRequired")) ? 1 : 0;
                    x->noptions = 0;
                    opts = obj_get(e, "options");
                    if (cJSON_IsArray(opts)) {
                        const cJSON *o;
                        cJSON_ArrayForEach(o, opts) {
                            if (x->noptions >= KC_MAX_EXTRA_OPTIONS) break;
                            if (!cJSON_IsString(o) || !o->valuestring) continue;
                            copy_raw(x->options[x->noptions], (int)sizeof x->options[0],
                                     o->valuestring);
                            x->noptions++;
                        }
                    }
                    c->nextra++;
                }
            }
            out->ncatalogs++;
        }
    }

    cJSON_Delete(root);
    return 0;
}

static int prefix_match(const char *prefix, const char *id)
{
    size_t plen = strlen(prefix);
    if (plen == 0) return 0;
    return strncmp(id, prefix, plen) == 0;
}

int kc_manifest_has(const kc_manifest_t *m, const char *resource, const char *type,
                    const char *id)
{
    uint32_t bit;
    const kc_resource_t *r = NULL;
    int i;

    if (!m || !resource || !type) return 0;
    if (!id) id = "";
    bit = type_bit(type);
    if (!bit) return 0;

    for (i = 0; i < m->nresources && i < KC_MAX_RESOURCES; i++) {
        if (strcmp(m->resources[i].name, resource) == 0) {
            r = &m->resources[i];
            break;
        }
    }
    if (!r) return 0;
    if ((r->types & bit) == 0) return 0;
    if (strcmp(resource, "catalog") == 0) return 1;

    if (r->nidPrefixes > 0) {
        if (!id[0]) return 1; /* unknown id: resource/type match is enough */
        for (i = 0; i < r->nidPrefixes && i < KC_MAX_IDPREFIX; i++) {
            if (prefix_match(r->idPrefixes[i], id)) return 1;
        }
        return 0;
    }
    if (m->nidPrefixes > 0) {
        if (!id[0]) return 1;
        for (i = 0; i < m->nidPrefixes && i < KC_MAX_IDPREFIX; i++) {
            if (prefix_match(m->idPrefixes[i], id)) return 1;
        }
        return 0;
    }
    return 1;
}

int kc_manifest_search_catalog(const kc_manifest_t *m, const char *type, char *catId,
                               int cap)
{
    int i, j;

    if (!m || !type || !catId || cap <= 0) return 0;
    for (i = 0; i < m->ncatalogs && i < KC_MAX_CATALOGS; i++) {
        const kc_catalog_t *c = &m->catalogs[i];
        int has_search = 0;
        if (strcmp(c->type, type) != 0) continue;
        for (j = 0; j < c->nextra && j < 4; j++) {
            if (strcmp(c->extra[j].name, "search") == 0) {
                has_search = 1;
                break;
            }
        }
        if (!has_search) continue;
        if (strlen(c->id) + 1 > (size_t)cap) return 0;
        copy_raw(catId, cap, c->id);
        return 1;
    }
    return 0;
}

int kc_catalog_parse(const char *json, int len, kc_meta_t *out, int max, int *count)
{
    cJSON *root;
    const cJSON *metas, *it;
    int n = 0;

    if (!count) return -1;
    *count = 0;
    if (!json || len <= 0 || !out) return -1;
    if (max > KC_MAX_METAS) max = KC_MAX_METAS;
    if (max < 0) max = 0;

    root = cJSON_ParseWithLength(json, (size_t)len);
    if (!root) return -1;
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return -1;
    }
    metas = obj_get(root, "metas");
    if (!cJSON_IsArray(metas)) {
        cJSON_Delete(root);
        return -1;
    }

    cJSON_ArrayForEach(it, metas) {
        const cJSON *id;
        if (n >= max) break;
        if (!cJSON_IsObject(it)) continue;
        id = obj_get(it, "id");
        if (!is_nonempty_str(id)) continue;
        memset(&out[n], 0, sizeof out[n]);
        fill_meta(&out[n], it);
        n++;
    }

    cJSON_Delete(root);
    *count = n;
    return 0;
}

int kc_meta_parse(const char *json, int len, kc_meta_detail_t *out)
{
    cJSON *root;
    const cJSON *meta, *videos, *it;

    if (!json || len <= 0 || !out) return -1;
    memset(out, 0, sizeof *out);

    root = cJSON_ParseWithLength(json, (size_t)len);
    if (!root) return -1;
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return -1;
    }
    meta = obj_get(root, "meta");
    if (!cJSON_IsObject(meta)) {
        cJSON_Delete(root);
        return -1;
    }

    fill_meta(&out->meta, meta);

    videos = obj_get(meta, "videos");
    if (!cJSON_IsArray(videos)) videos = obj_get(meta, "episodes");
    if (!cJSON_IsArray(videos)) videos = obj_get(root, "videos");
    if (!cJSON_IsArray(videos)) videos = obj_get(root, "episodes");
    if (cJSON_IsArray(videos)) {
        cJSON_ArrayForEach(it, videos) {
            const cJSON *id, *season, *episode, *name;
            kc_video_t *v;
            if (out->nvideos >= KC_MAX_VIDEOS) break;
            if (!cJSON_IsObject(it)) continue;
            id = obj_get(it, "id");
            v = &out->videos[out->nvideos];
            memset(v, 0, sizeof *v);
            if (is_nonempty_str(id)) copy_str(v->id, (int)sizeof v->id, id);
            else if (cJSON_IsNumber(id)) {
                char tmp[64]; snprintf(tmp, sizeof(tmp), "%lld", (long long)id->valuedouble);
                copy_raw(v->id, (int)sizeof v->id, tmp);
            } else {
                const cJSON *id2 = obj_get(it, "video_id");
                if (!id2) id2 = obj_get(it, "_id");
                if (is_nonempty_str(id2)) copy_str(v->id, (int)sizeof v->id, id2);
                else if (cJSON_IsNumber(id2)) {
                    char tmp[64]; snprintf(tmp, sizeof(tmp), "%lld", (long long)id2->valuedouble);
                    copy_raw(v->id, (int)sizeof v->id, tmp);
                }
            }
            season = obj_get(it, "season");
            episode = obj_get(it, "episode");
            if (!cJSON_IsNumber(season) && !cJSON_IsString(season)) {
                const cJSON *s2 = obj_get(it, "seasonNumber");
                if (s2) season = s2;
            }
            if (!cJSON_IsNumber(episode) && !cJSON_IsString(episode)) {
                const cJSON *e2 = obj_get(it, "number");
                if (!e2) e2 = obj_get(it, "episodeNumber");
                if (e2) episode = e2;
            }
            if (cJSON_IsNumber(season)) v->season = (int)season->valuedouble;
            else if (cJSON_IsString(season) && season->valuestring) v->season = atoi(season->valuestring);
            if (cJSON_IsNumber(episode)) v->episode = (int)episode->valuedouble;
            else if (cJSON_IsString(episode) && episode->valuestring) v->episode = atoi(episode->valuestring);
            /* fallback: parse "...:<season>:<episode>" from id */
            if ((v->season == 0 || v->episode == 0) && v->id[0]) {
                const char *p = v->id + strlen(v->id);
                int parts = 0;
                int nums[3] = {0,0,0};
                /* scan backwards for :number:number */
                const char *end = p;
                while (p > v->id && parts < 3) {
                    const char *q = p - 1;
                    while (q > v->id && *q != ':') q--;
                    if (*q == ':') {
                        char tmp[24]; size_t n = (size_t)(end - (q + 1));
                        if (n > 0 && n < sizeof(tmp)) { memcpy(tmp, q+1, n); tmp[n]=0; nums[parts++] = atoi(tmp); }
                        end = q; p = q;
                    } else break;
                }
                if (parts >= 2) {
                    /* nums[0]=episode, nums[1]=season (from end) */
                    if (v->episode == 0) v->episode = nums[0];
                    if (v->season == 0) v->season = nums[1];
                }
            }
            copy_str(v->title, (int)sizeof v->title, obj_get(it, "title"));
            if (!v->title[0]) {
                name = obj_get(it, "name");
                if (is_nonempty_str(name)) copy_str(v->title, (int)sizeof v->title, name);
            }
            copy_str(v->thumbnail, (int)sizeof v->thumbnail, obj_get(it, "thumbnail"));
            if (!v->thumbnail[0]) copy_str(v->thumbnail, (int)sizeof v->thumbnail, obj_get(it, "poster"));
            /* keep entry if it has useful identity */
            if (v->id[0] || v->title[0] || v->thumbnail[0])
                out->nvideos++;
        }
    }

    /* Fallback: nested seasons[] -> episodes[] */
    if (out->nvideos == 0) {
        const cJSON *seasons = obj_get(meta, "seasons");
        if (!cJSON_IsArray(seasons)) seasons = obj_get(root, "seasons");
        if (cJSON_IsArray(seasons)) {
            cJSON_ArrayForEach(it, seasons) {
                const cJSON *eps, *ep;
                int sNum = 0;
                const cJSON *sv = obj_get(it, "season");
                if (!sv) sv = obj_get(it, "number");
                if (cJSON_IsNumber(sv)) sNum = (int)sv->valuedouble;
                else if (cJSON_IsString(sv) && sv->valuestring) sNum = atoi(sv->valuestring);
                eps = obj_get(it, "episodes");
                if (!cJSON_IsArray(eps)) eps = obj_get(it, "videos");
                if (!cJSON_IsArray(eps)) continue;
                cJSON_ArrayForEach(ep, eps) {
                    const cJSON *id, *episode, *name;
                    kc_video_t *v;
                    if (out->nvideos >= KC_MAX_VIDEOS) break;
                    if (!cJSON_IsObject(ep)) continue;
                    v = &out->videos[out->nvideos];
                    memset(v, 0, sizeof *v);
                    id = obj_get(ep, "id");
                    if (is_nonempty_str(id)) copy_str(v->id, (int)sizeof v->id, id);
                    else if (cJSON_IsNumber(id)) { char tmp[64]; snprintf(tmp,sizeof(tmp),"%lld",(long long)id->valuedouble); copy_raw(v->id,(int)sizeof v->id,tmp); }
            else if (cJSON_IsNumber(id)) {
                char tmp[64]; snprintf(tmp, sizeof(tmp), "%lld", (long long)id->valuedouble);
                copy_raw(v->id, (int)sizeof v->id, tmp);
            } else {
                const cJSON *id2 = obj_get(it, "video_id");
                if (!id2) id2 = obj_get(it, "_id");
                if (is_nonempty_str(id2)) copy_str(v->id, (int)sizeof v->id, id2);
                else if (cJSON_IsNumber(id2)) {
                    char tmp[64]; snprintf(tmp, sizeof(tmp), "%lld", (long long)id2->valuedouble);
                    copy_raw(v->id, (int)sizeof v->id, tmp);
                }
            }
                    v->season = sNum;
                    episode = obj_get(ep, "episode");
                    if (!episode) episode = obj_get(ep, "number");
                    if (!episode) episode = obj_get(ep, "episodeNumber");
                    if (cJSON_IsNumber(episode)) v->episode = (int)episode->valuedouble;
                    else if (cJSON_IsString(episode) && episode->valuestring) v->episode = atoi(episode->valuestring);
                    copy_str(v->title, (int)sizeof v->title, obj_get(ep, "title"));
                    if (!v->title[0]) { name = obj_get(ep, "name"); if (is_nonempty_str(name)) copy_str(v->title, (int)sizeof v->title, name); }
                    copy_str(v->thumbnail, (int)sizeof v->thumbnail, obj_get(ep, "thumbnail"));
                    if (!v->thumbnail[0]) copy_str(v->thumbnail, (int)sizeof v->thumbnail, obj_get(ep, "poster"));
                    if (v->id[0] || v->title[0] || v->thumbnail[0]) out->nvideos++;
                }
            }
        }
    }

    cJSON_Delete(root);
    return 0;
}

static int kc_hex(char *out, int cap, unsigned char c)
{
    static const char h[] = "0123456789ABCDEF";
    if (cap < 3) return 0;
    out[0] = '%'; out[1] = h[(c >> 4) & 0xF]; out[2] = h[c & 0xF];
    return 3;
}

static int kc_append_enc(char *out, int cap, int *len, const char *s)
{
    if (!out || !len || !s || *len < 0 || *len >= cap) return -1;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            if (*len + 1 >= cap) return -1;
            out[(*len)++] = (char)c;
        } else if (c == ' ') {
            if (*len + 3 >= cap) return -1;
            *len += kc_hex(out + *len, cap - *len, c);
        } else {
            if (*len + 3 >= cap) return -1;
            *len += kc_hex(out + *len, cap - *len, c);
        }
    }
    out[*len] = '\0';
    return 0;
}

static int kc_ieq(const char *a, const char *b)
{
    unsigned char ca, cb;
    if (!a || !b) return 0;
    while (*a && *b) {
        ca = (unsigned char)*a++; cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return 0;
    }
    return *a == '\0' && *b == '\0';
}

static const char *kc_hdr_key(const char *k)
{
    static char out[64];
    int i, o = 0, up = 1;
    if (!k) return NULL;
    if (kc_ieq(k, "referer") || kc_ieq(k, "referrer")) return "Referer";
    if (kc_ieq(k, "origin")) return "Origin";
    if (kc_ieq(k, "user-agent")) return "User-Agent";
    if (kc_ieq(k, "cookie")) return "Cookie";
    if (kc_ieq(k, "accept")) return "Accept";
    if (kc_ieq(k, "accept-language")) return "Accept-Language";
    if (kc_ieq(k, "accept-encoding")) return "Accept-Encoding";
    if (kc_ieq(k, "range")) return "Range";
    /* deny hop-by-hop / dangerous */
    if (kc_ieq(k, "host") || kc_ieq(k, "content-length") ||
        kc_ieq(k, "transfer-encoding") || kc_ieq(k, "connection") ||
        kc_ieq(k, "upgrade") || kc_ieq(k, "proxy-authorization") ||
        kc_ieq(k, "proxy-connection") || kc_ieq(k, "keep-alive") ||
        kc_ieq(k, "te") || kc_ieq(k, "trailer") || kc_ieq(k, "expect"))
        return NULL;
    /* allow other safe token header names (normalized Title-Case) */
    for (i = 0; k[i]; i++) {
        char c = k[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) return NULL;
        if (o >= (int)sizeof(out) - 1) return NULL;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (up && c >= 'a' && c <= 'z') out[o++] = (char)(c - 'a' + 'A');
        else out[o++] = c;
        up = (c == '-');
    }
    if (o == 0) return NULL;
    out[o] = '\0';
    return out;
}

static void kc_stream_headers(const cJSON *item, char *out, int cap)
{
    const cJSON *bh, *ph, *req, *it;
    int len = 0;
    if (!out || cap <= 0) return;
    out[0] = '\0';
    if (!cJSON_IsObject(item)) return;
    bh = obj_get(item, "behaviorHints");
    if (cJSON_IsObject(bh)) {
        ph = obj_get(bh, "proxyHeaders");
        if (cJSON_IsObject(ph)) {
            req = obj_get(ph, "request");
            if (cJSON_IsObject(req)) ph = req;
            for (it = ph->child; it; it = it->next) {
                const char *key = kc_hdr_key(it->string);
                const char *val = cJSON_IsString(it) ? it->valuestring : NULL;
                if (!key || !val || !val[0]) continue;
                if (len > 0) { if (len + 2 >= cap) break; out[len++] = '&'; out[len] = '\0'; }
                if (kc_append_enc(out, cap, &len, key) != 0) { out[0] = '\0'; return; }
                if (len + 2 >= cap) { out[0] = '\0'; return; }
                out[len++] = '='; out[len] = '\0';
                if (kc_append_enc(out, cap, &len, val) != 0) { out[0] = '\0'; return; }
            }
        }
        /* Some addons place headers in behaviorHints.headers. */
        if (len == 0) {
            const cJSON *bh2 = obj_get(bh, "headers");
            if (cJSON_IsObject(bh2)) {
                for (it = bh2->child; it; it = it->next) {
                    const char *key = kc_hdr_key(it->string);
                    const char *val = cJSON_IsString(it) ? it->valuestring : NULL;
                    if (!key || !val || !val[0]) continue;
                    if (len > 0) { if (len + 2 >= cap) break; out[len++] = '&'; out[len] = '\0'; }
                    if (kc_append_enc(out, cap, &len, key) != 0) { out[0] = '\0'; return; }
                    if (len + 2 >= cap) { out[0] = '\0'; return; }
                    out[len++] = '='; out[len] = '\0';
                    if (kc_append_enc(out, cap, &len, val) != 0) { out[0] = '\0'; return; }
                }
            }
        }
    }
    /* Some addons place headers at top level. */
    if (len == 0) {
        const cJSON *th = obj_get(item, "headers");
        if (cJSON_IsObject(th)) {
            for (it = th->child; it; it = it->next) {
                const char *key = kc_hdr_key(it->string);
                const char *val = cJSON_IsString(it) ? it->valuestring : NULL;
                if (!key || !val || !val[0]) continue;
                if (len > 0) { if (len + 2 >= cap) break; out[len++] = '&'; out[len] = '\0'; }
                if (kc_append_enc(out, cap, &len, key) != 0) { out[0] = '\0'; return; }
                if (len + 2 >= cap) { out[0] = '\0'; return; }
                out[len++] = '='; out[len] = '\0';
                if (kc_append_enc(out, cap, &len, val) != 0) { out[0] = '\0'; return; }
            }
        }
    }
    out[len] = '\0';
}

int kc_streams_parse(const char *json, int len, int addonIdx, kc_stream_t *out, int max,
                     int *count, int *ignored)
{
    cJSON *root;
    const cJSON *streams, *it;
    int n = 0, ign = 0;

    if (count) *count = 0;
    if (ignored) *ignored = 0;
    if (!json || len <= 0 || !out || !count) return -1;
    if (max > KC_MAX_STREAMS) max = KC_MAX_STREAMS;
    if (max < 0) max = 0;

    root = cJSON_ParseWithLength(json, (size_t)len);
    if (!root) return -1;
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return -1;
    }
    streams = obj_get(root, "streams");
    if (!cJSON_IsArray(streams)) {
        cJSON_Delete(root);
        return -1;
    }

    cJSON_ArrayForEach(it, streams) {
        const cJSON *url = NULL;
        if (cJSON_IsObject(it)) url = obj_get(it, "url");
        if (is_nonempty_str(url) && kc_is_direct_url(url->valuestring)) {
            if (n < max) {
                kc_stream_t *s = &out[n];
                memset(s, 0, sizeof *s);
                copy_str(s->name, (int)sizeof s->name, obj_get(it, "name"));
                copy_str(s->title, (int)sizeof s->title, obj_get(it, "title"));
                copy_str(s->description, (int)sizeof s->description, obj_get(it, "description"));
                copy_str(s->url, (int)sizeof s->url, url);
                kc_stream_headers(it, s->headers, (int)sizeof s->headers);
                s->addonIdx = addonIdx;
                n++;
            }
        } else {
            ign++;
        }
    }

    cJSON_Delete(root);
    *count = n;
    if (ignored) *ignored = ign;
    return 0;
}

int kc_addons_text_parse(const char *json, int len, kc_addon_t *out, int max, int *count)
{
    cJSON *root;
    const cJSON *addons, *it;
    int n = 0;

    if (!count) return -1;
    *count = 0;
    if (!json || len <= 0 || !out) return -1;
    if (max > KC_MAX_ADDONS) max = KC_MAX_ADDONS;
    if (max < 0) max = 0;

    root = cJSON_ParseWithLength(json, (size_t)len);
    if (!root) return -1;
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return -1;
    }
    addons = obj_get(root, "addons");
    if (!cJSON_IsArray(addons)) {
        cJSON_Delete(root);
        return -1;
    }

    cJSON_ArrayForEach(it, addons) {
        const cJSON *url, *enabled;
        kc_addon_t *a;
        if (n >= max) break;
        if (!cJSON_IsObject(it)) continue;
        url = obj_get(it, "url");
        if (!is_nonempty_str(url)) continue;
        a = &out[n];
        memset(a, 0, sizeof *a);
        copy_str(a->url, (int)sizeof a->url, url);
        copy_str(a->base, (int)sizeof a->base, obj_get(it, "base"));
        copy_str(a->name, (int)sizeof a->name, obj_get(it, "name"));
        copy_str(a->version, (int)sizeof a->version, obj_get(it, "version"));
        enabled = obj_get(it, "enabled");
        if (cJSON_IsBool(enabled))
            a->enabled = cJSON_IsTrue(enabled) ? 1 : 0;
        else
            a->enabled = 1;
        n++;
    }

    cJSON_Delete(root);
    *count = n;
    return 0;
}

int kc_addons_text_build(const kc_addon_t *a, int n, char *out, int cap)
{
    cJSON *root, *arr;
    char *text;
    size_t len;
    int i;

    if (!out || cap <= 0) return -1;
    out[0] = '\0';
    if (n < 0) n = 0;
    if (n > 0 && !a) return -1;

    root = cJSON_CreateObject();
    if (!root) return -1;
    arr = cJSON_CreateArray();
    if (!arr || !cJSON_AddItemToObject(root, "addons", arr)) {
        if (arr) cJSON_Delete(arr);
        cJSON_Delete(root);
        return -1;
    }

    for (i = 0; i < n; i++) {
        cJSON *o = cJSON_CreateObject();
        if (!o) {
            cJSON_Delete(root);
            return -1;
        }
        if (!cJSON_AddItemToArray(arr, o)) {
            cJSON_Delete(o);
            cJSON_Delete(root);
            return -1;
        }
        if (!cJSON_AddStringToObject(o, "url", a[i].url) ||
            !cJSON_AddStringToObject(o, "base", a[i].base) ||
            !cJSON_AddStringToObject(o, "name", a[i].name) ||
            !cJSON_AddStringToObject(o, "version", a[i].version) ||
            !cJSON_AddBoolToObject(o, "enabled", a[i].enabled ? 1 : 0)) {
            cJSON_Delete(root);
            return -1;
        }
    }

    text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!text) return -1;

    len = strlen(text);
    if (len + 1 > (size_t)cap) {
        free(text);
        return -1;
    }
    memcpy(out, text, len + 1);
    free(text);
    return (int)len;
}





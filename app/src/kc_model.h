// KaosCine data model, limits and on-disk paths. Pure C, no PS4 headers.
#ifndef KC_MODEL_H
#define KC_MODEL_H

#include <stdint.h>

#define KC_MAX_ADDONS 16
#define KC_MAX_CATALOGS 32
#define KC_MAX_METAS 200
#define KC_MAX_VIDEOS 400
#define KC_MAX_STREAMS 64
#define KC_MAX_GENRES 16
#define KC_MAX_EXTRA_OPTIONS 48
#define KC_MAX_RESOURCES 8
#define KC_MAX_IDPREFIX 8
#define KC_URL_MAX 512
#define KC_STREAM_URL_MAX 1280
#define KC_NAME_MAX 96
#define KC_VER_MAX 32
#define KC_ID_MAX 128

#define KC_TYPE_MOVIE (1u << 0)
#define KC_TYPE_SERIES (1u << 1)
#define KC_TYPE_TV (1u << 2)

#define KC_DATA_DIR "/data/kaoscine"
#define KC_ADDONS_PATH "/data/kaoscine/addons.json"
#define KC_MANIFEST_DIR "/data/kaoscine/manifests"
#define KC_CACHE_DIR "/data/kaoscine/cache"

typedef struct {
    char url[KC_URL_MAX];
    char base[KC_URL_MAX];
    char name[KC_NAME_MAX];
    char version[KC_VER_MAX];
    int enabled;
} kc_addon_t;

typedef struct {
    char name[24];
    char options[KC_MAX_EXTRA_OPTIONS][48];
    int noptions;
    int isRequired;
} kc_extra_t;

typedef struct {
    char type[16];
    char id[64];
    char name[KC_NAME_MAX];
    kc_extra_t extra[4];
    int nextra;
} kc_catalog_t;

typedef struct {
    char name[16];
    uint32_t types;
    char idPrefixes[KC_MAX_IDPREFIX][32];
    int nidPrefixes;
} kc_resource_t;

typedef struct {
    char id[KC_ID_MAX];
    char name[KC_NAME_MAX];
    char version[KC_VER_MAX];
    char base[KC_URL_MAX];
    uint32_t types;
    int ncatalogs;
    kc_catalog_t catalogs[KC_MAX_CATALOGS];
    int nresources;
    kc_resource_t resources[KC_MAX_RESOURCES];
    char idPrefixes[KC_MAX_IDPREFIX][32];
    int nidPrefixes;
} kc_manifest_t;

typedef struct {
    char id[KC_ID_MAX];
    char type[16];
    char name[160];
    char poster[KC_URL_MAX];
    char background[KC_URL_MAX];
    char description[1024];
    char releaseInfo[32];
    char genres[KC_MAX_GENRES][40];
    int ngenres;
    float imdbRating;
    char runtime[32];
} kc_meta_t;

typedef struct {
    char id[KC_ID_MAX];
    int season, episode;
    char title[KC_ID_MAX];
    char thumbnail[KC_URL_MAX];
} kc_video_t;

typedef struct {
    kc_meta_t meta;
    kc_video_t videos[KC_MAX_VIDEOS];
    int nvideos;
} kc_meta_detail_t;

typedef struct {
    char name[KC_NAME_MAX];
    char title[KC_ID_MAX];
    char description[160];
    char url[KC_STREAM_URL_MAX];
    char headers[512]; /* urlopt key=value&... forwarded request headers */
    int addonIdx;
} kc_stream_t;

#endif


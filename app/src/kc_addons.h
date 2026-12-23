// KaosCine addon store: installed addons in /data/kaoscine, cached manifests
// and the background network worker that serves catalogs, meta and streams.
#ifndef KC_ADDONS_H
#define KC_ADDONS_H

#include "kc_model.h"

#include <stdint.h>

// Load the store, the cached manifests, start the worker and refresh every
// enabled addon's manifest. Call once, from the main thread.
void kc_addons_init(void);

// Store access. The pointers stay valid until the next add/remove; copy what
// you keep across frames.
int kc_addon_count(void);
const kc_addon_t *kc_addon_at(int idx);
const kc_manifest_t *kc_addon_manifest(int idx);
int kc_addon_online(int idx);       // last manifest fetch succeeded
int kc_addon_validated(int idx);    // manifest parsed and cached

// 0 = refresh queued, -1 = not a manifest URL, -2 = duplicate or list full.
int kc_addon_add(const char *manifestUrl);
int kc_addon_find(const char *url);
int kc_addon_remove(int idx);       // 0 ok, -1 invalid index
int kc_addon_toggle(int idx);       // new enabled state, -1 invalid index

// Addons embedded at build time (private header); count is 0 on public builds.
int kc_private_preset_count(void);
int kc_private_preset_manifest(int idx, char *out, int cap); // 0 ok, full manifest URL
int kc_private_preset_installed(int idx);
int kc_addon_is_private_preset(int idx);

// One catalog a UI can open, flattened across enabled addons.
typedef struct {
    int addonIdx;
    char type[16];
    char id[64];
    char name[96];
    char genre[64];
    int hasSearch;
    int hasGenre;
} kc_catalog_ref_t;

int kc_catalog_refs(const char *type, kc_catalog_ref_t *out, int max);
int kc_addon_for_resource(const char *resource, const char *type, const char *id);
int kc_addons_meta_capable(const char *type, const char *id, int *out, int max);
int kc_addons_stream_capable(const char *type, const char *id, int *out, int max);
int kc_addons_search_capable(int *out, int max);

enum { KC_REQ_MANIFEST = 1, KC_REQ_CATALOG, KC_REQ_SEARCH, KC_REQ_META, KC_REQ_STREAMS };

// One worker result. `body` is malloc'd for catalog/search/meta/streams and
// NULL for manifest replies; the caller frees it.
typedef struct {
    int kind, addonIdx, batch, last, ok, len;
    char type[16];
    uint8_t *body;
} kc_reply_t;

// Each returns the new batch id (>0), or 0 when nothing was queued. A new
// request replaces the pending batch; replies of older batches still arrive
// tagged with their own id, so filter on the one you are waiting for.
int kc_request_catalog(int addonIdx, const char *type, const char *catId, const char *genre, int skip);
int kc_request_search(const char *query, const int *addonIdxs, int n);
int kc_request_meta(int addonIdx, const char *type, const char *id);
int kc_request_meta_multi(const char *type, const char *id, const int *addonIdxs, int n);
int kc_request_streams(const char *type, const char *id, const int *addonIdxs, int n);

// Pop one worker result. 1 = delivered, 0 = nothing queued.
int kc_poll_reply(kc_reply_t *out);

// Blocking fetch on the background channel: 0 ok (caller frees *buf), <0 error.
int kc_net_fetch(const char *url, int maxBytes, uint8_t **buf, int *len);

#endif


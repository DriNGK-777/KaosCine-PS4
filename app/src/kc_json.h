// KaosCine JSON parsers/builders: manifests, catalogs, meta, streams and
// addons.json text. Pure C + cJSON; no PS4 headers.
#ifndef KC_JSON_H
#define KC_JSON_H

#include "kc_model.h"

int kc_manifest_parse(const char *json, int len, const char *url, kc_manifest_t *out);
int kc_manifest_has(const kc_manifest_t *m, const char *resource, const char *type, const char *id);
int kc_manifest_search_catalog(const kc_manifest_t *m, const char *type, char *catId, int cap);
int kc_catalog_parse(const char *json, int len, kc_meta_t *out, int max, int *count);
int kc_meta_parse(const char *json, int len, kc_meta_detail_t *out);
int kc_streams_parse(const char *json, int len, int addonIdx, kc_stream_t *out, int max, int *count, int *ignored);
int kc_addons_text_parse(const char *json, int len, kc_addon_t *out, int max, int *count);
int kc_addons_text_build(const kc_addon_t *a, int n, char *out, int cap);

#endif

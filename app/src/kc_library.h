// Continue-watching library (local, /data). Pure C, no PS4 headers.
#ifndef KC_LIBRARY_H
#define KC_LIBRARY_H

#include "kc_model.h"

#define KC_LIB_MAX 24
#define KC_SPEC_MAX_L 1800

typedef struct {
    char type[16];
    char id[KC_ID_MAX];
    char videoId[KC_ID_MAX]; /* episode id, empty for movie */
    char name[200];
    char poster[KC_URL_MAX];
    char spec[KC_SPEC_MAX_L];
    int posSec;
    int durSec;
    unsigned long long updated;
} kc_continue_t;

void kc_lib_load(void);
int  kc_lib_count(void);
const kc_continue_t *kc_lib_get(int idx);
const kc_continue_t *kc_lib_find(const char *type, const char *id, const char *videoId);
void kc_lib_save_progress(const char *type, const char *id, const char *videoId,
                          const char *name, const char *poster,
                          const char *spec, int posSec, int durSec);
void kc_lib_remove(const char *type, const char *id, const char *videoId);

#endif

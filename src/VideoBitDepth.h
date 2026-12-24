#pragma once

#include <stdbool.h>
#include <string.h>

// Accept one exact version attribute. Unknown versions and ambiguous
// advertisements must stay on the legacy SDR path.
static inline bool supportsSdr10(const char* payload) {
    static const char key[] = "a=x-ss-video[0].bitDepthVersion:";
    bool found = false;
    while (payload && *payload) {
        size_t len = strcspn(payload, "\r\n");
        if (len >= sizeof(key) - 1 && !memcmp(payload, key, sizeof(key) - 1)) {
            if (found || len != sizeof(key) || payload[len - 1] != '1') return false;
            found = true;
        }
        payload += len;
        payload += strspn(payload, "\r\n");
    }
    return found;
}

static inline int confirmedSdrDepth(const char* bits) {
    if (bits && !strcmp(bits, "10")) return 10;
    if (bits && !strcmp(bits, "8")) return 8;
    return 0;
}

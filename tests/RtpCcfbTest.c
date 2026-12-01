#include "RtpCcfb.h"
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main(void) {
    static CCFB_RECEIVER rx;
    uint8_t buffer[CCFB_MAX_BYTES];
    int64_t begin, end;
    CHECK(ccfbMetricLimit(576, 60) == 248 && ccfbMetricLimit(900, 60) == 410);
    CHECK(ccfbMetricLimit(1400, 60) == CCFB_MAX_METRICS && ccfbMetricLimit(80, 60) == 0);
    CHECK(ccfbOffered("v=0\r\na=x-ss-video.ccfbVersion:1\r\n"));
    CHECK(!ccfbOffered("a=x-ss-video.ccfbVersion:10\n"));
    CHECK(!ccfbOffered("a=other:x-ss-video.ccfbVersion:1\n"));
    CHECK(!ccfbOffered(""));
    ccfbRecord(&rx, 65535, 998047, 2);
    ccfbRecord(&rx, 1, 500000, 3);
    CHECK(ccfbTakeRange(&rx, &begin, &end) && end - begin == 3);
    CHECK(!ccfbTakeRange(&rx, &begin, &end));
    size_t n = ccfbEncode(&rx, begin, 3, 1000000, 0x01020304, buffer);
    const uint8_t expected[] = {
        0x8b,205,0,6, 0,0,0,1, 0,0,0,0, 0xff,0xff,0,3,
        0xc0,2,0,0, 0xe2,0,0,0, 1,2,3,4
    };
    CHECK(n == sizeof(expected) && !memcmp(buffer, expected, n) && ccfbValid(buffer, n));
    ccfbRecord(&rx, 0, 1000000, 1);
    ccfbRecord(&rx, 65535, 1001000, 3);
    ccfbRecord(&rx, 65535, 1002000, 1);
    CHECK(ccfbTakeRange(&rx, &begin, &end) && end - begin == 3);
    ccfbEncode(&rx, begin, 3, 1000000, 0, buffer);
    CHECK(ccfbRead16(buffer + 16) == 0xe002 && ccfbRead16(buffer + 18) == 0xa000);
    ccfbEncode(&rx, begin, 3, 500001, 0, buffer);
    CHECK(ccfbRead16(buffer + 16) == 0xffff);
    ccfbEncode(&rx, begin, 3, 10000000, 0, buffer);
    CHECK(ccfbRead16(buffer + 16) == 0xfffe);
    CHECK(ccfbCompactNtp(65535999999ULL) == 0xffffffff && ccfbCompactNtp(65536000000ULL) == 0);
    for (int i = 2; i <= CCFB_HISTORY + 99; ++i) ccfbRecord(&rx, (uint16_t)i, i, 0);
    CHECK(ccfbTakeRange(&rx, &begin, &end) && end - begin == CCFB_HISTORY);
    CHECK(ccfbEncode(&rx, begin, CCFB_MAX_METRICS, 20000, 10, buffer) == sizeof(buffer));
    CHECK(ccfbValid(buffer, sizeof(buffer)));
    ccfbRecord(&rx, 1, 30000, 3);
    CHECK(!ccfbTakeRange(&rx, &begin, &end));
    buffer[3] ^= 1;
    CHECK(!ccfbValid(buffer, sizeof(buffer)));
    return 0;
}

#include "VideoBitDepth.h"
#include <stdio.h>

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "%s\n", #condition); return 1; } } while (0)
#define V1 "a=x-ss-video[0].bitDepthVersion:1"
int main(void) {
    CHECK(!supportsSdr10(NULL));
    CHECK(!supportsSdr10("a=x-ss-video[0].fecControlVersion:1\n"));
    CHECK(supportsSdr10("v=0\r\n" V1 "\r\na=other:1"));
    CHECK(supportsSdr10(V1));
    CHECK(!supportsSdr10(V1 "0\n"));
    CHECK(!supportsSdr10(V1 "\n" V1));
    CHECK(!supportsSdr10("a=x-ss-video[0].bitDepthVersion:2"));
    CHECK(confirmedSdrDepth("10") == 10);
    CHECK(confirmedSdrDepth("8") == 8);
    CHECK(!confirmedSdrDepth(NULL));
    CHECK(!confirmedSdrDepth("10invalid"));
    return 0;
}

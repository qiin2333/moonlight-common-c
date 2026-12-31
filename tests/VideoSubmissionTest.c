// Exercise the real frame handoff without a socket or hardware decoder.
#define notifyKeyFrameReceived testNotifyKeyFrameReceived
#define connectionReceivedCompleteFrame testConnectionReceivedCompleteFrame
#define LiGetCurrentHostDisplayHdrMode testGetCurrentHostDisplayHdrMode
#define LiRequestIdrFrame testRequestIdrFrame
#include "../src/Limelight-internal.h"

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); exit(EXIT_FAILURE); \
} } while (0)

static int live, submitted, reported, idrs;

void testNotifyKeyFrameReceived(void) {}
bool testGetCurrentHostDisplayHdrMode(void) { return false; }
void testRequestIdrFrame(void) { idrs++; }
void testConnectionReceivedCompleteFrame(uint32_t frame, bool ltr) {
    (void)frame;
    (void)ltr;
    reported++;
}

// Count only the depacketizer's frame holders and fragments.
static void* trackedMalloc(size_t size) {
    void* ptr = malloc(size);
    CHECK(ptr != NULL);
    live++;
    return ptr;
}

static void trackedFree(void* ptr) {
    if (ptr) {
        CHECK(live > 0);
        live--;
        free(ptr);
    }
}

#define malloc trackedMalloc
#define free trackedFree
#include "../src/VideoDepacketizer.c"
#undef free
#undef malloc

static int submit(PDECODE_UNIT unit) {
    CHECK(unit->fullLength == 8 && unit->bufferList->next != NULL);
    CHECK(live == 2); // Direct submission owns only the two fragments.
    submitted++;
    return DR_OK;
}

static void start(int capabilities) {
    CHECK(live == 0);
    reported = submitted = idrs = 0;
    NegotiatedVideoFormat = VIDEO_FORMAT_AV1_MAIN8;
    VideoCallbacks.capabilities = capabilities;
    VideoCallbacks.submitDecodeUnit = submit;
    initializeVideoDepacketizer(1392);
}

static void offer(int frame) {
    char bytes[4] = {0};
    queueFragment(NULL, bytes, 0, sizeof(bytes));
    queueFragment(NULL, bytes, 0, sizeof(bytes));
    frameType = FRAME_TYPE_IDR;
    nextFrameNumber = frame + 1;
    reassembleFrame(frame, false);
}

static void testInterruptedOffer(bool drain) {
    start(CAPABILITY_DIRECT_SUBMIT_AVC);
    offer(1);
    CHECK(LiGetPendingVideoFrames() == 1 && live == 3);
    if (drain) {
        LbqSignalQueueDrain(&decodeUnitQueue);
    }
    else {
        stopVideoDepacketizer();
    }

    // The receive thread completes one last frame after the queue stops.
    offer(2);
    CHECK(submitted == 0 && reported == 1 && idrs == 0);
    CHECK(LiGetPendingVideoFrames() == 1 && live == 3);

    // Queued handles must retain their ownership through teardown.
    VideoCallbacks.capabilities = CAPABILITY_DIRECT_SUBMIT;
    destroyVideoDepacketizer();
    CHECK(live == 0);
}

int main(void) {
    const int fast = CAPABILITY_DIRECT_SUBMIT_AVC | CAPABILITY_DIRECT_SUBMIT_HEVC;
    CHECK(getVideoSubmitMode(VIDEO_FORMAT_H264_HIGH8_444, CAPABILITY_DIRECT_SUBMIT_AVC) == VIDEO_SUBMIT_DIRECT);
    CHECK(getVideoSubmitMode(VIDEO_FORMAT_H265_MAIN10, CAPABILITY_DIRECT_SUBMIT_HEVC) == VIDEO_SUBMIT_DIRECT);
    CHECK(getVideoSubmitMode(VIDEO_FORMAT_H265, CAPABILITY_DIRECT_SUBMIT_AVC) == VIDEO_SUBMIT_QUEUED);
    CHECK(getVideoSubmitMode(VIDEO_FORMAT_AV1_MAIN10, fast) == VIDEO_SUBMIT_QUEUED);
    CHECK(getVideoSubmitMode(VIDEO_FORMAT_H264, CAPABILITY_DIRECT_SUBMIT_AV1) == VIDEO_SUBMIT_QUEUED);
    CHECK(getVideoSubmitMode(VIDEO_FORMAT_H265, 0) == VIDEO_SUBMIT_QUEUED);
    CHECK(getVideoSubmitMode(VIDEO_FORMAT_AV1_MAIN8, CAPABILITY_DIRECT_SUBMIT) == VIDEO_SUBMIT_DIRECT);
    CHECK(getVideoSubmitMode(VIDEO_FORMAT_PYROWAVE, CAPABILITY_DIRECT_SUBMIT) == VIDEO_SUBMIT_QUEUED);
    CHECK(getVideoSubmitMode(VIDEO_FORMAT_PYROWAVE, CAPABILITY_PULL_RENDERER) == VIDEO_SUBMIT_PULL);
    CHECK(getVideoSubmitMode(VIDEO_FORMAT_AV1_MAIN8, CAPABILITY_PULL_RENDERER) == VIDEO_SUBMIT_PULL);

    start(CAPABILITY_DIRECT_SUBMIT_AV1);
    offer(1);
    CHECK(submitted == 1 && reported == 1 && !LiGetPendingVideoFrames() && live == 0);
    stopVideoDepacketizer();
    destroyVideoDepacketizer();

    start(fast);
    offer(1);
    offer(2);
    CHECK(submitted == 0 && reported == 2 && live == 6);
    for (int frame = 1; frame <= 2; frame++) {
        VIDEO_FRAME_HANDLE handle;
        PDECODE_UNIT unit;
        CHECK(LiPollNextVideoFrame(&handle, &unit));
        CHECK(unit->frameNumber == frame);
        LiCompleteVideoFrame(handle, DR_OK);
    }
    CHECK(!LiGetPendingVideoFrames() && live == 0);
    stopVideoDepacketizer();
    destroyVideoDepacketizer();

    testInterruptedOffer(false);
    testInterruptedOffer(true);

    // Queue overflow still flushes the backlog and requests a key frame.
    start(fast);
    int limit = decodeUnitQueue.sizeBound;
    for (int frame = 1; frame <= limit + 1; frame++) {
        offer(frame);
    }
    CHECK(!LiGetPendingVideoFrames() && live == 0);
    CHECK(reported == limit && submitted == 0 && idrs == 1);
    stopVideoDepacketizer();
    destroyVideoDepacketizer();
    return 0;
}

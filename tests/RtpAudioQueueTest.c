// Drive the real queue at precise arrival times without sleeping.
#define PltGetMicroseconds AudioQueueTestTimeUs
#include "../src/RtpAudioQueue.c"
#undef PltGetMicroseconds

static uint64_t nowUs;

uint64_t AudioQueueTestTimeUs(void) {
    return nowUs;
}

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Line %d (%d ms packets): %s\n", __LINE__, AudioPacketDuration, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static int addPacket(PRTP_AUDIO_QUEUE queue, uint16_t sequence) {
    struct {
        RTP_PACKET rtp;
        uint8_t payload[4];
    } packet = {0};
    packet.rtp.header = 0x80;
    packet.rtp.packetType = 97;
    packet.rtp.sequenceNumber = sequence;
    packet.rtp.timestamp = sequence * AudioPacketDuration;
    return RtpaAddPacket(queue, &packet.rtp, sizeof(packet));
}

static void prepareGap(PRTP_AUDIO_QUEUE queue, bool reordered) {
    nowUs = 1000000;
    RtpaInitializeQueue(queue);
    // Synchronize at block 4, then optionally deliver a stale packet from that block.
    CHECK(addPacket(queue, 0) == 0);
    for (uint16_t seq = 4; seq < 8; seq++) {
        CHECK(RTPQ_HANDLE_NOW(addPacket(queue, seq)));
    }
    if (reordered) {
        CHECK(addPacket(queue, 6) == 0);
    }
    CHECK(queue->receivedOosData == reordered);
    CHECK(RTPQ_HANDLE_NOW(addPacket(queue, 8)));
    CHECK(addPacket(queue, 10) == 0); // Still waiting for packet 9.
}

static void checkWait(int durationMs, uint64_t waitUs) {
    RTP_AUDIO_QUEUE queue;
    AudioPacketDuration = durationMs;
    prepareGap(&queue, true);
    nowUs += waitUs - 1;
    CHECK(addPacket(&queue, 12) == 0);
    nowUs++;
    CHECK(addPacket(&queue, 13) == 0);
    CHECK(queue.stats.packetCountFecFailed == 0);
    nowUs++;
    CHECK(RTPQ_PACKET_READY(addPacket(&queue, 14)));
    CHECK(queue.stats.packetCountFecFailed == 1);
    RtpaCleanupQueue(&queue);
}

int main(void) {
    AppVersionQuad[0] = 7;
    AppVersionQuad[1] = 1;
    AppVersionQuad[2] = 431;
    checkWait(1, 14000);
    checkWait(5, 30000);
    checkWait(10, 50000);
    checkWait(32, 138000);

    RTP_AUDIO_QUEUE queue;
    AudioPacketDuration = 5;
    prepareGap(&queue, true);
    nowUs += 20000;
    CHECK(addPacket(&queue, 12) == 0);
    nowUs += 5000;
    CHECK(RTPQ_HANDLE_NOW(addPacket(&queue, 9)));
    uint16_t length;
    PRTP_PACKET next = RtpaGetQueuedPacket(&queue, 0, &length);
    CHECK(next && length >= sizeof(RTP_PACKET) && next->sequenceNumber == 10);
    free(next);
    CHECK(queue.stats.packetCountFecFailed == 0);
    RtpaCleanupQueue(&queue);

    // Without recent reordering, the next block should still trigger fast recovery.
    prepareGap(&queue, false);
    CHECK(RTPQ_PACKET_READY(addPacket(&queue, 12)));
    CHECK(queue.stats.packetCountFecFailed == 1);
    RtpaCleanupQueue(&queue);
    return 0;
}

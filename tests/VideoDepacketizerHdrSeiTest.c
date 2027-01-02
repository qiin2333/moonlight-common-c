// Exercise the HEVC prefix SEI policy against mixed dynamic HDR metadata.
// Old Sunshine hosts can keep emitting CUVA HDR Vivid prefix SEI after the
// session negotiated HDR10+, which black-screens some decoders. The
// depacketizer must strip the un-negotiated Vivid SEI while preserving
// HDR10+ and every other SEI payload.
#define notifyKeyFrameReceived testNotifyKeyFrameReceived
#define connectionReceivedCompleteFrame testConnectionReceivedCompleteFrame
#define LiGetCurrentHostDisplayHdrMode testGetCurrentHostDisplayHdrMode
#include "../src/VideoDepacketizer.c"
#include "../src/DynamicHdr.h"

#include <stdio.h>
#include <string.h>

void testNotifyKeyFrameReceived(void) {}
void testConnectionReceivedCompleteFrame(uint32_t frameNumber, bool frameIsLTR) {
    (void)frameNumber;
    (void)frameIsLTR;
}
bool testGetCurrentHostDisplayHdrMode(void) { return true; }

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

// Builds an Annex B NALU: <start code><2-byte HEVC header><rbsp-like body>.
static size_t hevcNal(uint8_t* out, size_t capacity,
                      uint8_t nalHeaderFirst, uint8_t nalHeaderSecond,
                      const uint8_t* body, size_t bodyLength) {
    const uint8_t startCode[] = {0x00, 0x00, 0x00, 0x01};
    const size_t length = sizeof(startCode) + 2 + bodyLength;
    if (length > capacity) {
        return 0;
    }
    memcpy(out, startCode, sizeof(startCode));
    out[4] = nalHeaderFirst;
    out[5] = nalHeaderSecond;
    if (bodyLength != 0) {
        memcpy(out + 6, body, bodyLength);
    }
    return length;
}

// Builds a prefix SEI NALU with a single payload of the requested type.
static size_t hevcSeiNal(uint8_t* out, size_t capacity,
                         uint8_t payloadType, const uint8_t* payload,
                         size_t payloadLength) {
    uint8_t body[512];
    size_t bodyLength = 0;
    if (payloadLength >= 255) {
        return 0;
    }
    body[bodyLength++] = payloadType;
    body[bodyLength++] = (uint8_t)payloadLength;
    memcpy(body + bodyLength, payload, payloadLength);
    bodyLength += payloadLength;
    return hevcNal(out, capacity, 0x4E, 0x01, body, bodyLength);
}

static size_t scanStrippedNals(const uint8_t* data, size_t length,
                               uint8_t* outTypes, size_t capacity) {
    BUFFER_DESC cursor = {(char*)data, 0, (unsigned int)length};
    size_t count = 0;
    while (cursor.length != 0) {
        BUFFER_DESC startSeq;
        if (getAnnexBStartSequence(&cursor, &startSeq) && count < capacity) {
            outTypes[count++] =
                (uint8_t)HEVC_NAL_TYPE(startSeq.data[startSeq.offset + startSeq.length]);
        }
        skipToNextNalOrEnd(&cursor);
    }
    return count;
}

int main(void) {
    uint8_t vivid[256];
    uint8_t hdr10Plus[256];
    uint8_t otherSei[256];
    uint8_t sps[64];
    uint8_t multiNal[1024];
    uint8_t strippedTypes[16];
    size_t vividLength;
    size_t hdr10PlusLength;
    size_t otherSeiLength;
    size_t spsLength;
    size_t multiNalLength;
    size_t strippedCount;

    // CUVA HDR Vivid: T.35 country 0xB5, provider 0x003A.
    const uint8_t vividPayload[] = {0xB5, 0x00, 0x3A, 0x00, 0x05, 0x01, 0x02, 0x03};
    // Samsung HDR10+ (ST 2094-40): T.35 country 0xB5, provider 0x003C.
    const uint8_t hdr10PlusPayload[] = {0xB5, 0x00, 0x3C, 0x00, 0x01, 0x04, 0x2C, 0x01};
    // Non-T.35 SEI payload (raw byte payload type).
    const uint8_t otherPayload[] = {0x11, 0x22, 0x33, 0x44};
    // HEVC SPS NAL header: nal_unit_type 33.
    const uint8_t spsBody[] = {0x01, 0x02, 0x03};

    vividLength = hevcSeiNal(vivid, sizeof(vivid), 5, vividPayload, sizeof(vividPayload));
    hdr10PlusLength = hevcSeiNal(hdr10Plus, sizeof(hdr10Plus), 5, hdr10PlusPayload, sizeof(hdr10PlusPayload));
    otherSeiLength = hevcSeiNal(otherSei, sizeof(otherSei), 5, otherPayload, sizeof(otherPayload));
    spsLength = hevcNal(sps, sizeof(sps), 0x42, 0x01, spsBody, sizeof(spsBody));
    CHECK(vividLength != 0);
    CHECK(hdr10PlusLength != 0);
    CHECK(otherSeiLength != 0);
    CHECK(spsLength != 0);

    NegotiatedVideoFormat = VIDEO_FORMAT_H265;
    VideoCallbacks.capabilities = CAPABILITY_PRESERVE_HEVC_SEI;

    // The bug scenario: HDR10+ negotiated, old host still emits Vivid.
    NegotiatedDynamicHdrFormat = DYNAMIC_HDR_FORMAT_HDR10_PLUS;
    CHECK(isHevcHdrVividSeiNal(&(BUFFER_DESC){(char*)vivid, 0, (unsigned int)vividLength}));
    CHECK(!isHevcHdrVividSeiNal(&(BUFFER_DESC){(char*)hdr10Plus, 0, (unsigned int)hdr10PlusLength}));
    CHECK(!isHevcHdrVividSeiNal(&(BUFFER_DESC){(char*)otherSei, 0, (unsigned int)otherSeiLength}));
    CHECK(!isHevcHdrVividSeiNal(&(BUFFER_DESC){(char*)sps, 0, (unsigned int)spsLength}));
    CHECK(!shouldPreserveHevcSei(&(BUFFER_DESC){(char*)vivid, 0, (unsigned int)vividLength}));
    CHECK(shouldPreserveHevcSei(&(BUFFER_DESC){(char*)hdr10Plus, 0, (unsigned int)hdr10PlusLength}));
    CHECK(shouldPreserveHevcSei(&(BUFFER_DESC){(char*)otherSei, 0, (unsigned int)otherSeiLength}));
    CHECK(!shouldPreserveHevcSei(&(BUFFER_DESC){(char*)sps, 0, (unsigned int)spsLength}));

    // Dolby Vision sessions must also drop un-negotiated Vivid metadata.
    NegotiatedDynamicHdrFormat = DYNAMIC_HDR_FORMAT_DOLBY_VISION_PROFILE_81;
    CHECK(!shouldPreserveHevcSei(&(BUFFER_DESC){(char*)vivid, 0, (unsigned int)vividLength}));

    NegotiatedDynamicHdrFormat = DYNAMIC_HDR_FORMAT_NONE;
    CHECK(!shouldPreserveHevcSei(&(BUFFER_DESC){(char*)vivid, 0, (unsigned int)vividLength}));

    // Negotiated Vivid sessions keep Vivid SEI.
    NegotiatedDynamicHdrFormat = DYNAMIC_HDR_FORMAT_VIVID_PQ;
    CHECK(shouldPreserveHevcSei(&(BUFFER_DESC){(char*)vivid, 0, (unsigned int)vividLength}));
    NegotiatedDynamicHdrFormat = DYNAMIC_HDR_FORMAT_VIVID_HLG;
    CHECK(shouldPreserveHevcSei(&(BUFFER_DESC){(char*)vivid, 0, (unsigned int)vividLength}));

    // The policy stays HEVC-only and capability-gated.
    NegotiatedDynamicHdrFormat = DYNAMIC_HDR_FORMAT_HDR10_PLUS;
    NegotiatedVideoFormat = VIDEO_FORMAT_H264;
    CHECK(!shouldPreserveHevcSei(&(BUFFER_DESC){(char*)vivid, 0, (unsigned int)vividLength}));
    NegotiatedVideoFormat = VIDEO_FORMAT_H265;
    VideoCallbacks.capabilities = 0;
    CHECK(!shouldPreserveHevcSei(&(BUFFER_DESC){(char*)hdr10Plus, 0, (unsigned int)hdr10PlusLength}));
    VideoCallbacks.capabilities = CAPABILITY_PRESERVE_HEVC_SEI;

    // A buffer that extends past the NALU (as in the depacketizer strip loops)
    // must not leak subsequent NAL bytes into the detection result.
    multiNalLength = vividLength;
    memcpy(multiNal, vivid, vividLength);
    memcpy(multiNal + multiNalLength, hdr10Plus, hdr10PlusLength);
    multiNalLength += hdr10PlusLength;
    CHECK(isHevcHdrVividSeiNal(&(BUFFER_DESC){(char*)multiNal, 0, (unsigned int)multiNalLength}));
    CHECK(!isHevcHdrVividSeiNal(&(BUFFER_DESC){(char*)multiNal + vividLength,
                                               0, (unsigned int)(multiNalLength - vividLength)}));

    // The production strip condition drops exactly the Vivid NALU and keeps
    // HDR10+ plus later structural NALUs intact.
    memcpy(multiNal + multiNalLength, sps, spsLength);
    multiNalLength += spsLength;
    {
        BUFFER_DESC cursor = {(char*)multiNal, 0, (unsigned int)multiNalLength};
        while (isSeiNal(&cursor) && !shouldPreserveHevcSei(&cursor)) {
            skipToNextNal(&cursor);
        }
        CHECK(HEVC_NAL_TYPE(((uint8_t*)cursor.data)[cursor.offset + 4]) == HEVC_NAL_TYPE_SEI);
        CHECK(memcmp(cursor.data + cursor.offset, hdr10Plus, hdr10PlusLength) == 0);
    }

    strippedCount = scanStrippedNals(multiNal, multiNalLength,
                                     strippedTypes, sizeof(strippedTypes));
    CHECK(strippedCount == 3);
    CHECK(strippedTypes[0] == HEVC_NAL_TYPE_SEI);
    CHECK(strippedTypes[1] == HEVC_NAL_TYPE_SEI);
    CHECK(strippedTypes[2] == HEVC_NAL_TYPE_SPS);

    puts("PASS: HEVC dynamic HDR SEI preservation policy");
    return 0;
}

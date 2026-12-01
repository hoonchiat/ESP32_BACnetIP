/*
 * test_bacnet_npdu.c — BACnet network layer (clause 6) codec.
 */
#include "bacnet_npdu.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)

int main(void)
{
    npdu_decoded_t d;
    uint8_t apdu[] = { 0x10, 0x08 };     /* a Who-Is, say */

    /* ---- local request, expecting reply (ctrl 0x04) ---- */
    uint8_t loc[] = { 0x01, 0x04, 0x10, 0x08 };
    CHECK(npdu_decode(loc, sizeof loc, &d) == 0 &&
          d.version == 1 && !d.network_message && d.expecting_reply &&
          !d.dest_present && !d.src_present &&
          d.apdu && d.apdu_len == 2 && d.apdu[0] == 0x10,
          "decode local request (expecting-reply) -> APDU");

    /* ---- local, no reply expected (ctrl 0x00) ---- */
    uint8_t loc0[] = { 0x01, 0x00, 0x30, 0x00 };
    CHECK(npdu_decode(loc0, sizeof loc0, &d) == 0 && !d.expecting_reply &&
          d.apdu_len == 2,
          "decode local no-reply");

    /* ---- reject wrong version ---- */
    uint8_t badv[] = { 0x02, 0x00, 0x10 };
    CHECK(npdu_decode(badv, sizeof badv, &d) < 0, "reject version != 1");

    /* ---- network-layer message (ctrl bit7) -> no APDU ---- */
    uint8_t net[] = { 0x01, 0x80, 0x00 /*Who-Is-Router-To-Network*/ };
    CHECK(npdu_decode(net, sizeof net, &d) == 0 && d.network_message && d.apdu == NULL,
          "network-layer message -> network_message, no APDU");

    /* ---- source route present (ctrl 0x08): SNET=5, SLEN=1, SADR=0x22 ---- */
    uint8_t src[] = { 0x01, 0x0C /*src+expect*/, 0x00, 0x05, 0x01, 0x22, 0x10, 0x08 };
    CHECK(npdu_decode(src, sizeof src, &d) == 0 && d.src_present &&
          d.src.net == 5 && d.src.len == 1 && d.src.addr[0] == 0x22 &&
          d.apdu && d.apdu_len == 2 && d.apdu[0] == 0x10,
          "decode with source route -> src captured + APDU offset");

    /* ---- dest present (ctrl 0x20): DNET=0xFFFF, DLEN=0, +hop, then APDU ---- */
    uint8_t dst[] = { 0x01, 0x24 /*dest+expect*/, 0xFF, 0xFF, 0x00, 0xFF /*hop*/, 0x10, 0x08 };
    CHECK(npdu_decode(dst, sizeof dst, &d) == 0 && d.dest_present &&
          d.dnet == 0xFFFF && d.apdu && d.apdu_len == 2,
          "decode with dest (global broadcast) + hop -> APDU offset");

    /* ---- encode local response (dest NULL) ---- */
    uint8_t out[32];
    int n = npdu_encode(out, sizeof out, false, NULL, apdu, sizeof apdu);
    CHECK(n == 4 && out[0] == 0x01 && out[1] == 0x00 &&
          out[2] == 0x10 && out[3] == 0x08,
          "encode local response (ctrl 0x00 + APDU)");

    /* ---- encode routed reply then decode it back ---- */
    npdu_addr_t dest = { .net = 5, .len = 1, .addr = { 0x22 } };
    n = npdu_encode(out, sizeof out, false, &dest, apdu, sizeof apdu);
    CHECK(n == 2 + 2 + 1 + 1 + 1 + 2 &&       /* ver+ctrl + DNET + DLEN + DADR + Hop + APDU */
          out[1] == 0x20 /*dest present*/ && out[2] == 0x00 && out[3] == 0x05 &&
          out[4] == 0x01 && out[5] == 0x22,
          "encode routed reply (DNET/DLEN/DADR + hop)");
    CHECK(npdu_decode(out, n, &d) == 0 && d.dest_present && d.dnet == 5 &&
          d.apdu_len == 2 && d.apdu[0] == 0x10,
          "routed reply decodes back to same APDU");

    printf("ok  : NPDU encode/decode (local/net-msg/src-route/dest/routed)\n");
    printf(fails ? "\n%d FAILURE(S)\n" : "\nALL BACNET_NPDU TESTS PASSED\n", fails);
    return fails ? 1 : 0;
}

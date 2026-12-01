/*
 * test_bacnet_bvlc.c — BACnet/IP Virtual Link Control (Annex J) codec.
 */
#include "bacnet_bvlc.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)

int main(void)
{
    uint8_t out[64];
    bvlc_decoded_t d;

    /* ---- decode Original-Unicast ---- */
    uint8_t npdu[] = { 0x01, 0x00, 0x10, 0x08 };      /* arbitrary NPDU payload */
    uint8_t uni[4 + sizeof npdu];
    uni[0] = 0x81; uni[1] = BVLC_ORIGINAL_UNICAST;
    uni[2] = 0x00; uni[3] = (uint8_t)(4 + sizeof npdu);
    memcpy(uni + 4, npdu, sizeof npdu);
    CHECK(bvlc_decode(uni, sizeof uni, &d) == 0 &&
          d.function == BVLC_ORIGINAL_UNICAST &&
          d.npdu_len == sizeof npdu && d.npdu &&
          memcmp(d.npdu, npdu, sizeof npdu) == 0 && !d.has_origin,
          "decode Original-Unicast -> NPDU");

    /* ---- decode Original-Broadcast ---- */
    uint8_t bc[4 + sizeof npdu];
    memcpy(bc, uni, sizeof uni);
    bc[1] = BVLC_ORIGINAL_BROADCAST;
    CHECK(bvlc_decode(bc, sizeof bc, &d) == 0 &&
          d.function == BVLC_ORIGINAL_BROADCAST && d.npdu_len == sizeof npdu,
          "decode Original-Broadcast -> NPDU");

    /* ---- decode Forwarded-NPDU (origin addr extracted) ---- */
    uint8_t fwd[4 + 6 + sizeof npdu];
    fwd[0] = 0x81; fwd[1] = BVLC_FORWARDED_NPDU;
    fwd[2] = 0x00; fwd[3] = (uint8_t)sizeof fwd;
    fwd[4] = 192; fwd[5] = 168; fwd[6] = 1; fwd[7] = 50;     /* origin IP */
    fwd[8] = 0xBA; fwd[9] = 0xC0;                             /* origin port 47808 */
    memcpy(fwd + 10, npdu, sizeof npdu);
    CHECK(bvlc_decode(fwd, sizeof fwd, &d) == 0 &&
          d.function == BVLC_FORWARDED_NPDU && d.has_origin &&
          d.origin_ip[0] == 192 && d.origin_ip[3] == 50 &&
          d.origin_port == 47808 &&
          d.npdu_len == sizeof npdu && memcmp(d.npdu, npdu, sizeof npdu) == 0,
          "decode Forwarded-NPDU -> origin + NPDU");

    /* ---- decode BVLC-Result ---- */
    uint8_t res[6] = { 0x81, BVLC_RESULT, 0x00, 0x06, 0x00, 0x30 };
    CHECK(bvlc_decode(res, sizeof res, &d) == 0 &&
          d.function == BVLC_RESULT && d.result_code == BVLC_RESULT_REGISTER_FD_NAK,
          "decode BVLC-Result -> code");

    /* ---- rejects ---- */
    uint8_t bad_type[6] = { 0x82, BVLC_RESULT, 0x00, 0x06, 0, 0 };
    CHECK(bvlc_decode(bad_type, sizeof bad_type, &d) < 0, "reject non-0x81 type");
    uint8_t bad_len[6] = { 0x81, BVLC_RESULT, 0x00, 0x09 /*wrong*/, 0, 0 };
    CHECK(bvlc_decode(bad_len, sizeof bad_len, &d) < 0, "reject length mismatch");
    CHECK(bvlc_decode(uni, 3, &d) < 0, "reject too-short");

    /* ---- encode Original-Unicast round-trips ---- */
    int n = bvlc_encode_npdu(out, sizeof out, BVLC_ORIGINAL_UNICAST, npdu, sizeof npdu);
    CHECK(n == (int)(4 + sizeof npdu) && out[0] == 0x81 &&
          out[1] == BVLC_ORIGINAL_UNICAST && out[3] == (uint8_t)n &&
          bvlc_decode(out, n, &d) == 0 && d.npdu_len == sizeof npdu,
          "encode Original-Unicast round-trip");

    /* ---- encode result + register-FD ---- */
    n = bvlc_encode_result(out, sizeof out, BVLC_RESULT_SUCCESS);
    CHECK(n == 6 && out[1] == BVLC_RESULT && out[4] == 0 && out[5] == 0,
          "encode BVLC-Result");
    n = bvlc_encode_register_fd(out, sizeof out, 600);
    CHECK(n == 6 && out[1] == BVLC_REGISTER_FD && out[4] == 0x02 && out[5] == 0x58,
          "encode Register-Foreign-Device (TTL 600)");

    /* ---- encode rejects bad function ---- */
    CHECK(bvlc_encode_npdu(out, sizeof out, BVLC_RESULT, npdu, sizeof npdu) < 0,
          "encode_npdu rejects non-NPDU function");

    printf("ok  : BVLC encode/decode (unicast/broadcast/forwarded/result/FD)\n");
    printf(fails ? "\n%d FAILURE(S)\n" : "\nALL BACNET_BVLC TESTS PASSED\n", fails);
    return fails ? 1 : 0;
}

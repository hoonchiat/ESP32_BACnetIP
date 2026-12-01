/*
 * test_bacnet_apdu.c — Phase 1 application layer: Who-Is -> I-Am.
 */
#include "bacnet_apdu.h"
#include "bacnet_tag.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)

static const bacnet_device_info_t DEV = {
    .device_instance = 260001,
    .device_name = "ESP32-BACnetIP",
    .vendor_id = 0,
    .max_apdu = 1476,
    .segmentation = BACNET_SEGMENTATION_NONE,
};

/* verify an I-Am APDU describes our device */
static int is_iam_for_dev(const uint8_t *a, int n)
{
    /* I-Am: 0x10 0x00, then app-tagged object-id: tag 0xC4 + 4 value bytes.
     * bacnet_decode_object_id consumes the 4 value bytes (past the tag). */
    if (n < 7 || a[0] != 0x10 || a[1] != BACNET_UNCONF_I_AM || a[2] != 0xC4) return 0;
    uint16_t t; uint32_t inst;
    if (bacnet_decode_object_id(a + 3, n - 3, &t, &inst) != 4) return 0;
    return t == BACNET_OBJ_DEVICE && inst == DEV.device_instance;
}

int main(void)
{
    uint8_t out[64];

    /* ---- unconstrained Who-Is -> I-Am ---- */
    uint8_t whois[] = { 0x10, 0x08 };
    int n = bacnet_apdu_discovery(whois, sizeof whois, &DEV, out, sizeof out);
    CHECK(n > 0 && is_iam_for_dev(out, n), "unconstrained Who-Is -> I-Am(260001)");

    /* verify the rest of the I-Am fields (max-apdu, segmentation, vendor) */
    {
        int i = 2 + 1 + 4;             /* past 0x10 0x00 + tag 0xC4 + 4 value bytes */
        uint8_t tag; bool ctx; uint32_t lvt, v;
        int t = bacnet_decode_tag(out + i, n - i, &tag, &ctx, &lvt);
        CHECK(t > 0 && !ctx && tag == BACNET_TAG_UNSIGNED_INT &&
              bacnet_decode_unsigned(out + i + t, n - i - t, lvt, &v) > 0 && v == 1476,
              "I-Am max-apdu == 1476");
        i += t + (int)lvt;
        t = bacnet_decode_tag(out + i, n - i, &tag, &ctx, &lvt);
        CHECK(t > 0 && tag == BACNET_TAG_ENUMERATED &&
              bacnet_decode_enumerated(out + i + t, n - i - t, lvt, &v) > 0 &&
              v == BACNET_SEGMENTATION_NONE,
              "I-Am segmentation == no-segmentation");
        i += t + (int)lvt;
        t = bacnet_decode_tag(out + i, n - i, &tag, &ctx, &lvt);
        CHECK(t > 0 && tag == BACNET_TAG_UNSIGNED_INT &&
              bacnet_decode_unsigned(out + i + t, n - i - t, lvt, &v) >= 0 && v == 0,
              "I-Am vendor-id == 0");
    }

    /* ---- Who-Is with range INCLUDING our device -> I-Am ---- */
    uint8_t wr[8]; int m = 0;
    wr[m++] = 0x10; wr[m++] = 0x08;
    m += bacnet_encode_context_unsigned(wr + m, 0, 260000);   /* low  */
    m += bacnet_encode_context_unsigned(wr + m, 1, 260100);   /* high */
    n = bacnet_apdu_discovery(wr, m, &DEV, out, sizeof out);
    CHECK(n > 0 && is_iam_for_dev(out, n), "ranged Who-Is (incl) -> I-Am");

    /* ---- Who-Is with range EXCLUDING our device -> no reply ---- */
    m = 0;
    wr[m++] = 0x10; wr[m++] = 0x08;
    m += bacnet_encode_context_unsigned(wr + m, 0, 1);
    m += bacnet_encode_context_unsigned(wr + m, 1, 100);
    n = bacnet_apdu_discovery(wr, m, &DEV, out, sizeof out);
    CHECK(n == 0, "ranged Who-Is (excl) -> no reply");

    /* ---- not a Who-Is (a confirmed ReadProperty) -> no reply in Phase 1 ---- */
    uint8_t rp[] = { 0x00, 0x05, 0x01, 0x0C };
    CHECK(bacnet_apdu_discovery(rp, sizeof rp, &DEV, out, sizeof out) == 0,
          "confirmed request -> no discovery reply");

    /* ---- standalone encode_iam ---- */
    n = bacnet_apdu_encode_iam(&DEV, out, sizeof out);
    CHECK(n > 0 && is_iam_for_dev(out, n), "encode_iam standalone");

    printf("ok  : Phase-1 discovery — Who-Is (plain/ranged) -> I-Am\n");
    printf(fails ? "\n%d FAILURE(S)\n" : "\nALL BACNET_APDU TESTS PASSED\n", fails);
    return fails ? 1 : 0;
}

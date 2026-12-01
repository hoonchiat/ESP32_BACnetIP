/*
 * test_bacnet_devmgmt.c — Phase 3 device management: DeviceCommunicationControl,
 * ReinitializeDevice, Who-Has -> I-Have, and the communication-disabled gating.
 */
#include "bacnet_objects.h"
#include "bacnet_apdu.h"
#include "bacnet_tag.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)

/* Stub real-time clock so TimeSync / Local_Time can be exercised on the host. */
static bacnet_date_t g_clk_d; static bacnet_time_t g_clk_t; static bool g_clk_set;
static void stub_clock_set(const bacnet_date_t *d, const bacnet_time_t *t, bool utc)
{ (void)utc; g_clk_d = *d; g_clk_t = *t; g_clk_set = true; }
static bool stub_clock_get(bacnet_date_t *d, bacnet_time_t *t)
{ if (!g_clk_set) return false; if (d) *d = g_clk_d; if (t) *t = g_clk_t; return true; }

static const bacnet_device_info_t DEV = {
    .device_instance = 260001, .device_name = "ESP32-BACnetIP",
    .vendor_id = 0, .max_apdu = 1476, .segmentation = BACNET_SEGMENTATION_NONE,
    .clock_set = stub_clock_set, .clock_get = stub_clock_get,
};

static int ctx_objid(uint8_t *b, uint8_t tag, uint16_t type, uint32_t inst)
{
    b[0] = (uint8_t)((tag << 4) | 0x08 | 0x04);
    uint32_t v = (((uint32_t)type & 0x3FF) << 22) | (inst & 0x3FFFFF);
    b[1] = (uint8_t)(v >> 24); b[2] = (uint8_t)(v >> 16);
    b[3] = (uint8_t)(v >> 8);  b[4] = (uint8_t)v;
    return 5;
}
static bool contains(const uint8_t *h, int hl, const uint8_t *n, int nl)
{
    for (int i = 0; i + nl <= hl; ++i) if (!memcmp(h + i, n, nl)) return true;
    return false;
}

int main(void)
{
    const bacnet_object_io_t *io = bacnet_objects_io();
    uint8_t out[256], resp[256];
    int n;

    uint8_t whois[2] = { 0x10, 8 };    /* unconfirmed Who-Is */

    /* ---- DeviceCommunicationControl: disable (indefinite) ---- */
    bacnet_runtime_t rt = {0};
    uint8_t dcc[16]; int m = 0;
    dcc[m++] = 0x00; dcc[m++] = 0x05; dcc[m++] = 1; dcc[m++] = 17;   /* confirmed DCC */
    m += bacnet_encode_context_unsigned(dcc + m, 1, 1);             /* enable-disable = disable */
    n = bacnet_apdu_process(dcc, (uint16_t)m, &DEV, io, &rt, resp, sizeof resp);
    CHECK(n == 3 && resp[0] == 0x20 && resp[2] == 17 && rt.comms_state == BACNET_COMMS_DISABLED,
          "DCC disable -> SimpleACK, comms disabled");

    /* Who-Is now suppressed (initiation disabled) */
    n = bacnet_apdu_process(whois, sizeof whois, &DEV, io, &rt, resp, sizeof resp);
    CHECK(n == 0, "comms disabled -> Who-Is suppressed");

    /* RP suppressed while disabled */
    uint8_t rp[24]; m = 0;
    rp[m++] = 0x00; rp[m++] = 0x05; rp[m++] = 2; rp[m++] = 12;
    m += ctx_objid(rp + m, 0, BACNET_OBJ_ANALOG_INPUT, 0);
    m += bacnet_encode_context_unsigned(rp + m, 1, 85);
    n = bacnet_apdu_process(rp, (uint16_t)m, &DEV, io, &rt, resp, sizeof resp);
    CHECK(n == 0, "comms disabled -> ReadProperty suppressed");

    /* ---- DCC: re-enable ---- */
    m = 0;
    dcc[m++] = 0x00; dcc[m++] = 0x05; dcc[m++] = 3; dcc[m++] = 17;
    m += bacnet_encode_context_unsigned(dcc + m, 1, 0);            /* enable */
    n = bacnet_apdu_process(dcc, (uint16_t)m, &DEV, io, &rt, resp, sizeof resp);
    CHECK(n == 3 && resp[0] == 0x20 && rt.comms_state == BACNET_COMMS_ENABLED,
          "DCC enable -> comms enabled");
    n = bacnet_apdu_process(whois, sizeof whois, &DEV, io, &rt, resp, sizeof resp);
    CHECK(n > 0 && resp[0] == 0x10 && resp[1] == 0x00, "Who-Is answered again after enable");

    /* ---- ReinitializeDevice: coldstart ---- */
    rt.reinit_request = false;
    uint8_t rd[12]; m = 0;
    rd[m++] = 0x00; rd[m++] = 0x05; rd[m++] = 4; rd[m++] = 20;
    m += bacnet_encode_context_unsigned(rd + m, 0, 0);            /* coldstart */
    n = bacnet_apdu_process(rd, (uint16_t)m, &DEV, io, &rt, resp, sizeof resp);
    CHECK(n == 3 && resp[0] == 0x20 && resp[2] == 20 && rt.reinit_request,
          "ReinitializeDevice coldstart -> SimpleACK + reinit flag");

    /* unsupported reinit state -> Error */
    rt.reinit_request = false;
    m = 0;
    rd[m++] = 0x00; rd[m++] = 0x05; rd[m++] = 5; rd[m++] = 20;
    m += bacnet_encode_context_unsigned(rd + m, 0, 6);            /* abort-restore (unsupported) */
    n = bacnet_apdu_process(rd, (uint16_t)m, &DEV, io, &rt, resp, sizeof resp);
    CHECK(n > 0 && resp[0] == 0x50 && !rt.reinit_request, "ReinitializeDevice bad state -> Error");

    /* ---- Who-Has by object-id -> I-Have ---- */
    uint8_t wh[24]; m = 0;
    wh[m++] = 0x10; wh[m++] = 7;                                  /* unconfirmed Who-Has */
    m += ctx_objid(wh + m, 2, BACNET_OBJ_ANALOG_VALUE, 1);       /* [2] object-id AV-1 */
    n = bacnet_apdu_process(wh, (uint16_t)m, &DEV, io, &rt, out, sizeof out);
    CHECK(n > 0 && out[0] == 0x10 && out[1] == 1 /* I-Have */, "Who-Has(AV-1 id) -> I-Have");
    /* I-Have carries device id then AV-1 object id */
    uint16_t t; uint32_t i2;
    CHECK(out[2] == 0xC4 && bacnet_decode_object_id(out + 3, 4, &t, &i2) == 4 &&
          t == BACNET_OBJ_DEVICE && i2 == 260001, "I-Have device id");
    CHECK(out[7] == 0xC4 && bacnet_decode_object_id(out + 8, 4, &t, &i2) == 4 &&
          t == BACNET_OBJ_ANALOG_VALUE && i2 == 1, "I-Have object id = AV-1");

    /* ---- Who-Has by name -> I-Have ---- */
    m = 0;
    wh[m++] = 0x10; wh[m++] = 7;
    const char *nm = "BV-2";
    /* ctx[3] char-string; content len (1 encoding octet + chars) >= 5 needs the
     * extended length form: tag 0x3D, then a length octet. */
    wh[m++] = (uint8_t)((3 << 4) | 0x08 | 0x05);
    wh[m++] = (uint8_t)(1 + strlen(nm));
    wh[m++] = 0x00;                                                     /* encoding ANSI/UTF-8 */
    memcpy(wh + m, nm, strlen(nm)); m += (int)strlen(nm);
    n = bacnet_apdu_process(wh, (uint16_t)m, &DEV, io, &rt, out, sizeof out);
    CHECK(n > 0 && out[0] == 0x10 && out[1] == 1, "Who-Has(\"BV-2\" name) -> I-Have");
    CHECK(out[7] == 0xC4 && bacnet_decode_object_id(out + 8, 4, &t, &i2) == 4 &&
          t == BACNET_OBJ_BINARY_VALUE && i2 == 2, "I-Have resolves name BV-2");

    /* Who-Has for a non-existent name -> no reply */
    m = 0;
    wh[m++] = 0x10; wh[m++] = 7;
    const char *bad = "ZZ-9";
    wh[m++] = (uint8_t)((3 << 4) | 0x08 | 0x05);
    wh[m++] = (uint8_t)(1 + strlen(bad));
    wh[m++] = 0x00;
    memcpy(wh + m, bad, strlen(bad)); m += (int)strlen(bad);
    n = bacnet_apdu_process(wh, (uint16_t)m, &DEV, io, &rt, out, sizeof out);
    CHECK(n == 0, "Who-Has unknown name -> no I-Have");

    /* ---- TimeSync (empty probe) accepted, no reply, clock untouched ---- */
    uint8_t ts[8] = { 0x10, 6 /* timeSync */ };
    n = bacnet_apdu_process(ts, 2, &DEV, io, &rt, out, sizeof out);
    CHECK(n == 0 && !g_clk_set, "empty TimeSync accepted, no reply, no clock change");

    /* ---- TimeSync with Date+Time sets the clock (DM-TS-B) ---- */
    uint8_t ts2[16]; m = 0;
    ts2[m++] = 0x10; ts2[m++] = 6;                               /* unconfirmed TimeSync */
    ts2[m++] = 0xA4; ts2[m++] = 124; ts2[m++] = 1; ts2[m++] = 15; ts2[m++] = 0xFF; /* Date 2024-01-15 */
    ts2[m++] = 0xB4; ts2[m++] = 10; ts2[m++] = 30; ts2[m++] = 0; ts2[m++] = 0;      /* Time 10:30:00.00 */
    n = bacnet_apdu_process(ts2, (uint16_t)m, &DEV, io, &rt, out, sizeof out);
    CHECK(n == 0 && g_clk_set && g_clk_d.year == 2024 && g_clk_d.month == 1 &&
          g_clk_d.day == 15 && g_clk_t.hour == 10 && g_clk_t.minute == 30,
          "TimeSync payload sets the device clock");

    /* Local_Time now reflects the sync (Complex-ACK carrying TIME 10:30:00) */
    m = 0;
    rp[m++] = 0x00; rp[m++] = 0x05; rp[m++] = 21; rp[m++] = 12;
    m += ctx_objid(rp + m, 0, BACNET_OBJ_DEVICE, 260001);
    m += bacnet_encode_context_unsigned(rp + m, 1, 57);         /* Local_Time */
    n = bacnet_apdu_process(rp, (uint16_t)m, &DEV, io, &rt, resp, sizeof resp);
    uint8_t want_time[] = { 0x3E, 0xB4, 0x0A, 0x1E, 0x00 };      /* [3] TIME hh=10 mm=30 ss=0 */
    CHECK(n > 0 && resp[0] == 0x30 && contains(resp, n, want_time, 5),
          "RP Device Local_Time reflects the sync");

    /* ---- Protocol_Services_Supported advertises DCC/RD/Who-Has/TimeSync ---- */
    m = 0;
    rp[m++] = 0x00; rp[m++] = 0x05; rp[m++] = 9; rp[m++] = 12;
    m += ctx_objid(rp + m, 0, BACNET_OBJ_DEVICE, 260001);
    m += bacnet_encode_context_unsigned(rp + m, 1, 97);          /* protocol-services-supported */
    n = bacnet_apdu_process(rp, (uint16_t)m, &DEV, io, &rt, resp, sizeof resp);
    /* [3] opening (0x3E) then a 40-bit bitstring: tag 0x85, len 0x06,
     * unused-bits 0x00, 5 data octets. */
    uint8_t want_bs[] = { 0x3E, 0x85, 0x06, 0x00 };
    CHECK(n > 0 && resp[0] == 0x30 && contains(resp, n, want_bs, 4),
          "Protocol_Services_Supported present (40-bit bitstring)");

    printf("ok  : Phase-3 device mgmt — DCC, ReinitializeDevice, Who-Has/I-Have, TimeSync\n");
    printf(fails ? "\n%d FAILURE(S)\n" : "\nALL BACNET_DEVMGMT TESTS PASSED\n", fails);
    return fails ? 1 : 0;
}

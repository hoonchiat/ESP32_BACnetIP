/*
 * test_bacnet_objects.c — Phase 2 object server: the 37-object store plus
 * ReadProperty / ReadPropertyMultiple / WriteProperty end-to-end through
 * bacnet_apdu_process (typed Present_Value + commandable priority arrays).
 */
#include "bacnet_objects.h"
#include "bacnet_apdu.h"
#include "bacnet_tag.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)

static const bacnet_device_info_t DEV = {
    .device_instance = 260001, .device_name = "ESP32-BACnetIP",
    .vendor_id = 0, .max_apdu = 1476, .segmentation = BACNET_SEGMENTATION_NONE,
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

/* Build a ReadProperty request APDU. */
static int rp(uint8_t *b, uint8_t inv, uint16_t t, uint32_t i, uint32_t prop, int32_t aidx)
{
    int m = 0;
    b[m++] = 0x00; b[m++] = 0x05; b[m++] = inv; b[m++] = 12;
    m += ctx_objid(b + m, 0, t, i);
    m += bacnet_encode_context_unsigned(b + m, 1, prop);
    if (aidx >= 0) m += bacnet_encode_context_unsigned(b + m, 2, (uint32_t)aidx);
    return m;
}

/* Offset of the value byte inside the ReadProperty-ACK [3] wrapper, or -1. */
static int rp_val_off(const uint8_t *o, int n)
{
    for (int i = 3; i < n; ++i) if (o[i] == 0x3E) return i + 1;   /* opening [3] */
    return -1;
}

int main(void)
{
    const bacnet_object_io_t *io = bacnet_objects_io();   /* inits the store */
    uint8_t out[600];
    int n, off;

    /* ---- store level ---- */
    CHECK(io->count() == 36, "store holds 36 application objects");

    bacnet_objects_sim_set(BACNET_OBJ_ANALOG_INPUT, 0, 23.5f);
    float e;
    CHECK(bacnet_objects_effective(BACNET_OBJ_ANALOG_INPUT, 0, &e) && fabsf(e - 23.5f) < 0.01f,
          "sim_set drives AI-0 present value");

    CHECK(io->set(BACNET_OBJ_ANALOG_VALUE, 0, 21.0f) == 0, "write AV-0 (value) ok");
    CHECK(io->set(BACNET_OBJ_ANALOG_INPUT, 0, 9.0f) == 2, "write AI-0 (input) denied");
    CHECK(io->set(BACNET_OBJ_MULTISTATE_VALUE, 0, 5.0f) == 1, "MSV-0 out-of-range (states=4)");
    CHECK(io->set(BACNET_OBJ_MULTISTATE_VALUE, 0, 3.0f) == 0, "MSV-0 state 3 ok");
    CHECK(io->set(BACNET_OBJ_BINARY_VALUE, 0, 2.0f) == 1, "BV-0 out-of-range");

    /* out-of-service override of an input */
    CHECK(io->set_oos(BACNET_OBJ_ANALOG_INPUT, 1, true) == 0, "set AI-1 out-of-service");
    CHECK(io->set(BACNET_OBJ_ANALOG_INPUT, 1, 42.0f) == 0, "AI-1 writable while out-of-service");

    /* commandable output priority resolution */
    CHECK(io->set_priority(BACNET_OBJ_ANALOG_OUTPUT, 0, 50.0f, 8, false) == 0, "AO-0 write @prio 8");
    CHECK(bacnet_objects_effective(BACNET_OBJ_ANALOG_OUTPUT, 0, &e) && fabsf(e - 50.0f) < 0.01f,
          "AO-0 effective = 50 (only slot set)");
    CHECK(io->set_priority(BACNET_OBJ_ANALOG_OUTPUT, 0, 70.0f, 5, false) == 0, "AO-0 write @prio 5");
    CHECK(bacnet_objects_effective(BACNET_OBJ_ANALOG_OUTPUT, 0, &e) && fabsf(e - 70.0f) < 0.01f,
          "AO-0 effective = 70 (higher priority wins)");
    CHECK(io->set_priority(BACNET_OBJ_ANALOG_OUTPUT, 0, 0, 5, true) == 0, "AO-0 relinquish @prio 5");
    CHECK(bacnet_objects_effective(BACNET_OBJ_ANALOG_OUTPUT, 0, &e) && fabsf(e - 50.0f) < 0.01f,
          "AO-0 effective back to 50");

    /* ---- ReadProperty ---- */
    n = rp(out, 1, BACNET_OBJ_ANALOG_INPUT, 0, 85, -1);
    uint8_t resp[600];
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, sizeof resp);
    off = rp_val_off(resp, n);
    CHECK(n > 0 && resp[0] == 0x30 && resp[2] == 12 && off > 0 && resp[off] == 0x44, "RP AI-0 PV -> REAL");
    float rv; bacnet_decode_real(resp + off + 1, 4, &rv);
    CHECK(fabsf(rv - 23.5f) < 0.01f, "RP AI-0 PV == 23.5");

    /* Protocol_Revision == 23 */
    n = rp(out, 2, BACNET_OBJ_DEVICE, 260001, 139, -1);
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, sizeof resp);
    uint8_t want_rev[] = { 0x3E, 0x21, 0x17, 0x3F };
    CHECK(n > 0 && resp[0] == 0x30 && contains(resp, n, want_rev, 4), "RP Device Protocol_Revision == 23");

    /* Object_List count == 37 (device + 36) */
    n = rp(out, 3, BACNET_OBJ_DEVICE, 260001, 76, 0);
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, sizeof resp);
    uint8_t want_cnt[] = { 0x3E, 0x21, 0x25, 0x3F };   /* unsigned 37 = 0x25 */
    CHECK(n > 0 && contains(resp, n, want_cnt, 4), "Object_List count == 37");

    /* RP of a binary PV -> ENUMERATED */
    io->set(BACNET_OBJ_BINARY_VALUE, 1, 1.0f);
    n = rp(out, 4, BACNET_OBJ_BINARY_VALUE, 1, 85, -1);
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, sizeof resp);
    off = rp_val_off(resp, n);
    CHECK(off > 0 && resp[off] == 0x91 && resp[off + 1] == 0x01, "RP BV-1 PV -> ENUM active(1)");

    /* RP unknown object -> Error */
    n = rp(out, 5, BACNET_OBJ_ANALOG_INPUT, 99, 85, -1);
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, sizeof resp);
    CHECK(n > 0 && resp[0] == 0x50, "RP unknown object -> Error");

    /* Device_Address_Binding (required) present -> Complex-ACK (empty list) */
    n = rp(out, 16, BACNET_OBJ_DEVICE, 260001, 30, -1);
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, sizeof resp);
    CHECK(n > 0 && resp[0] == 0x30, "RP Device_Address_Binding present (empty list)");

    /* Polarity is a BI/BO property only: BV must NOT expose it */
    n = rp(out, 17, BACNET_OBJ_BINARY_VALUE, 0, 84, -1);
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, sizeof resp);
    CHECK(n > 0 && resp[0] == 0x50, "RP BV-0 Polarity -> Error (not a BV property)");
    n = rp(out, 18, BACNET_OBJ_BINARY_INPUT, 0, 84, -1);
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, sizeof resp);
    CHECK(n > 0 && resp[0] == 0x30, "RP BI-0 Polarity present");

    /* ---- WriteProperty (value) ---- */
    uint8_t wp[48]; int m = 0;
    wp[m++] = 0x00; wp[m++] = 0x05; wp[m++] = 6; wp[m++] = 15;
    m += ctx_objid(wp + m, 0, BACNET_OBJ_ANALOG_VALUE, 2);
    m += bacnet_encode_context_unsigned(wp + m, 1, 85);
    wp[m++] = 0x3E; m += bacnet_encode_real(wp + m, 21.5f); wp[m++] = 0x3F;
    n = bacnet_apdu_process(wp, (uint16_t)m, &DEV, io, NULL, resp, sizeof resp);
    CHECK(n == 3 && resp[0] == 0x20 && resp[2] == 15, "WP AV-2 -> SimpleACK");
    CHECK(bacnet_objects_effective(BACNET_OBJ_ANALOG_VALUE, 2, &e) && fabsf(e - 21.5f) < 0.01f,
          "WP AV-2 applied 21.5");

    /* ---- WriteProperty (commandable output @prio) ---- */
    m = 0;
    wp[m++] = 0x00; wp[m++] = 0x05; wp[m++] = 7; wp[m++] = 15;
    m += ctx_objid(wp + m, 0, BACNET_OBJ_ANALOG_OUTPUT, 1);
    m += bacnet_encode_context_unsigned(wp + m, 1, 85);
    wp[m++] = 0x3E; m += bacnet_encode_real(wp + m, 55.0f); wp[m++] = 0x3F;
    m += bacnet_encode_context_unsigned(wp + m, 4, 10);          /* priority 10 */
    n = bacnet_apdu_process(wp, (uint16_t)m, &DEV, io, NULL, resp, sizeof resp);
    CHECK(n == 3 && resp[0] == 0x20, "WP AO-1 @prio10 -> SimpleACK");
    CHECK(bacnet_objects_effective(BACNET_OBJ_ANALOG_OUTPUT, 1, &e) && fabsf(e - 55.0f) < 0.01f,
          "AO-1 effective = 55");
    /* RP Priority_Array index 10 -> REAL 55 */
    n = rp(out, 8, BACNET_OBJ_ANALOG_OUTPUT, 1, 87, 10);
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, sizeof resp);
    off = rp_val_off(resp, n);
    CHECK(off > 0 && resp[off] == 0x44, "RP AO-1 Priority_Array[10] -> REAL");
    bacnet_decode_real(resp + off + 1, 4, &rv);
    CHECK(fabsf(rv - 55.0f) < 0.01f, "Priority_Array[10] == 55");

    /* ---- WriteProperty NULL relinquish ---- */
    m = 0;
    wp[m++] = 0x00; wp[m++] = 0x05; wp[m++] = 9; wp[m++] = 15;
    m += ctx_objid(wp + m, 0, BACNET_OBJ_ANALOG_OUTPUT, 1);
    m += bacnet_encode_context_unsigned(wp + m, 1, 85);
    wp[m++] = 0x3E; wp[m++] = 0x00 /* NULL */; wp[m++] = 0x3F;
    m += bacnet_encode_context_unsigned(wp + m, 4, 10);
    n = bacnet_apdu_process(wp, (uint16_t)m, &DEV, io, NULL, resp, sizeof resp);
    CHECK(n == 3 && resp[0] == 0x20, "WP AO-1 NULL@prio10 -> SimpleACK (relinquish)");
    CHECK(bacnet_objects_effective(BACNET_OBJ_ANALOG_OUTPUT, 1, &e) && fabsf(e - 0.0f) < 0.01f,
          "AO-1 effective back to relinquish-default 0");

    /* ---- WriteProperty to a read-only input -> denied ---- */
    m = 0;
    wp[m++] = 0x00; wp[m++] = 0x05; wp[m++] = 10; wp[m++] = 15;
    m += ctx_objid(wp + m, 0, BACNET_OBJ_BINARY_INPUT, 0);
    m += bacnet_encode_context_unsigned(wp + m, 1, 85);
    wp[m++] = 0x3E; m += bacnet_encode_enumerated(wp + m, 1); wp[m++] = 0x3F;
    n = bacnet_apdu_process(wp, (uint16_t)m, &DEV, io, NULL, resp, sizeof resp);
    CHECK(n > 0 && resp[0] == 0x50, "WP BI-0 (read-only) -> Error");

    /* ---- moderate conformance fixes ---- */

    /* priority 6 is reserved -> write rejected */
    m = 0;
    wp[m++] = 0x00; wp[m++] = 0x05; wp[m++] = 30; wp[m++] = 15;
    m += ctx_objid(wp + m, 0, BACNET_OBJ_ANALOG_OUTPUT, 0);
    m += bacnet_encode_context_unsigned(wp + m, 1, 85);
    wp[m++] = 0x3E; m += bacnet_encode_real(wp + m, 10.0f); wp[m++] = 0x3F;
    m += bacnet_encode_context_unsigned(wp + m, 4, 6);          /* reserved priority */
    n = bacnet_apdu_process(wp, (uint16_t)m, &DEV, io, NULL, resp, sizeof resp);
    CHECK(n > 0 && resp[0] == 0x50, "WP AO-0 @prio6 -> Error (reserved priority)");

    /* oversized response with no segmentation -> Abort, with the SRV bit set */
    n = rp(out, 31, BACNET_OBJ_DEVICE, 260001, 76, -1);         /* Object_List, whole */
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, 20 /* tiny APDU cap */);
    CHECK(n == 3 && resp[0] == 0x71 && resp[2] == 4,
          "oversized RP -> Abort(seg-not-supported), SRV bit set");

    /* array index on a scalar property -> Error property-is-not-an-array (50) */
    n = rp(out, 32, BACNET_OBJ_ANALOG_INPUT, 0, 85, 1);
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, sizeof resp);
    uint8_t want_na[] = { 0x91, 0x32 };                         /* enumerated 50 */
    CHECK(n > 0 && resp[0] == 0x50 && contains(resp, n, want_na, 2),
          "RP scalar w/ array index -> Error 50 (not-an-array)");

    /* write to an unknown property -> unknown-property (32), not write-denied */
    m = 0;
    wp[m++] = 0x00; wp[m++] = 0x05; wp[m++] = 33; wp[m++] = 15;
    m += ctx_objid(wp + m, 0, BACNET_OBJ_ANALOG_VALUE, 0);
    m += bacnet_encode_context_unsigned(wp + m, 1, 999);
    wp[m++] = 0x3E; m += bacnet_encode_real(wp + m, 1.0f); wp[m++] = 0x3F;
    n = bacnet_apdu_process(wp, (uint16_t)m, &DEV, io, NULL, resp, sizeof resp);
    uint8_t want_unk[] = { 0x91, 0x20 };                        /* enumerated 32 */
    CHECK(n > 0 && resp[0] == 0x50 && contains(resp, n, want_unk, 2),
          "WP unknown property -> unknown-property");

    /* write to a known read-only property -> write-access-denied (40) */
    m = 0;
    wp[m++] = 0x00; wp[m++] = 0x05; wp[m++] = 34; wp[m++] = 15;
    m += ctx_objid(wp + m, 0, BACNET_OBJ_ANALOG_VALUE, 0);
    m += bacnet_encode_context_unsigned(wp + m, 1, 77);         /* Object_Name (read-only) */
    wp[m++] = 0x3E; m += bacnet_encode_character_string(wp + m, 16, "X"); wp[m++] = 0x3F;
    n = bacnet_apdu_process(wp, (uint16_t)m, &DEV, io, NULL, resp, sizeof resp);
    uint8_t want_den[] = { 0x91, 0x28 };                        /* enumerated 40 */
    CHECK(n > 0 && resp[0] == 0x50 && contains(resp, n, want_den, 2),
          "WP known read-only property -> write-access-denied");

    /* Status_Flags of an out-of-service point: OOS bit set, overridden clear */
    n = rp(out, 35, BACNET_OBJ_ANALOG_INPUT, 1, 111, -1);       /* AI-1 is OOS (set above) */
    n = bacnet_apdu_process(out, (uint16_t)n, &DEV, io, NULL, resp, sizeof resp);
    off = rp_val_off(resp, n);
    CHECK(off > 0 && resp[off] == 0x82 && resp[off + 1] == 0x04 && resp[off + 2] == 0x10,
          "AI-1 Status_Flags: out-of-service set (0x10), overridden clear");

    /* ---- ReadPropertyMultiple (Device Protocol_Revision) ---- */
    uint8_t rpm[32]; m = 0;
    rpm[m++] = 0x00; rpm[m++] = 0x05; rpm[m++] = 11; rpm[m++] = 14;
    m += ctx_objid(rpm + m, 0, BACNET_OBJ_DEVICE, 260001);
    rpm[m++] = 0x1E;                                   /* [1] opening */
    m += bacnet_encode_context_unsigned(rpm + m, 0, 139);
    rpm[m++] = 0x1F;                                   /* [1] closing */
    n = bacnet_apdu_process(rpm, (uint16_t)m, &DEV, io, NULL, resp, sizeof resp);
    uint8_t want_rpm[] = { 0x4E, 0x21, 0x17, 0x4F };   /* [4] value wrapper, Unsigned 23 */
    CHECK(n > 0 && resp[0] == 0x30 && resp[2] == 14 && contains(resp, n, want_rpm, 4),
          "RPM Device Protocol_Revision -> 23");

    /* ---- RPM 'all' expands AO-2 to its property set ---- */
    m = 0;
    rpm[m++] = 0x00; rpm[m++] = 0x05; rpm[m++] = 12; rpm[m++] = 14;
    m += ctx_objid(rpm + m, 0, BACNET_OBJ_ANALOG_OUTPUT, 2);
    rpm[m++] = 0x1E;
    m += bacnet_encode_context_unsigned(rpm + m, 0, 8 /* ALL */);
    rpm[m++] = 0x1F;
    n = bacnet_apdu_process(rpm, (uint16_t)m, &DEV, io, NULL, resp, sizeof resp);
    /* expect the priority-array property id (87) to appear as a [2] result tag */
    uint8_t want_pa[] = { 0x29, 0x57 };   /* ctx[2] unsigned 87 */
    CHECK(n > 0 && resp[2] == 14 && contains(resp, n, want_pa, 2), "RPM ALL includes Priority_Array");

    printf("ok  : Phase-2 object server — store + RP/RPM/WP, typed PV, priority arrays\n");
    printf(fails ? "\n%d FAILURE(S)\n" : "\nALL BACNET_OBJECTS TESTS PASSED\n", fails);
    return fails ? 1 : 0;
}

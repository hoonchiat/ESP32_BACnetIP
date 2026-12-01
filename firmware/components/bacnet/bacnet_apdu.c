/*
 * bacnet_apdu.c — application layer (Phase 1: Who-Is / I-Am). See header.
 */
#include "bacnet_apdu.h"
#include "bacnet_tag.h"
#include <string.h>

int bacnet_apdu_encode_iam(const bacnet_device_info_t *dev,
                           uint8_t *out, uint16_t out_cap)
{
    if (!dev || !out || out_cap < 2) return -1;
    int n = 0;
    out[n++] = (uint8_t)(BACNET_PDU_UNCONFIRMED_REQUEST << 4);  /* 0x10 */
    out[n++] = BACNET_UNCONF_I_AM;                               /* 0x00 */
    /* I-Am: object-id (device), max-apdu, segmentation, vendor-id (all app-tagged) */
    n += bacnet_encode_object_id(out + n, BACNET_OBJ_DEVICE, dev->device_instance);
    n += bacnet_encode_unsigned(out + n, dev->max_apdu);
    n += bacnet_encode_enumerated(out + n, dev->segmentation);
    n += bacnet_encode_unsigned(out + n, dev->vendor_id);
    if (n > out_cap) return -1;
    return n;
}

int bacnet_apdu_discovery(const uint8_t *apdu, uint16_t len,
                          const bacnet_device_info_t *dev,
                          uint8_t *out, uint16_t out_cap)
{
    if (!apdu || !dev || len < 2) return 0;
    if ((apdu[0] >> 4) != BACNET_PDU_UNCONFIRMED_REQUEST) return 0;
    if (apdu[1] != BACNET_UNCONF_WHO_IS) return 0;

    /* Optional device-instance range: context [0] low, context [1] high. */
    bool have_range = false;
    uint32_t low = 0, high = 0;
    size_t i = 2;
    if (i < len) {
        uint8_t tag; bool ctx; uint32_t lvt;
        int t = bacnet_decode_tag(apdu + i, len - i, &tag, &ctx, &lvt);
        if (t > 0 && ctx && tag == 0) {
            int v = bacnet_decode_unsigned(apdu + i + t, len - i - t, lvt, &low);
            if (v < 0) return 0;
            i += (size_t)t + (size_t)v;
            /* high limit [1] */
            if (i < len) {
                t = bacnet_decode_tag(apdu + i, len - i, &tag, &ctx, &lvt);
                if (t > 0 && ctx && tag == 1) {
                    v = bacnet_decode_unsigned(apdu + i + t, len - i - t, lvt, &high);
                    if (v < 0) return 0;
                    have_range = true;
                }
            }
        }
    }

    if (have_range &&
        (dev->device_instance < low || dev->device_instance > high))
        return 0;   /* not selected */

    return bacnet_apdu_encode_iam(dev, out, out_cap);
}

/*
 * bacnet_apdu — BACnet application layer (ASHRAE 135, Protocol_Revision 23).
 *
 * Pure C, host-testable. PHASE 1 scope: device discovery — decode Who-Is
 * (honouring the optional device-instance range) and encode the I-Am reply.
 * The data-sharing services (ReadProperty / ReadPropertyMultiple /
 * WriteProperty) and device-management services (DCC / ReinitializeDevice) are
 * layered on in later phases over the object server, reusing bacnet_tag.
 */
#ifndef BACNET_APDU_H
#define BACNET_APDU_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* PDU types (clause 20.1.2.2), high nibble of octet 0. */
enum {
    BACNET_PDU_CONFIRMED_REQUEST   = 0,
    BACNET_PDU_UNCONFIRMED_REQUEST = 1,
    BACNET_PDU_SIMPLE_ACK          = 2,
    BACNET_PDU_COMPLEX_ACK         = 3,
    BACNET_PDU_SEGMENT_ACK         = 4,
    BACNET_PDU_ERROR               = 5,
    BACNET_PDU_REJECT              = 6,
    BACNET_PDU_ABORT               = 7,
};

/* Unconfirmed service choices (clause 21). */
enum {
    BACNET_UNCONF_I_AM    = 0,
    BACNET_UNCONF_I_HAVE  = 1,
    BACNET_UNCONF_WHO_HAS = 7,
    BACNET_UNCONF_WHO_IS  = 8,
};

/* Segmentation-supported enumeration (device object / I-Am). */
enum {
    BACNET_SEGMENTATION_BOTH     = 0,
    BACNET_SEGMENTATION_TRANSMIT = 1,
    BACNET_SEGMENTATION_RECEIVE  = 2,
    BACNET_SEGMENTATION_NONE     = 3,
};

#define BACNET_OBJ_DEVICE 8

/* Device identity used across services. */
typedef struct {
    uint32_t    device_instance;   /* 0 .. 4194302 */
    const char *device_name;
    uint16_t    vendor_id;
    uint16_t    max_apdu;          /* Max_APDU_Length_Accepted, e.g. 1476 */
    uint8_t     segmentation;      /* BACNET_SEGMENTATION_* (NONE for this device) */
} bacnet_device_info_t;

/* If `apdu` is a Who-Is whose (optional) instance range includes our device,
 * encode an I-Am into `out` and return its length (>0). Returns 0 when the APDU
 * is not a Who-Is, or is a Who-Is that does not select this device. */
int bacnet_apdu_discovery(const uint8_t *apdu, uint16_t len,
                          const bacnet_device_info_t *dev,
                          uint8_t *out, uint16_t out_cap);

/* Encode an unsolicited I-Am (e.g. broadcast at power-up). Returns length. */
int bacnet_apdu_encode_iam(const bacnet_device_info_t *dev,
                           uint8_t *out, uint16_t out_cap);

#ifdef __cplusplus
}
#endif

#endif /* BACNET_APDU_H */

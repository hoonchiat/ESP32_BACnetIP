/*
 * bacnet_ip — ESP32 glue: Wi-Fi station + BACnet/IP UDP transport.
 *
 * Brings up Wi-Fi (station), opens the BACnet/IP UDP socket, and runs the
 * receive task that routes datagrams through the pure codec stack
 * (bacnet_bvlc -> bacnet_npdu -> bacnet_apdu) and sends replies. PHASE 1 answers
 * Who-Is with I-Am (the device becomes discoverable) and broadcasts an I-Am at
 * start-up. Later phases plug the object server into the APDU dispatch.
 *
 * ESP-only (not host-compiled); the protocol logic lives in the pure components.
 */
#ifndef BACNET_IP_H
#define BACNET_IP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t    device_instance;   /* BACnet Device object instance */
    const char *device_name;
    uint16_t    vendor_id;
    uint16_t    udp_port;          /* BACnet/IP port, default 47808 */
    const char *wifi_ssid;
    const char *wifi_password;
} bacnet_ip_config_t;

/* Start Wi-Fi + the BACnet/IP receive task. Returns 0 on success. */
int bacnet_ip_start(const bacnet_ip_config_t *cfg);

#ifdef __cplusplus
}
#endif

#endif /* BACNET_IP_H */

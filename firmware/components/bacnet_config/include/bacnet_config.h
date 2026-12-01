/*
 * bacnet_config — persisted device configuration (NVS) with menuconfig defaults.
 *
 * The device's identity and network settings live in the NVS namespace "bacnet";
 * on first boot (no stored keys) the Kconfig (menuconfig) values are used and
 * written back, so they are visible and editable thereafter. bacnet_config_load()
 * resolves NVS -> Kconfig defaults and normalises the result;
 * bacnet_config_save() persists a changed config.
 *
 * bacnet_config_validate() is pure (no NVS / Kconfig) and host-testable: it
 * clamps out-of-range fields to the documented defaults and guarantees the
 * strings are NUL-terminated.
 */
#ifndef BACNET_CONFIG_H
#define BACNET_CONFIG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BACNET_CFG_DEFAULT_INSTANCE 260001u   /* <= 4194302 */
#define BACNET_CFG_DEFAULT_PORT     47808     /* 0xBAC0 */
#define BACNET_CFG_DEFAULT_NAME     "ESP32-BACnetIP"
#define BACNET_CFG_INSTANCE_MAX     4194302u

typedef struct {
    uint32_t device_instance;
    uint16_t udp_port;
    uint16_t vendor_id;
    char     device_name[32];
    char     wifi_ssid[33];
    char     wifi_password[64];
} bacnet_cfg_t;

/* Clamp/normalise a config in place (pure): an out-of-range device instance or a
 * zero port is reset to its default, an empty name is filled, and every string
 * is forced NUL-terminated. */
void bacnet_config_validate(bacnet_cfg_t *c);

#ifndef BACNET_CONFIG_HOST
#include "esp_err.h"
/* Fill `c` from NVS (namespace "bacnet"), falling back to the Kconfig defaults
 * for any missing key, then validate. Initialises NVS if needed. */
esp_err_t bacnet_config_load(bacnet_cfg_t *c);
/* Persist `c` to NVS. */
esp_err_t bacnet_config_save(const bacnet_cfg_t *c);
#endif

#ifdef __cplusplus
}
#endif

#endif /* BACNET_CONFIG_H */

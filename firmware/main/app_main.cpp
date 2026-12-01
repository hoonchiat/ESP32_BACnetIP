/*
 * app_main.cpp — ESP32_BACnetIP entry point.
 *
 * Loads the persisted configuration (NVS, falling back to menuconfig defaults
 * on first boot), then brings up Wi-Fi + the BACnet/IP server.
 */
#include "bacnet_config.h"
#include "bacnet_ip.h"
#include "esp_log.h"

static const char *TAG = "app";

/* Static storage: bacnet_ip keeps pointers into these strings for the life of
 * the device, so the config must outlive app_main(). */
static bacnet_cfg_t s_cfg;

extern "C" void app_main(void)
{
    bacnet_config_load(&s_cfg);

    ESP_LOGI(TAG, "ESP32_BACnetIP — device %u, port %u, name \"%s\", ssid \"%s\"",
             (unsigned)s_cfg.device_instance, (unsigned)s_cfg.udp_port,
             s_cfg.device_name, s_cfg.wifi_ssid);

    bacnet_ip_config_t ip = {};
    ip.device_instance = s_cfg.device_instance;
    ip.device_name     = s_cfg.device_name;
    ip.vendor_id       = s_cfg.vendor_id;
    ip.udp_port        = s_cfg.udp_port;
    ip.wifi_ssid       = s_cfg.wifi_ssid;
    ip.wifi_password   = s_cfg.wifi_password;

    if (bacnet_ip_start(&ip) != 0) {
        ESP_LOGE(TAG, "BACnet/IP start failed");
    }
}

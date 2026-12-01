/*
 * app_main.cpp — ESP32_BACnetIP entry point.
 *
 * Phase 1: bring up Wi-Fi + the BACnet/IP transport so the device is
 * discoverable (answers Who-Is with I-Am). Configuration comes from
 * menuconfig (Kconfig.projbuild); later phases load it from NVS.
 */
#include "bacnet_ip.h"
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "app";

extern "C" void app_main(void)
{
    bacnet_ip_config_t cfg = {};
    cfg.device_instance = CONFIG_BACNET_DEVICE_INSTANCE;
    cfg.device_name     = CONFIG_BACNET_DEVICE_NAME;
    cfg.vendor_id       = CONFIG_BACNET_VENDOR_ID;
    cfg.udp_port        = CONFIG_BACNET_UDP_PORT;
    cfg.wifi_ssid       = CONFIG_BACNET_WIFI_SSID;
    cfg.wifi_password   = CONFIG_BACNET_WIFI_PASSWORD;

    ESP_LOGI(TAG, "ESP32_BACnetIP — BACnet/IP server (device %d)",
             (int)cfg.device_instance);

    if (bacnet_ip_start(&cfg) != 0) {
        ESP_LOGE(TAG, "BACnet/IP start failed");
    }
}

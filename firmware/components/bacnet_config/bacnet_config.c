/*
 * bacnet_config.c — persisted config. The validate() logic is pure and host-
 * tested; the NVS load/save are ESP-only (compiled out when BACNET_CONFIG_HOST).
 */
#include "bacnet_config.h"
#include <string.h>

void bacnet_config_validate(bacnet_cfg_t *c)
{
    if (!c) return;
    if (c->device_instance > BACNET_CFG_INSTANCE_MAX)
        c->device_instance = BACNET_CFG_DEFAULT_INSTANCE;
    if (c->udp_port == 0)
        c->udp_port = BACNET_CFG_DEFAULT_PORT;
    c->device_name[sizeof(c->device_name) - 1]       = '\0';
    c->wifi_ssid[sizeof(c->wifi_ssid) - 1]           = '\0';
    c->wifi_password[sizeof(c->wifi_password) - 1]   = '\0';
    if (c->device_name[0] == '\0') {
        strncpy(c->device_name, BACNET_CFG_DEFAULT_NAME, sizeof(c->device_name) - 1);
        c->device_name[sizeof(c->device_name) - 1] = '\0';
    }
}

#ifndef BACNET_CONFIG_HOST
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#define NS "bacnet"

static void defaults_from_kconfig(bacnet_cfg_t *c)
{
    memset(c, 0, sizeof(*c));
    c->device_instance = (uint32_t)CONFIG_BACNET_DEVICE_INSTANCE;
    c->udp_port        = (uint16_t)CONFIG_BACNET_UDP_PORT;
    c->vendor_id       = (uint16_t)CONFIG_BACNET_VENDOR_ID;
    strncpy(c->device_name,   CONFIG_BACNET_DEVICE_NAME,   sizeof(c->device_name) - 1);
    strncpy(c->wifi_ssid,     CONFIG_BACNET_WIFI_SSID,     sizeof(c->wifi_ssid) - 1);
    strncpy(c->wifi_password, CONFIG_BACNET_WIFI_PASSWORD, sizeof(c->wifi_password) - 1);
}

static esp_err_t ensure_nvs(void)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        e = nvs_flash_init();
    }
    return e;
}

esp_err_t bacnet_config_load(bacnet_cfg_t *c)
{
    if (!c) return ESP_ERR_INVALID_ARG;
    esp_err_t e = ensure_nvs();
    if (e != ESP_OK) return e;

    defaults_from_kconfig(c);

    nvs_handle_t h;
    bool first_boot = false;
    if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
        uint32_t u32; uint16_t u16; size_t len;
        if (nvs_get_u32(h, "dev_inst", &u32) == ESP_OK) c->device_instance = u32;
        if (nvs_get_u16(h, "port", &u16)    == ESP_OK) c->udp_port = u16;
        if (nvs_get_u16(h, "vendor", &u16)  == ESP_OK) c->vendor_id = u16;
        len = sizeof(c->device_name);   nvs_get_str(h, "name", c->device_name, &len);
        len = sizeof(c->wifi_ssid);     nvs_get_str(h, "ssid", c->wifi_ssid, &len);
        len = sizeof(c->wifi_password); nvs_get_str(h, "pass", c->wifi_password, &len);
        nvs_close(h);
    } else {
        first_boot = true;               /* namespace absent -> seed it below */
    }

    bacnet_config_validate(c);

    if (first_boot) bacnet_config_save(c);   /* persist the Kconfig seed */
    return ESP_OK;
}

esp_err_t bacnet_config_save(const bacnet_cfg_t *c)
{
    if (!c) return ESP_ERR_INVALID_ARG;
    nvs_handle_t h;
    esp_err_t e = nvs_open(NS, NVS_READWRITE, &h);
    if (e != ESP_OK) return e;
    nvs_set_u32(h, "dev_inst", c->device_instance);
    nvs_set_u16(h, "port",     c->udp_port);
    nvs_set_u16(h, "vendor",   c->vendor_id);
    nvs_set_str(h, "name",     c->device_name);
    nvs_set_str(h, "ssid",     c->wifi_ssid);
    nvs_set_str(h, "pass",     c->wifi_password);
    e = nvs_commit(h);
    nvs_close(h);
    return e;
}
#endif /* BACNET_CONFIG_HOST */

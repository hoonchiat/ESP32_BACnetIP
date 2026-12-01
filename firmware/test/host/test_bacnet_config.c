/*
 * test_bacnet_config.c — the pure config normaliser (bacnet_config_validate).
 * Compiled with -DBACNET_CONFIG_HOST so the NVS/Kconfig paths are excluded.
 */
#include "bacnet_config.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)

int main(void)
{
    bacnet_cfg_t c;

    /* out-of-range device instance -> default */
    memset(&c, 0, sizeof c);
    c.device_instance = 5000000u; c.udp_port = 47808; strcpy(c.device_name, "X");
    bacnet_config_validate(&c);
    CHECK(c.device_instance == BACNET_CFG_DEFAULT_INSTANCE, "out-of-range instance -> default");

    /* zero port -> default */
    memset(&c, 0, sizeof c);
    c.device_instance = 1000; c.udp_port = 0; strcpy(c.device_name, "X");
    bacnet_config_validate(&c);
    CHECK(c.udp_port == BACNET_CFG_DEFAULT_PORT, "port 0 -> 47808");

    /* empty name -> default */
    memset(&c, 0, sizeof c);
    c.device_instance = 1000; c.udp_port = 47808;
    bacnet_config_validate(&c);
    CHECK(strcmp(c.device_name, BACNET_CFG_DEFAULT_NAME) == 0, "empty name -> default");

    /* valid values preserved (incl. the max instance and a custom port) */
    memset(&c, 0, sizeof c);
    c.device_instance = BACNET_CFG_INSTANCE_MAX; c.udp_port = 47809;
    strcpy(c.device_name, "Lab-01"); strcpy(c.wifi_ssid, "net"); strcpy(c.wifi_password, "pw");
    bacnet_config_validate(&c);
    CHECK(c.device_instance == BACNET_CFG_INSTANCE_MAX && c.udp_port == 47809 &&
          strcmp(c.device_name, "Lab-01") == 0 && strcmp(c.wifi_ssid, "net") == 0,
          "valid values preserved");

    /* unterminated strings are forced NUL-terminated */
    memset(&c, 0, sizeof c);
    c.device_instance = 1; c.udp_port = 1;
    memset(c.device_name, 'A', sizeof c.device_name);
    memset(c.wifi_ssid, 'B', sizeof c.wifi_ssid);
    memset(c.wifi_password, 'C', sizeof c.wifi_password);
    bacnet_config_validate(&c);
    CHECK(c.device_name[sizeof(c.device_name) - 1] == '\0' &&
          c.wifi_ssid[sizeof(c.wifi_ssid) - 1] == '\0' &&
          c.wifi_password[sizeof(c.wifi_password) - 1] == '\0',
          "strings forced NUL-terminated");

    printf("ok  : config normalise — instance/port/name defaults + termination\n");
    printf(fails ? "\n%d FAILURE(S)\n" : "\nALL BACNET_CONFIG TESTS PASSED\n", fails);
    return fails ? 1 : 0;
}

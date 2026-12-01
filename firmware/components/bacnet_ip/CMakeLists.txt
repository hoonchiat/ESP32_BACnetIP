# ESP32 glue: Wi-Fi station + BACnet/IP UDP transport.
idf_component_register(
    SRCS "bacnet_ip.c"
    INCLUDE_DIRS "include"
    REQUIRES bacnet
    PRIV_REQUIRES esp_wifi esp_event esp_netif nvs_flash lwip esp_timer esp_system
)

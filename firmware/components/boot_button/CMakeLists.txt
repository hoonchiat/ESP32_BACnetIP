# Onboard BOOT button -> BACnet Binary Input (state) + Analog Input (press count).
# GPIO is built into ESP-IDF (esp_driver_gpio) — no managed/third-party component.
idf_component_register(
    SRCS "boot_button.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_driver_gpio bacnet
)

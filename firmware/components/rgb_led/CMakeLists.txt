# Onboard WS2812 RGB LED driver (RMT), hooked to a BACnet Analog Output.
# RMT is built into ESP-IDF (esp_driver_rmt) — no managed/third-party component.
idf_component_register(
    SRCS "rgb_led.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_driver_rmt bacnet
)

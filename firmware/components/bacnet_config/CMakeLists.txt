# Persisted device configuration (NVS) with menuconfig defaults.
idf_component_register(
    SRCS "bacnet_config.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES nvs_flash
)

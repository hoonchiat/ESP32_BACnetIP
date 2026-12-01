# Top-level ESP-IDF project for ESP32_BACnetIP (BACnet/IP server on ESP32-C6).
#
# Build:
#   source $IDF_PATH/export.sh
#   idf.py set-target esp32c6
#   idf.py menuconfig        # Component config -> "ESP32_BACnetIP" (Wi-Fi, device id)
#   idf.py build flash monitor
cmake_minimum_required(VERSION 3.16)

set(PROJECT_VER "0.1.0")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esp32_bacnet_ip)

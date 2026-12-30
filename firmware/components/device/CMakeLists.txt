idf_component_register(SRCS "device.c" "update.c" INCLUDE_DIRS "include"
    REQUIRES aquarium aquarium_power esp_timer esp_wifi esp_event esp_netif nvs_flash
             esp_driver_gpio esp_driver_usb_serial_jtag vfs esp_psram esp_adc
             app_update esp_http_client mbedtls spi_flash
    PRIV_REQUIRES esp_http_server json)
if(AQUARIUM_LOCAL_OTA AND NOT CMAKE_BUILD_EARLY_EXPANSION)
    if(NOT EXISTS "${AQUARIUM_OTA_PUBLIC_KEY}")
        message(FATAL_ERROR "Specify AQUARIUM_OTA_PUBLIC_KEY (P-256 public DER)")
    endif()
    target_sources(${COMPONENT_LIB} PRIVATE local.c assets.c)
    target_add_binary_data(${COMPONENT_LIB} "${AQUARIUM_OTA_PUBLIC_KEY}" BINARY RENAME_TO aq_pub)
    target_add_binary_data(${COMPONENT_LIB} "local.html" TEXT RENAME_TO aq_html)
endif()

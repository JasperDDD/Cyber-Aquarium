idf_component_register(SRCS "device.c" "update.c" INCLUDE_DIRS "include"
    REQUIRES aquarium aquarium_power esp_timer esp_wifi esp_event esp_netif nvs_flash
             esp_driver_gpio esp_driver_usb_serial_jtag vfs esp_psram esp_adc
             app_update esp_http_client mbedtls spi_flash
    PRIV_REQUIRES esp_http_server esp-tls json)
if(AQUARIUM_LOCAL_OTA AND NOT CMAKE_BUILD_EARLY_EXPANSION)
    if(NOT EXISTS "${AQUARIUM_OTA_PUBLIC_KEY}")
        message(FATAL_ERROR "Specify AQUARIUM_OTA_PUBLIC_KEY (P-256 public DER)")
    endif()
    target_sources(${COMPONENT_LIB} PRIVATE local.c assets.c asset_upload.c online.c online_feed.c)
    target_add_binary_data(${COMPONENT_LIB} "${AQUARIUM_OTA_PUBLIC_KEY}" BINARY RENAME_TO aq_pub)
    idf_build_get_property(python PYTHON)
    set(AQ_HTML_GZ "${CMAKE_CURRENT_BINARY_DIR}/local.html.gz")
    add_custom_command(
        OUTPUT "${AQ_HTML_GZ}"
        COMMAND "${python}" -c "import gzip,pathlib,sys; pathlib.Path(sys.argv[2]).write_bytes(gzip.compress(pathlib.Path(sys.argv[1]).read_bytes(), compresslevel=9, mtime=0))"
                "${CMAKE_CURRENT_SOURCE_DIR}/local.html" "${AQ_HTML_GZ}"
        MAIN_DEPENDENCY "${CMAKE_CURRENT_SOURCE_DIR}/local.html"
        COMMENT "Compressing local.html (gzip -9)"
        VERBATIM
    )
    add_custom_target(aq_html_gz_gen DEPENDS "${AQ_HTML_GZ}")
    target_add_binary_data(${COMPONENT_LIB} "${AQ_HTML_GZ}" BINARY RENAME_TO aq_html_gz DEPENDS aq_html_gz_gen)
endif()

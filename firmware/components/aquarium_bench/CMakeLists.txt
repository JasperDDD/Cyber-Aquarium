idf_component_register(SRCS "bench.c" INCLUDE_DIRS "include"
    PRIV_REQUIRES aquarium_power esp_adc esp_timer esp_driver_usb_serial_jtag
                  esp_psram spi_flash esp_hw_support vfs)

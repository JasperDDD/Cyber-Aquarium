idf_component_register(SRCS "main.c" PRIV_REQUIRES device graphics esp_lcd esp_driver_i2s esp_driver_ledc)
if(AQUARIUM_D395_TEST AND NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_include_directories(${COMPONENT_LIB} PRIVATE "../../../components/aquarium_bench/include")
endif()

if(AQUARIUM_LOCAL_OTA AND NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_sources(${COMPONENT_LIB} PRIVATE "duo/reef.c" "duo/bgm_qoa.c" "reef_scan.c")
endif()

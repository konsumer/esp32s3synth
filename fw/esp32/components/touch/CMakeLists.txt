idf_component_register(SRCS "touch.c" INCLUDE_DIRS "." REQUIRES board esp_driver_i2c esp_driver_gpio nvs_flash esp_timer boardcfg)

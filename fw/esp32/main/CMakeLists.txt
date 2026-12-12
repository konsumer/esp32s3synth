# The demo: drop a component here (and the lines that use it in main.c) to leave it out.
idf_component_register(SRCS "main.c" "ui.c" "setup.c"
                       REQUIRES board lcd gfx touch es8311 es8388 audio link midi blemidi synth rgb battery sdcard devtools boardcfg nvs_flash
                                esp_driver_i2c esp_driver_gpio)

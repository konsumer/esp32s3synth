# The CH32V203's firmware, built by fw/ch32 (pio run there), is put in this one: ch32_flash and link_start use it.
set(CH32_BIN "${CMAKE_CURRENT_LIST_DIR}/../../../ch32/.pio/build/ch32v203/firmware.bin")
if(EXISTS "${CH32_BIN}")
  set(embed "${CH32_BIN}")
  set(have 1)
else()
  set(embed "")
  set(have 0)
  message(WARNING "no ${CH32_BIN}: build fw/ch32 first, or the CH32V203 can't be flashed from here")
endif()
idf_component_register(SRCS "link.c" "ch32isp.c" INCLUDE_DIRS "." "../../../common"
                       REQUIRES board esp_driver_uart esp_driver_gpio EMBED_FILES ${embed})
target_compile_definitions(${COMPONENT_LIB} PRIVATE HAVE_CH32_BIN=${have})

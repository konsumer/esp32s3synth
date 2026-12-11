#include "rgb.h"

#include "board.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"

static rmt_channel_handle_t chan;
static rmt_encoder_handle_t enc;

bool rgb_init(void) {
  rmt_tx_channel_config_t c = {
      .gpio_num = PIN_RGB_LED, .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = 10000000, .mem_block_symbols = 48, .trans_queue_depth = 2};
  if (rmt_new_tx_channel(&c, &chan) != ESP_OK) {
    return false;
  }
  // WS2812 bits at 10MHz: a 0 is 0.3us high, 0.9us low; a 1, 0.9us high, 0.3us low
  rmt_bytes_encoder_config_t e = {
      .bit0 = {.level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9},
      .bit1 = {.level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3},
      .flags.msb_first = 1};
  if (rmt_new_bytes_encoder(&e, &enc) != ESP_OK) {
    return false;
  }
  rmt_enable(chan);
  rgb_set(0, 0, 0);
  return true;
}

void rgb_set(uint8_t r, uint8_t g, uint8_t b) {
  static uint8_t grb[3];
  rmt_tx_wait_all_done(chan, 10);
  grb[0] = g;
  grb[1] = r;
  grb[2] = b;
  rmt_transmit_config_t t = {0};
  rmt_transmit(chan, enc, grb, 3, &t);
}

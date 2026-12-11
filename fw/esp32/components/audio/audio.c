#include "audio.h"

#include "board.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "audio";

typedef struct {
  audio_dev_t dev;
  i2s_chan_handle_t tx, rx;
  audio_cb_t cb;
  void* user;
} stream_t;

static stream_t streams[2];

static void task(void* arg) {
  stream_t* s = arg;
  static int16_t in[2][AUDIO_BLOCK * 2], out[2][AUDIO_BLOCK * 2];
  int16_t *i = in[s->dev], *o = out[s->dev];
  for (;;) {
    size_t n = 0;
    if (i2s_channel_read(s->rx, i, sizeof in[0], &n, 1000) != ESP_OK) {
      continue;  // (no clock: the ES8388 not started)
    }
    s->cb(s->dev, i, o, AUDIO_BLOCK, s->user);
    i2s_channel_write(s->tx, o, sizeof out[0], &n, 1000);
  }
}

bool audio_start(audio_dev_t dev, audio_cb_t cb, void* user) {
  stream_t* s = &streams[dev];
  s->dev = dev;
  s->cb = cb;
  s->user = user;
  bool host = dev == AUDIO_HOST;
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(host ? I2S_NUM_1 : I2S_NUM_0, host ? I2S_ROLE_SLAVE : I2S_ROLE_MASTER);
  cc.dma_desc_num = 4;
  cc.dma_frame_num = AUDIO_BLOCK;
  cc.auto_clear = true;
  if (i2s_new_channel(&cc, &s->tx, &s->rx) != ESP_OK) {
    return false;
  }
  i2s_std_config_t sc = {
      .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_RATE),  // (MCLK 256fs: the ES8311's)
      .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
      .gpio_cfg = {
          .mclk = host ? I2S_GPIO_UNUSED : PIN_ES8311_MCLK,
          .bclk = host ? PIN_ES8388_BCK : PIN_ES8311_BCK,
          .ws = host ? PIN_ES8388_LRCK : PIN_ES8311_LRCK,
          .dout = host ? PIN_ES8388_DOUT : PIN_ES8311_DOUT,
          .din = host ? PIN_ES8388_DIN : PIN_ES8311_DIN,
      },
  };
  if (host) {
    sc.slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT;  // (the ES8388's BCK is 64fs)
  }
  if (i2s_channel_init_std_mode(s->tx, &sc) != ESP_OK || i2s_channel_init_std_mode(s->rx, &sc) != ESP_OK ||
      i2s_channel_enable(s->tx) != ESP_OK || i2s_channel_enable(s->rx) != ESP_OK) {
    ESP_LOGE(TAG, "%s: I2S didn't start", host ? "host" : "onboard");
    return false;
  }
  xTaskCreatePinnedToCore(task, host ? "audio_host" : "audio_onboard", 4096, s, 20, NULL, 1);
  return true;
}

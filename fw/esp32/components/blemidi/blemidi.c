#include "blemidi.h"

#include "sdkconfig.h"

#if CONFIG_BT_NIMBLE_ENABLED

#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "packet.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define NAME_MAX_LEN 29  // (what fits in a scan response)
#define PACKET_MAX 512   // (the most an attribute can be)
#define IN_SIZE 1024     // MIDI bytes waiting to be read
#define INTERVAL 12      // 15ms, in 1.25ms: the shortest Apple's devices allow
#define TIMEOUT 200      // 2s, in 10ms: the link's lost after that long without a word
#define ADV_MIN 160      // 100ms, in 0.625ms
#define ADV_MAX 240      // 150ms

static const char* TAG = "blemidi";

// the BLE-MIDI service, 03B80E5A-EDE8-4B33-A751-6CE34EC4C700, and its one characteristic,
// 7772E5DB-3868-4112-A1A9-F2669D106BF3 (low byte first)
static const ble_uuid128_t SERVICE = BLE_UUID128_INIT(0x00, 0xC7, 0xC4, 0x4E, 0xE3, 0x6C, 0x51, 0xA7, 0x33, 0x4B, 0xE8, 0xED, 0x5A, 0x0E, 0xB8, 0x03);
static const ble_uuid128_t MIDI_IO = BLE_UUID128_INIT(0xF3, 0x6B, 0x10, 0x9D, 0x66, 0xF2, 0xA9, 0xA1, 0x12, 0x41, 0x68, 0x38, 0xDB, 0xE5, 0x72, 0x77);

static StreamBufferHandle_t in;
static uint16_t io_handle;
static volatile uint16_t conn = BLE_HS_CONN_HANDLE_NONE;
static volatile bool listening;  // (it asked for notifications)
static uint8_t addr_type;

void ble_store_config_init(void);  // (NimBLE's, in no header: pairings kept in nvs)

static int on_io(uint16_t c, uint16_t handle, struct ble_gatt_access_ctxt* x, void* arg) {
  static uint8_t p[PACKET_MAX], midi[PACKET_MAX];  // (only NimBLE's task comes here)
  if (x->op != BLE_GATT_ACCESS_OP_WRITE_CHR) {
    return 0;  // (a read: always empty)
  }
  uint16_t n;
  if (ble_hs_mbuf_to_flat(x->om, p, sizeof p, &n)) {
    return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
  }
  int len = ble_packet_decode(p, n, midi);
  if (len && xStreamBufferSpacesAvailable(in) >= len) {  // (no room: the whole packet's dropped, not part of a message)
    xStreamBufferSend(in, midi, len, 0);
  }
  return 0;
}

static const struct ble_gatt_svc_def SERVICES[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &SERVICE.u,
     .characteristics = (struct ble_gatt_chr_def[]){
         {.uuid = &MIDI_IO.u, .access_cb = on_io, .val_handle = &io_handle, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_NOTIFY},
         {0}}},
    {0}};

static void advertise(void);

static int on_gap(struct ble_gap_event* e, void* arg) {
  struct ble_gap_conn_desc d;
  switch (e->type) {
    case BLE_GAP_EVENT_CONNECT:
      if (e->connect.status) {
        advertise();
        break;
      }
      listening = false;
      conn = e->connect.conn_handle;
      ESP_LOGI(TAG, "connected");
      break;
    case BLE_GAP_EVENT_DISCONNECT:
      listening = false;
      conn = BLE_HS_CONN_HANDLE_NONE;
      ESP_LOGI(TAG, "disconnected (%d)", e->disconnect.reason);
      advertise();
      break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
      advertise();
      break;
    case BLE_GAP_EVENT_SUBSCRIBE:
      if (e->subscribe.attr_handle == io_handle) {
        listening = e->subscribe.cur_notify;
        if (listening) {  // (set up, so now: a short interval, for playing)
          struct ble_gap_upd_params u = {.itvl_min = INTERVAL, .itvl_max = INTERVAL, .supervision_timeout = TIMEOUT};
          ble_gap_update_params(e->subscribe.conn_handle, &u);
        }
      }
      break;
    case BLE_GAP_EVENT_CONN_UPDATE:
      if (!ble_gap_conn_find(e->conn_update.conn_handle, &d)) {
        ESP_LOGI(TAG, "interval %d.%02dms", d.conn_itvl * 125 / 100, d.conn_itvl * 125 % 100);
      }
      break;
    case BLE_GAP_EVENT_REPEAT_PAIRING:  // (the other side forgot us: pair again)
      if (!ble_gap_conn_find(e->repeat_pairing.conn_handle, &d)) {
        ble_store_util_delete_peer(&d.peer_id_addr);
      }
      return BLE_GAP_REPEAT_PAIRING_RETRY;
  }
  return 0;
}

// the service in the advertisement (apps look for it), the name in the scan response (there's no room for both)
static void advertise(void) {
  const char* name = ble_svc_gap_device_name();
  struct ble_hs_adv_fields a = {.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP, .uuids128 = &SERVICE, .num_uuids128 = 1, .uuids128_is_complete = 1};
  struct ble_hs_adv_fields r = {.name = (const uint8_t*)name, .name_len = strlen(name), .name_is_complete = 1};
  struct ble_gap_adv_params p = {.conn_mode = BLE_GAP_CONN_MODE_UND, .disc_mode = BLE_GAP_DISC_MODE_GEN, .itvl_min = ADV_MIN, .itvl_max = ADV_MAX};
  int e = ble_gap_adv_set_fields(&a);
  e = e ? e : ble_gap_adv_rsp_set_fields(&r);
  e = e ? e : ble_gap_adv_start(addr_type, NULL, BLE_HS_FOREVER, &p, on_gap, NULL);
  if (e) {
    ESP_LOGE(TAG, "can't advertise (%d)", e);
  }
}

static void on_sync(void) {
  if (ble_hs_util_ensure_addr(0) || ble_hs_id_infer_auto(0, &addr_type)) {
    ESP_LOGE(TAG, "no address");
    return;
  }
  advertise();
}

static void host_task(void* arg) {
  nimble_port_run();
  nimble_port_freertos_deinit();
}

bool blemidi_start(const char* name) {
  if (in) {
    return true;
  }
  char s[NAME_MAX_LEN + 1];
  int n = strnlen(name, NAME_MAX_LEN + 1);
  if (n > NAME_MAX_LEN) {
    for (n = NAME_MAX_LEN; n && (name[n] & 0xC0) == 0x80; n--) {  // (not through the middle of a UTF-8 character)
    }
  }
  memcpy(s, name, n);
  s[n] = 0;

  StreamBufferHandle_t b = xStreamBufferCreate(IN_SIZE, 1);
  if (!b) {
    return false;
  }
  esp_err_t e = nimble_port_init();
  if (e != ESP_OK) {
    ESP_LOGE(TAG, "no Bluetooth: %s", esp_err_to_name(e));
    vStreamBufferDelete(b);
    return false;
  }
  in = b;
  ble_hs_cfg.sync_cb = on_sync;
  ble_hs_cfg.store_status_cb = ble_store_util_status_rr;  // (no room for another pairing: the oldest goes)
  ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;             // (pairing isn't needed, but Windows wants it: no PIN)
  ble_hs_cfg.sm_bonding = 1;
  ble_hs_cfg.sm_sc = 1;
  ble_hs_cfg.sm_our_key_dist = ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_svc_gap_init();
  ble_svc_gatt_init();
  if (ble_gatts_count_cfg(SERVICES) || ble_gatts_add_svcs(SERVICES) || ble_svc_gap_device_name_set(s)) {
    ESP_LOGE(TAG, "can't set up the service");
    nimble_port_deinit();
    in = NULL;
    vStreamBufferDelete(b);
    return false;
  }
  ble_store_config_init();
  nimble_port_freertos_init(host_task);
  return true;
}

bool blemidi_connected(void) {
  return conn != BLE_HS_CONN_HANDLE_NONE;
}

int blemidi_read(uint8_t* out, int n) {
  return in ? xStreamBufferReceive(in, out, n, 0) : 0;
}

void blemidi_send(const uint8_t* msg, int n) {
  uint16_t c = conn;
  if (c == BLE_HS_CONN_HANDLE_NONE || !listening || n < 1 || n > 3) {
    return;
  }
  uint8_t p[5];
  int len = ble_packet_encode((uint32_t)(esp_timer_get_time() / 1000), msg, n, p);
  struct os_mbuf* m = ble_hs_mbuf_from_flat(p, len);
  if (m) {
    ble_gatts_notify_custom(c, io_handle, m);  // (it frees m, sent or not)
  }
}

#else

bool blemidi_start(const char* name) {
  return false;
}

bool blemidi_connected(void) {
  return false;
}

int blemidi_read(uint8_t* out, int n) {
  return 0;
}

void blemidi_send(const uint8_t* msg, int n) {
}

#endif

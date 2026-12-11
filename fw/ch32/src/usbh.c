// The USB host port (USBFS on PB6/PB7): one device, no hubs. When one's plugged in it's reset, given an address and
// configured; if it has a USB-MIDI streaming interface (audio class, subclass 3) its bulk IN endpoint is polled and
// its MIDI bytes queued for the ESP32, and MIDI from the ESP32 goes to its bulk OUT one, as USB-MIDI event packets.
// Everything runs from the main loop (usbh_task), polled: a transfer waits at most a few ms.
//
// The registers are WCH's (ch32v20x.h, ch32v20x_usb.h); how a transfer goes follows their reference manual's USBFS
// host chapter. Not checked on hardware yet. USB disks (mass storage) aren't done: a firmware can add them here.
#include <string.h>

#include "board.h"
#include "ch32v20x_usb.h"
#include "debug.h"

#define ADDR 1
#define TIMEOUT_US 3000

typedef enum { U_DETACHED,
               U_READY,
               U_OTHER } state_t;

static __attribute__((aligned(4))) uint8_t rxbuf[64], txbuf[64];
static state_t state;
static bool low_speed;
static uint8_t ep0_size = 8, ep_in, ep_out, in_size = 64, out_size = 64, tog_in, tog_out;
static uint32_t next_poll;

#define N 256  // MIDI bytes waiting to go out (a power of 2)
static uint8_t ring[N];
static volatile uint16_t head, tail;

int usbh_midi_out(const uint8_t* b, int n) {
  int k = 0;
  if (state != U_READY) {
    return n;  // (nothing to send to: dropped)
  }
  while (k < n && (uint16_t)(head - tail) < N) {
    ring[head % N] = b[k++];
    head++;
  }
  return k;
}

int usbh_room(void) {
  return N - (uint16_t)(head - tail);
}

// one transaction: pid (USB_PID_SETUP/IN/OUT) to endpoint ep, with toggle tog. Retries on NAK until timeout_us
// (0: once). Returns the PID it answered with (USB_PID_ACK, DATA0/1, NAK, STALL), or 0 for none (timed out).
static uint8_t transact(uint8_t pid, uint8_t ep, bool tog, uint32_t timeout_us) {
  USBFSH->HOST_TX_CTRL = tog ? USBFS_UH_T_TOG : 0;
  USBFSH->HOST_RX_CTRL = tog ? USBFS_UH_R_TOG : 0;
  for (;;) {
    USBFSH->INT_FG = USBFS_UIF_TRANSFER;
    USBFSH->HOST_EP_PID = (uint8_t)(pid << 4 | (ep & 0x0F));
    uint32_t t = 0;
    while (!(USBFSH->INT_FG & USBFS_UIF_TRANSFER) && t < 2000) {
      Delay_Us(1);
      t++;
    }
    USBFSH->HOST_EP_PID = 0;
    if (!(USBFSH->INT_FG & USBFS_UIF_TRANSFER)) {
      return 0;
    }
    USBFSH->INT_FG = USBFS_UIF_TRANSFER;
    uint8_t st = USBFSH->INT_ST, res = st & USBFS_UIS_H_RES_MASK;
    if (pid == USB_PID_IN) {
      if (st & USBFS_UIS_TOG_OK) {
        return res ? res : USB_PID_DATA0;
      }
    } else if (res == USB_PID_ACK) {
      return USB_PID_ACK;
    }
    if (res != USB_PID_NAK || timeout_us == 0) {
      return res;
    }
    if (timeout_us < 50) {
      return USB_PID_NAK;
    }
    timeout_us -= 50;
    Delay_Us(50);
  }
}

// a control transfer on endpoint 0: the setup, its data (in: into data, up to len), its status. Returns the bytes
// read (or sent), or -1.
static int control(uint8_t type, uint8_t req, uint16_t value, uint16_t index, uint16_t len, uint8_t* data) {
  USB_SETUP_REQ* s = (USB_SETUP_REQ*)txbuf;
  s->bRequestType = type;
  s->bRequest = req;
  s->wValue = value;
  s->wIndex = index;
  s->wLength = len;
  USBFSH->HOST_TX_LEN = 8;
  if (transact(USB_PID_SETUP, 0, false, TIMEOUT_US) != USB_PID_ACK) {
    return -1;
  }
  bool tog = true;
  int got = 0;
  if (type & USB_REQ_TYP_IN) {
    while (got < len) {
      if (!transact(USB_PID_IN, 0, tog, TIMEOUT_US) || USBFSH->RX_LEN > 64) {
        return -1;
      }
      int n = USBFSH->RX_LEN;
      if (n > len - got) {
        n = len - got;
      }
      memcpy(data + got, rxbuf, n);
      got += n;
      tog = !tog;
      if (USBFSH->RX_LEN < ep0_size) {
        break;  // (a short packet: the end)
      }
    }
    USBFSH->HOST_TX_LEN = 0;  // the status: an empty OUT
    return transact(USB_PID_OUT, 0, true, TIMEOUT_US) == USB_PID_ACK ? got : -1;
  }
  // (no OUT data is sent here: the status is an empty IN)
  return transact(USB_PID_IN, 0, true, TIMEOUT_US) ? 0 : -1;
}

static void set_address(uint8_t a) {
  USBFSH->DEV_ADDR = (USBFSH->DEV_ADDR & USBFS_UDA_GP_BIT) | (a & USBFS_USB_ADDR_MASK);
}

static void port_reset(void) {
  set_address(0);
  USBFSH->HOST_CTRL = (USBFSH->HOST_CTRL & ~USBFS_UH_LOW_SPEED) | USBFS_UH_BUS_RESET;
  Delay_Ms(15);
  USBFSH->HOST_CTRL &= ~USBFS_UH_BUS_RESET;
  Delay_Us(250);
  low_speed = (USBFSH->MIS_ST & USBFS_UMS_DM_LEVEL) != 0;
  if (low_speed) {
    USBFSH->BASE_CTRL |= USBFS_UC_LOW_SPEED;
    USBFSH->HOST_CTRL |= USBFS_UH_LOW_SPEED;
  } else {
    USBFSH->BASE_CTRL &= ~USBFS_UC_LOW_SPEED;
  }
  USBFSH->HOST_CTRL |= USBFS_UH_PORT_EN;
  USBFSH->HOST_SETUP |= USBFS_UH_SOF_EN;
  Delay_Ms(20);
}

// finds a MIDI streaming interface's bulk endpoints in a configuration descriptor
static bool find_midi(const uint8_t* d, int len) {
  bool midi = false;
  ep_in = ep_out = 0;
  for (int i = 0; i + 1 < len && d[i] >= 2; i += d[i]) {
    if (d[i + 1] == USB_DESCR_TYP_INTERF && i + 7 < len) {
      midi = d[i + 5] == 1 && d[i + 6] == 3;  // audio, MIDI streaming
    } else if (d[i + 1] == USB_DESCR_TYP_ENDP && midi && i + 6 < len && (d[i + 3] & 3) == 2) {
      uint8_t a = d[i + 2];
      uint8_t size = d[i + 4] > 64 ? 64 : d[i + 4];
      if (a & 0x80 && !ep_in) {
        ep_in = a & 0x0F;
        in_size = size;
      } else if (!(a & 0x80) && !ep_out) {
        ep_out = a & 0x0F;
        out_size = size;
      }
    }
  }
  return ep_in != 0;
}

static state_t enumerate(void) {
  static uint8_t d[256];
  port_reset();
  ep0_size = 8;
  if (control(0x80, 6, USB_DESCR_TYP_DEVICE << 8, 0, 8, d) < 8) {  // (its first 8 bytes: endpoint 0's size)
    return U_OTHER;
  }
  ep0_size = d[7] ? d[7] : 8;
  port_reset();                                  // (as hosts do)
  if (control(0x00, 5, ADDR, 0, 0, NULL) < 0) {  // set address
    return U_OTHER;
  }
  set_address(ADDR);
  Delay_Ms(5);
  if (control(0x80, 6, USB_DESCR_TYP_CONFIG << 8, 0, 9, d) < 9) {
    return U_OTHER;
  }
  int total = d[2] | d[3] << 8;
  total = total > (int)sizeof d ? (int)sizeof d : total;
  uint8_t config = d[5];
  int n = control(0x80, 6, USB_DESCR_TYP_CONFIG << 8, 0, (uint16_t)total, d);
  if (n < 9 || !find_midi(d, n)) {
    return U_OTHER;
  }
  if (control(0x00, 9, config, 0, 0, NULL) < 0) {  // set configuration
    return U_OTHER;
  }
  tog_in = tog_out = 0;
  return U_READY;
}

// a USB-MIDI event packet's MIDI bytes, by its code index number
static const uint8_t CIN_LEN[16] = {0, 0, 2, 3, 3, 1, 2, 3, 3, 3, 3, 3, 2, 2, 3, 1};

static void poll_in(void) {
  uint8_t r = transact(USB_PID_IN, ep_in, tog_in, 0);
  if (r != USB_PID_DATA0 && r != USB_PID_DATA1) {
    return;
  }
  tog_in ^= 1;
  int n = USBFSH->RX_LEN;
  for (int i = 0; i + 3 < n; i += 4) {
    int k = CIN_LEN[rxbuf[i] & 0x0F];
    for (int j = 0; j < k; j++) {
      events_push(LINK_EV_USB_MIDI, rxbuf[i + 1 + j]);
    }
  }
}

// the bytes waiting to go out, as event packets (cable 0): a message at a time, SysEx 3 bytes at a time
static uint8_t msg[3], msg_n, msg_need, running;
static bool sysex;

static int msg_len(uint8_t s) {
  if (s < 0xF0) {
    return (s & 0xE0) == 0xC0 ? 2 : 3;
  }
  return s == 0xF2 ? 3 : (s == 0xF1 || s == 0xF3) ? 2
                                                  : 1;
}

static void packet(uint8_t* p, int* n, uint8_t cin) {
  p[*n] = cin;
  p[*n + 1] = msg[0];
  p[*n + 2] = msg_n > 1 ? msg[1] : 0;
  p[*n + 3] = msg_n > 2 ? msg[2] : 0;
  *n += 4;
  msg_n = 0;
}

static void send_out(void) {
  if (!ep_out || tail == head) {
    return;
  }
  int n = 0;
  while (tail != head && n + 4 <= out_size) {
    uint8_t b = ring[tail % N];
    tail++;
    if (b >= 0xF8) {  // real time: alone, any time
      uint8_t keep[3] = {msg[0], msg[1], msg[2]}, kn = msg_n;
      msg[0] = b;
      msg_n = 1;
      packet(txbuf, &n, 0x0F);
      memcpy(msg, keep, 3);
      msg_n = kn;
      continue;
    }
    if (b == 0xF0) {
      sysex = true;
      msg_n = 0;
    }
    if (sysex) {
      msg[msg_n++] = b;
      if (b == 0xF7) {
        packet(txbuf, &n, (uint8_t)(0x04 + msg_n));  // (CIN 5, 6, 7: SysEx ends after 1, 2, 3)
        sysex = false;
      } else if (msg_n == 3) {
        packet(txbuf, &n, 0x04);  // (SysEx goes on)
      }
      continue;
    }
    if (b & 0x80) {
      running = b < 0xF0 ? b : 0;
      msg[0] = b;
      msg_n = 1;
      msg_need = (uint8_t)msg_len(b);
    } else if (msg_n == 0 && running) {
      msg[0] = running;  // (running status: the status again)
      msg_n = 1;
      msg_need = (uint8_t)msg_len(running);
      msg[msg_n++] = b;
    } else if (msg_n) {
      msg[msg_n++] = b;
    } else {
      continue;  // (a stray data byte)
    }
    if (msg_n == msg_need) {
      uint8_t s = msg[0];
      uint8_t cin = s < 0xF0 ? s >> 4 : s == 0xF2              ? 3
                                    : (s == 0xF1 || s == 0xF3) ? 2
                                                               : 5;
      packet(txbuf, &n, cin);
    }
  }
  if (n) {
    USBFSH->HOST_TX_LEN = n;
    if (transact(USB_PID_OUT, ep_out, tog_out, TIMEOUT_US) == USB_PID_ACK) {
      tog_out ^= 1;
    }
  }
}

void usbh_task(void) {
  bool attached = (USBFSH->MIS_ST & USBFS_UMS_DEV_ATTACH) != 0;
  if (!attached) {
    if (state != U_DETACHED) {
      state = U_DETACHED;
      USBFSH->HOST_CTRL &= ~USBFS_UH_PORT_EN;
      head = tail;
      events_push(LINK_EV_USB, LINK_USB_DETACHED);
    }
    return;
  }
  if (state == U_DETACHED) {
    Delay_Ms(100);  // (its power settling)
    state = enumerate();
    events_push(LINK_EV_USB, state == U_READY ? LINK_USB_MIDI : LINK_USB_OTHER);
    return;
  }
  if (state != U_READY) {
    return;
  }
  send_out();
  if ((int32_t)(millis - next_poll) >= 0) {
    next_poll = millis + 1;  // (every 1ms: a full-speed device's bulk IN)
    poll_in();
  }
}

void usbh_init(void) {
  RCC_USBCLKConfig(RCC_USBCLKSource_PLLCLK_Div3);  // (144MHz / 3: 48MHz)
  RCC_AHBPeriphClockCmd(RCC_AHBPeriph_USBFS, ENABLE);
  USBFSH->BASE_CTRL = USBFS_UC_HOST_MODE;
  USBFSH->HOST_CTRL = 0;
  USBFSH->DEV_ADDR = 0;
  USBFSH->HOST_EP_MOD = USBFS_UH_EP_TX_EN | USBFS_UH_EP_RX_EN;
  USBFSH->HOST_RX_DMA = (uint32_t)rxbuf;
  USBFSH->HOST_TX_DMA = (uint32_t)txbuf;
  USBFSH->HOST_RX_CTRL = 0;
  USBFSH->HOST_TX_CTRL = 0;
  USBFSH->BASE_CTRL = USBFS_UC_HOST_MODE | USBFS_UC_INT_BUSY | USBFS_UC_DMA_EN;
  USBFSH->INT_FG = 0xFF;
  USBFSH->INT_EN = 0;  // (polled)
}

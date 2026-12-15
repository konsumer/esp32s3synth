// The 8x9 diode matrix (hw/host/matrix.md), scanned every 1ms from TIM2: each column driven low in turn, the rows
// read (a closed switch pulls its row low). Columns C0/C1 are the encoders' A and B (KNOB1-4 on C0, KNOB5-8 on C1,
// two rows each), C2 the knobs' pushes, C3-C8 the buttons and keys: switch id 8 + (column - 3) * 8 + row.
// Switches are debounced (5ms steady); encoders decoded by a table of their quadrature steps.
#include "board.h"

typedef struct {
  GPIO_TypeDef* port;
  uint16_t pin;
} pin_t;

// columns PA0 PA1 PA8 PA11 PA12 PA15 PC13 PC14 PC15; rows PB12 PB13 PB14 PB15 PB0 PB1 PB3 PB4 (the pins with nothing
// else useful on them: the spare pins keep I2C, SPI, a UART and the ADC)
static const pin_t COLS[9] = {{GPIOA, GPIO_Pin_0}, {GPIOA, GPIO_Pin_1}, {GPIOA, GPIO_Pin_8}, {GPIOA, GPIO_Pin_11}, {GPIOA, GPIO_Pin_12}, {GPIOA, GPIO_Pin_15}, {GPIOC, GPIO_Pin_13}, {GPIOC, GPIO_Pin_14}, {GPIOC, GPIO_Pin_15}};
static const uint8_t ROW_BITS[8] = {12, 13, 14, 15, 0, 1, 3, 4};  // (in GPIOB)
#define ROW_MASK (0xF000 | GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_3 | GPIO_Pin_4)

#define DEBOUNCE 5

volatile uint32_t millis;
static uint8_t down[(LINK_SWITCHES + 7) / 8];
static uint8_t count[LINK_SWITCHES];  // ms a switch has read differently from down
static uint8_t quad[LINK_KNOBS];      // each encoder's last A/B
static int16_t steps_acc[LINK_KNOBS];
static volatile int8_t detents[LINK_KNOBS];
static int steps = 2;  // the BOM's Alps EC11E: half a cycle a detent

// a step's direction from (last A/B << 2 | this A/B): 0 for none (or a skipped one)
static const int8_t QUAD[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

static void col_drive(int c, bool on) {
  // the others float (inputs), so the diodes keep closed switches in other columns apart
  GPIO_InitTypeDef g = {.GPIO_Pin = COLS[c].pin, .GPIO_Speed = GPIO_Speed_10MHz, .GPIO_Mode = on ? GPIO_Mode_Out_OD : GPIO_Mode_IN_FLOATING};
  if (on) {
    GPIO_ResetBits(COLS[c].port, COLS[c].pin);
  }
  GPIO_Init(COLS[c].port, &g);
}

static void delay_short(void) {
  for (volatile int i = 0; i < 40; i++) {  // (about 1us: the rows' pull-ups against the wiring)
  }
}

static void sw(int id, bool pressed) {
  bool was = down[id / 8] >> (id % 8) & 1;
  if (pressed == was) {
    count[id] = 0;
    return;
  }
  if (++count[id] < DEBOUNCE) {
    return;
  }
  count[id] = 0;
  down[id / 8] ^= 1 << (id % 8);
  events_push(pressed ? LINK_EV_DOWN : LINK_EV_UP, (uint8_t)id);
}

static void scan(void) {
  uint8_t ab[2];
  for (int c = 0; c < 9; c++) {
    col_drive(c, true);
    delay_short();
    uint16_t in = ~GPIO_ReadInputData(GPIOB);  // (1: closed)
    uint8_t rows = 0;
    for (int r = 0; r < 8; r++) {
      rows |= (uint8_t)((in >> ROW_BITS[r] & 1) << r);
    }
    col_drive(c, false);
    if (c < 2) {
      ab[c] = rows;
      continue;
    }
    for (int r = 0; r < 8; r++) {
      int id = c == 2 ? r : 8 + (c - 3) * 8 + r;
      if (id < LINK_SWITCHES) {
        sw(id, rows >> r & 1);
      }
    }
  }
  for (int k = 0; k < LINK_KNOBS; k++) {
    uint8_t rows = ab[k / 4];
    int r = (k % 4) * 2;
    uint8_t now = (uint8_t)((rows >> r & 1) << 1 | (rows >> (r + 1) & 1));
    int8_t d = QUAD[quad[k] << 2 | now];
    quad[k] = now;
    if (!d) {
      continue;
    }
    steps_acc[k] += d;
    if (steps_acc[k] >= steps || steps_acc[k] <= -steps) {
      int8_t t = steps_acc[k] > 0 ? 1 : -1;
      steps_acc[k] = 0;
      if (detents[k] > -127 && detents[k] < 127) {
        detents[k] += t;
      }
    }
  }
}

void TIM2_IRQHandler(void) IRQ;
void TIM2_IRQHandler(void) {
  TIM_ClearITPendingBit(TIM2, TIM_IT_Update);
  millis++;
  scan();
  sync_tick();
  pins_tick();
}

void matrix_init(void) {
  GPIO_InitTypeDef g = {.GPIO_Pin = ROW_MASK, .GPIO_Speed = GPIO_Speed_10MHz, .GPIO_Mode = GPIO_Mode_IPU};
  GPIO_Init(GPIOB, &g);
  for (int c = 0; c < 9; c++) {
    col_drive(c, false);
  }
  // TIM2: 1kHz (its clock 144MHz: /144 then /1000)
  TIM_TimeBaseInitTypeDef t = {.TIM_Prescaler = 144 - 1, .TIM_Period = 1000 - 1, .TIM_CounterMode = TIM_CounterMode_Up};
  TIM_TimeBaseInit(TIM2, &t);
  TIM_ITConfig(TIM2, TIM_IT_Update, ENABLE);
  NVIC_SetPriority(TIM2_IRQn, 0x80);
  NVIC_EnableIRQ(TIM2_IRQn);
  TIM_Cmd(TIM2, ENABLE);
}

void matrix_steps(int s) {
  steps = s == 1 || s == 4 ? s : 2;
}

int8_t matrix_turns(int k) {
  int8_t t = detents[k];  // (read and cleared in LINK's interrupt: the tick's the same priority, so no race)
  detents[k] = 0;
  return t;
}

void matrix_state(uint8_t bits[(LINK_SWITCHES + 7) / 8]) {
  for (int i = 0; i < (LINK_SWITCHES + 7) / 8; i++) {
    bits[i] = down[i];
  }
}

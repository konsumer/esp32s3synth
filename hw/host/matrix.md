# Key matrix

Rows R0-R7 = PB12 PB13 PB14 PB15 PB0 PB1 PB3 PB4 (inputs, pull-up). Columns C0-C8 = PA0 PA1 PA8 PA11 PA12 PA15 PC13 PC14 PC15 (one driven low at a time).

| | C0 | C1 | C2 | C3 | C4 | C5 | C6 | C7 | C8 |
|---|---|---|---|---|---|---|---|---|---|
| R0 | KNOB1 A | KNOB5 A | KNOB1 push | A | I | G0 | Ds0 | B1 | G2 |
| R1 | KNOB1 B | KNOB5 B | KNOB2 push | B | J | Gs0 | E0 | C1 |  |
| R2 | KNOB2 A | KNOB6 A | KNOB3 push | C | K | A0 | F1 | Cs1 |  |
| R3 | KNOB2 B | KNOB6 B | KNOB4 push | D | L | As0 | Fs1 | D1 |  |
| R4 | KNOB3 A | KNOB7 A | KNOB5 push | E | M | B0 | G1 | Ds1 |  |
| R5 | KNOB3 B | KNOB7 B | KNOB6 push | F | N | C0 | Gs1 | E1 |  |
| R6 | KNOB4 A | KNOB8 A | KNOB7 push | G | F0 | Cs0 | A1 | F2 |  |
| R7 | KNOB4 B | KNOB8 B | KNOB8 push | H | Fs0 | D0 | As1 | Fs2 |  |

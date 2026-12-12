// The esp32s3synth case: the host board (hw/) and its screen board (the 2.8" FNK0104B or the 4" FNK0104S), in four
// kinds of part, all printed without supports:
//
//   base   a tray under the host board (open side up), with posts under it where it's pressed (the keys)
//   plate  the top over the controls (printed top side down): the knobs' bushings, the keys' and buttons' caps through
//          it, the knobs' LEDs shining through it
//   bezel  the top over the screen board (top side down): its window, its USB-C and SD card, the jacks under it
//   caps   the keys' and buttons' caps (top side down), for 6mm snap domes on the board's pads. (A silicone keypad
//          instead: leave them out, and set cap sizes to its caps')
//
// The parts' places come from the board (board.scad: export.py reads hw/host/host.kicad_pcb), so the case follows it.
// openscad -D 'screen="2.8"' -D 'part="plate"' -o plate.stl esp32s3synth-case.scad (build.sh makes them all)
//
// Put together: the caps into the plate from underneath; the plate onto the board; three M3 screws up through the
// base, the board's corner holes (not the top-left one: that's the screen board's standoff) and into the plate; the
// bezel onto the screen board with four countersunk M3 screws, into its standoffs. Lengths: printed on rendering.

include <board.scad>

/* [What] */
screen = "4";  // [2.8, 4]
part = "preview";  // [preview, assembled, base, plate, bezel, caps]
section = false;  // preview: cut through a row of keys
link_slot = false;  // a slot in the plate over the LINK header, for its wires

/* [Fit] */
wall = 2.0;
floor_t = 1.6;
plate_t = 2.0;   // the plate
lid_t = 1.6;     // the bezel's top
gap = 0.6;       // around the board
fit = 0.3;       // between parts that meet

/* [Heights] */
below = 4;        // room under the board: its parts on the back, pins
standoff = 14;    // the screen board's standoffs (the jacks and cables are under it)
plate_gap = 7.5;  // the board's top to the plate's underside: over the encoders' bodies and the USB port
jack_z = 2.5;     // a jack's middle, over the board
usb_a_z = 3.5;    // the USB host port's middle, over the board

/* [Caps] */
white = [12.5, 12.5];
black = [9.5, 9.5];
button = [11.5, 10];
cap_up = 3;      // over the plate (the white keys and the buttons)
black_up = 4.5;  // the black keys: higher, as on a piano
cap_fit = 0.25;
dome_h = 0.5;    // a dome over its pad (with its tape): the caps' stems rest on it
led_skin = 0.6;  // the plate over the knobs' LEDs: thin, so they shine through

$fn = 40;
PCB = 1.6;
eps = 0.01;
COLOR = "#ff8a3d";
BASE_COLOR = "#36b37e";

// ------------------------------------------------------------------------------------------ the screen ---
// fm1buddy's numbers (LCDwiki's drawings of the ES3C28P and ES3C40P, the same boards). Its own axes (x from its
// USB-C end, y from the long edge away from its SD card) are turned onto the host's: its SD card goes in at the top
function pick(a28, a4) = screen == "4" ? a4 : a28;
assert(screen == "2.8" || screen == "4", "screen: \"2.8\" or \"4\"");
S3 = pick([86, 50], [112.21, 61.04]);
S3_HOLES = pick([[4, 4], [82, 4], [4, 46], [82, 46]], [[4, 4], [108.21, 4], [4, 57.04], [108.21, 57.04]]);
S3_FRONT = pick(4.3, 4.85);  // the display and touch panel, over its board
S3_WIN = pick([[16.0, 2.6], [76.0, 47.4]], [[16.07, 1.93], [101.89, 59.11]]);  // the window (its axes)
S3_USB_H = 3.2;  // its USB-C: the middle of its long edge, this far under it
S3_SD = pick(50.97, 83.26);  // its SD card's middle, along it

// ------------------------------------------------------------------------------------------ the axes ---
// x right, y up (KiCad's y is down: K() turns a board point into the case's), z up from the board's underside
function K(p) = [p.x, BOARD.y - p.y];
function S(p) = [SCREEN_AT.x + p.x, BOARD.y - SCREEN_AT.y - S3.y + p.y];  // a point on the screen board (its axes), in the case's

top = PCB;  // the board's top
seam = top + 1;  // where the base meets the plate and bezel
plate_z0 = top + plate_gap;
plate_z1 = plate_z0 + plate_t;
screen_bz = top + standoff;  // the screen board's underside
bezel_z0 = screen_bz + PCB + S3_FRONT + 0.5;  // the bezel top's underside: just over the glass
bezel_z1 = bezel_z0 + lid_t;

O0 = [-gap - wall, -gap - wall];  // the case's outside
O1 = [BOARD.x + gap + wall, BOARD.y + gap + wall];
I0 = [-gap, -gap];  // its inside
I1 = [BOARD.x + gap, BOARD.y + gap];
// the bezel's corner of the case: the top-left, to just past the screen board
RX = SCREEN_AT.x + S3.x + gap + wall;
RY = BOARD.y - (SCREEN_AT.y + S3.y + gap + wall);

echo(str("case: ", O1.x - O0.x, " x ", O1.y - O0.y, " mm (the plate and the base: fits a 256mm bed)"));
echo(str("plate screws: M3 x ", floor((floor_t + below + PCB + 5) / 2) * 2, " (pan head), up through the base"));
echo(str("bezel screws: M3 x ", floor((lid_t + S3_FRONT + 0.5 + PCB + 5) / 2) * 2, " (countersunk), into the standoffs"));

// ---------------------------------------------------------------------------------------------- shapes ---
module rbox(p0, p1, r = 1.5) {
  s = p1 - p0;
  translate([p0.x + r, p0.y + r, p0.z]) linear_extrude(s.z) offset(r) square([s.x - 2 * r, s.y - 2 * r]);
}

module rrect(c, s, r) {  // a rounded rectangle, s, centered on c
  translate(c) offset(r) square([s.x - 2 * r, s.y - 2 * r], center = true);
}

// a hole's shape, w x h: a flat top (a bridge) with its corners cut at 45 degrees
module slot(w, h, c = 1) {
  c = min(c, w / 2, h / 2);
  polygon([[0, 0], [w, 0], [w, h - c], [w - c, h], [c, h], [0, h - c]]);
}

// a hole through the case's wall: side "left" (x = 0) or "top" (KiCad's y = 0), at along (y or x), its middle at z
module wall_hole(side, along, z, w, h, round = false) {
  t = wall + gap + 2;
  if (side == "left")
    translate([O0.x - 1, along, z]) rotate([90, 0, 90]) linear_extrude(t) hole2d(w, h, round);
  else
    translate([along, O1.y + 1, z]) rotate([90, 0, 0]) linear_extrude(t) hole2d(w, h, round);
}
module hole2d(w, h, round) {
  if (round) circle(d = w);
  else translate([-w / 2, -h / 2]) slot(w, h);
}

// words cut into the outside of the base's top wall, under a jack (clear of the screen board's SD card over them): a
// line a word ("MIDI IN": MIDI over IN; the jacks are 14mm apart)
module wall_label(along, z, s) {
  words = split(s);
  for (i = [0 : len(words) - 1]) translate([along, O1.y - 0.5, z + (len(words) - 1 - i) * 2.9]) rotate([90, 0, 180])
    linear_extrude(1) text(words[i], size = 2.2, halign = "center", valign = "center", font = "Liberation Sans:style=Bold");
}
function split(s, i = 0, w = "") = i >= len(s) ? (w == "" ? [] : [w]) : s[i] == " " ? concat([w], split(s, i + 1, "")) : split(s, i + 1, str(w, s[i]));

// --------------------------------------------------------------------------------- what goes through ---
// the jacks and ports, cut through every part they cross (base, plate, bezel)
module openings() {
  for (j = JACKS) wall_hole("top", j[0], top + jack_z, 6.4, 6.4, round = true);
  wall_hole("left", K([0, USB_A[0]]).y, top + usb_a_z, 16.5, 9);
}

// ------------------------------------------------------------------------------------------- the base ---
module base() {
  difference() {
    union() {
      difference() {
        rbox([O0.x, O0.y, -below - floor_t], [O1.x, O1.y, seam], 3);
        rbox([I0.x, I0.y, -below], [I1.x, I1.y, seam + 1], 1.5);
      }
      for (h = corner_holes()) translate(K(h)) translate([0, 0, -below - eps]) cylinder(d = 6, h = below + eps);
      for (s = SUPPORTS) translate(K(s)) translate([0, 0, -below - eps]) cylinder(d = 5, h = below + eps);
    }
    for (j = JACKS) wall_label(j[0], -below - floor_t + 1.6, j[1]);
    for (h = corner_holes()) translate(K(h)) {
      translate([0, 0, -below - floor_t - 1]) cylinder(d = 3.4, h = below + floor_t + 2);
      translate([0, 0, -below - floor_t - 1]) cylinder(d = 6.2, h = 1 + 2.4);  // (the screw's head)
    }
    openings();
  }
}

// the host board's corner holes the case screws through: not the one under the screen board (its standoff's)
function corner_holes() = [for (h = HOLES) let(p = K(h)) if (!(p.x < RX && p.y > RY)) h];

// ------------------------------------------------------------------------------------------- the plate ---
module plate() {
  difference() {
    union() {
      difference() {
        rbox([O0.x, O0.y, seam], [O1.x, O1.y, plate_z1], 3);
        rbox([I0.x, I0.y, seam - 1], [I1.x, I1.y, plate_z0], 1.5);
      }
      for (h = corner_holes()) translate(K(h)) translate([0, 0, top]) cylinder(d = 5.4, h = plate_z0 - top + eps);
    }
    // the bezel's corner
    translate([O0.x - 1, RY - fit, seam - 1]) cube([RX + fit - O0.x + 1, O1.y - RY + fit + 1, plate_z1]);
    for (h = corner_holes()) translate(K(h)) translate([0, 0, top - 1]) cylinder(d = 2.6, h = plate_z0 - top);
    // the knobs' bushings, and their LEDs' light (from underneath, a thin skin left)
    for (k = KNOBS) translate(K(k)) translate([0, 0, plate_z0 - 1]) cylinder(d = 7.6, h = plate_t + 2);
    for (l = KNOB_LEDS) translate(K(l)) translate([0, 0, plate_z0 - 1]) cylinder(d = 4, h = 1 + plate_t - led_skin);
    // the caps: each a hole, its underside chamfered along y (the caps' flanges seat in it)
    for (c = caps()) cap_hole(c[0], c[1]);
    if (link_slot) translate([K([LINK[0], 0]).x - 1, K([0, LINK[3]]).y - 1, plate_z0 - 1])
      cube([LINK[2] - LINK[0] + 2, LINK[3] - LINK[1] + 2, plate_t + 2]);
    openings();
  }
}

// every cap: [where (the case's), size, how high over the plate]
function caps() = concat(
  [for (b = BUTTONS) [K(b), button, cap_up]],
  [for (k = KEYS) [K(k), k[3] ? black : white, k[3] ? black_up : cap_up]]);

module cap_hole(c, s) {
  h = s + [2, 2] * cap_fit;
  translate([0, 0, plate_z0 - 1]) linear_extrude(plate_t + 2) rrect(c, h, 2);
  // the chamfer: 45 degrees, 1mm, on its two y sides
  translate([c.x, c.y, plate_z0 - eps]) rotate([90, 0, 90]) linear_extrude(h.x, center = true)
    polygon([[-h.y / 2 - 1, 0], [h.y / 2 + 1, 0], [h.y / 2, 1], [-h.y / 2, 1]]);
}

// -------------------------------------------------------------------------------------------- the caps ---
// a cap, its top at z = plate_z1 + up, standing where it's used: a top, through the plate, a flange (45 degrees, on
// its y sides: under the plate, seated in the hole's chamfer, so it can't come out the top), a stem down to its dome
module cap(s, up) {
  r = 2;
  translate([0, 0, plate_z0]) linear_extrude(plate_t + up - 0.6) rrect([0, 0], s, r);
  translate([0, 0, plate_z1 + up - 0.6]) linear_extrude(0.6, scale = [(s.x - 1.2) / s.x, (s.y - 1.2) / s.y]) rrect([0, 0], s, r);
  rotate([90, 0, 90]) linear_extrude(s.x - 2 * r, center = true)  // (not to the corners: clear of the posts)
    polygon([[-s.y / 2 - 1, plate_z0 - 0.8], [s.y / 2 + 1, plate_z0 - 0.8], [s.y / 2 + 1, plate_z0],
             [s.y / 2, plate_z0 + 1], [-s.y / 2, plate_z0 + 1], [-s.y / 2 - 1, plate_z0]]);
  translate([0, 0, top + dome_h]) cylinder(d = 4, h = plate_z0 - 0.8 - top - dome_h + eps);
}

// all of them, laid out to print (top side down)
module caps_print() {
  c = caps();
  for (i = [0 : len(c) - 1]) {
    s = c[i][1];
    translate([(i % 9) * 16, floor(i / 9) * 16, plate_z1 + c[i][2]]) rotate([0, 180, 0]) cap(s, c[i][2]);
  }
}

// ------------------------------------------------------------------------------------------- the bezel ---
module bezel() {
  b0 = [O0.x, RY];
  b1 = [RX, O1.y];
  difference() {
    union() {
      difference() {
        intersection() {  // (the case's corners rounded, not where it meets the plate)
          rbox([O0.x, O0.y, seam], [O1.x, O1.y, bezel_z1], 3);
          translate([b0.x - 1, b0.y, seam - 1]) cube([b1.x - b0.x + 1, b1.y - b0.y + 1, bezel_z1 + 2]);
        }
        rbox([b0.x + wall, b0.y + wall, seam - 1], [b1.x - wall, b1.y - wall, bezel_z0], 1.5);
        // its walls inside the case (on the plate's side) stop at the plate: the board's parts are under them
        translate([b0.x + wall, b0.y - 1, seam - 1]) cube([b1.x - b0.x, wall + 1.01, plate_z1 - seam + 1]);
        translate([b1.x - wall - 0.01, b0.y + wall, seam - 1]) cube([wall + 1, b1.y - b0.y - 2 * wall, plate_z1 - seam + 1]);  // (not the outside wall)
      }
      // posts down onto the screen board, at its holes: the screws go through them into its standoffs
      for (h = S3_HOLES) translate(S(h)) translate([0, 0, screen_bz + PCB]) cylinder(d = 5.6, h = bezel_z0 - screen_bz - PCB + eps);
    }
    for (h = S3_HOLES) translate(S(h)) {
      translate([0, 0, screen_bz]) cylinder(d = 3.3, h = bezel_z1);
      translate([0, 0, bezel_z1 - 1.7]) cylinder(d1 = 3.3, d2 = 6.6, h = 1.7 + eps);  // (countersunk)
    }
    // the window
    w0 = S(S3_WIN[0]);
    w1 = S(S3_WIN[1]);
    translate([w0.x, w0.y, bezel_z0 - 1]) linear_extrude(lid_t + 2) offset(1) offset(-1) square(w1 - w0);
    // the screen board's USB-C (left) and SD card (top: and a notch to push it in)
    wall_hole("left", S([0, S3.y / 2]).y, screen_bz - S3_USB_H / 2, 12.5, 7.5);
    wall_hole("top", S([S3_SD, 0]).x, screen_bz - 1.0, 16, 4);
    translate([S([S3_SD, 0]).x, O1.y + 1, screen_bz - 1.0]) rotate([90, 0, 0]) linear_extrude(wall + 2)
      intersection() { circle(4.5); translate([-5, -5]) square([10, 5 + 2]); }
    openings();
  }
}


// ----------------------------------------------------------------------------------------- previews ---
module stand_ins() {
  color("#1f6f3a") linear_extrude(PCB) square(BOARD);
  translate([SCREEN_AT.x, BOARD.y - SCREEN_AT.y - S3.y, screen_bz]) {
    color("#222") cube([S3.x, S3.y, PCB]);
    color("#111") translate([8, 0, PCB]) cube([S3.x - 16, S3.y, S3_FRONT - 0.2]);
  }
  for (h = S3_HOLES) color("#bbb") translate(S(h)) translate([0, 0, top]) cylinder(d = 5, h = standoff, $fn = 6);
  for (k = KNOBS) translate(K(k)) {
    color("#444") translate([-6, -6, top]) cube([12, 12, 7]);  // an EC11's body (under the plate)
    color("#999") translate([0, 0, top]) cylinder(d = 7, h = plate_z1 - top);  // its bushing (through it)
    color("#333") translate([0, 0, plate_z1 + 1]) cylinder(d = 14, h = 14);
  }
  for (j = JACKS) color("#666") translate([j[0] - 3, BOARD.y - 12, top]) cube([6, 14, 5]);
}

module preview(lift) {
  color(BASE_COLOR) base();
  stand_ins();
  translate([0, 0, lift]) {
    color(COLOR) plate();
    color("#f4f4f4") for (c = caps()) translate(c[0]) cap(c[1], c[2]);
  }
  translate([0, 0, lift * 1.6]) color(COLOR) bezel();
}

module cut() {
  if (section) intersection() {
    children();
    translate([-50, K([0, 106]).y - 400, -50]) cube([400, 400, 100]);
  }
  else children();
}

cut() {
  if (part == "preview") preview(section ? 0 : 20);
  if (part == "assembled") preview(0);
  if (part == "base") base();
  if (part == "plate") translate([BOARD.x, 0, plate_z1]) rotate([0, 180, 0]) plate();  // (turned over, not mirrored)
  if (part == "bezel") translate([RX, 0, bezel_z1]) rotate([0, 180, 0]) bezel();
  if (part == "caps") caps_print();
}

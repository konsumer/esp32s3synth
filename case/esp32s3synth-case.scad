// The esp32s3synth case: the host board (hw/) and its screen board (the 2.8" FNK0104B or the 4" FNK0104S). One flat
// top, flush with the screen, and room under it for a LiPo for the screen board's charger. All printed without
// supports:
//
//   base   a tray under the host board (open side up), with posts under it where it's pressed (the keys)
//   top    all of the top (printed top side down): the screen's window, guides for the caps, the knobs' holes, light
//          pipes' holes for the knobs' LEDs, a holder for the battery, the jacks and ports in its walls
//   caps   the keys' and buttons' caps (top side down), for 6mm snap domes on the board's pads, and the knobs' LEDs'
//          light pipes: print them in a clear or translucent filament (their walls carry the LEDs under them up)
//   knobs  8 knobs for the encoders' shafts, reaching down into the top for them
//
// The parts' places come from the board (board.scad: export.py reads hw/host/host.kicad_pcb), so the case follows it.
// openscad -D 'screen="2.8"' -D 'part="top"' -o top.stl esp32s3synth-case.scad (build.sh makes them all)
//
// Put together: the battery into its holder (foam tape under it), the caps into the top from underneath, the light
// pipes into theirs; the top onto the board; three M3 screws up through the base, the board's corner holes (not the
// one under the screen board: that's its standoff) and into the top; four countersunk M3 screws through the top into
// the screen board's standoffs; the knobs on. Lengths: printed on rendering.

include <board.scad>

/* [What] */
screen = "4";  // [2.8, 4]
part = "preview";  // [preview, assembled, base, top, caps, knobs]
section = false;  // preview: cut through a row of keys
link_slot = false;  // a slot in the top over the LINK header, for its wires

/* [Fit] */
wall = 2.0;
floor_t = 1.6;
top_t = 2.0;   // the top
gap = 0.6;     // around the board
fit = 0.3;     // between parts that meet

/* [Heights] */
below = 4;         // room under the board: its parts on the back, pins
standoff = 14;     // the screen board's standoffs (the jacks and cables are under it)
over_glass = 0.5;  // the screen's glass to the top's underside
jack_z = 2.5;      // a jack's middle, over the board
usb_a_z = 3.5;     // the USB host port's middle, over the board

/* [Battery] */
// a LiPo, [length, width, thickness]: [] for none. The room is about 80 x 21mm, up to about 17mm thick: a 102050
// (1000mAh) as it is, a 102060 or 802060 too
battery = [50, 20, 10];
battery_at = [93, 73.4];  // its middle, on the board (KiCad's x, y): between the screen board and the black keys

/* [Caps] */
white = [12.5, 12.5];
black = [9.5, 9.5];
button = [11.5, 10];
cap_up = 3;      // over the top (the white keys and the buttons)
black_up = 4.5;  // the black keys: higher, as on a piano
cap_fit = 0.25;
cap_wall = 1.2;  // a cap's walls: they carry its LED's light up
guide = 5;       // the guides the caps slide in, under the top
dome_h = 0.5;    // a dome over its pad (with its tape): the caps' stems rest on it

/* [Knobs] */
shaft = 20;     // the encoders' shafts, over the board (the board's EC11s: 20)
knob_d = 14;
knob_h = 13;    // over the top
knob_bore = 7;  // how far a knob goes down its shaft (the D's flat): clear of the encoder's bushing

$fn = 40;
PCB = 1.6;
eps = 0.01;
COLOR = "#ff8a3d";
BASE_COLOR = "#36b37e";
CAP_COLOR = "#f4f4f4";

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
seam = top + 1;  // where the base meets the top
screen_bz = top + standoff;  // the screen board's underside
glass = screen_bz + PCB + S3_FRONT;
top_z0 = glass + over_glass;  // the top's underside
top_z1 = top_z0 + top_t;

O0 = [-gap - wall, -gap - wall];  // the case's outside
O1 = [BOARD.x + gap + wall, BOARD.y + gap + wall];
I0 = [-gap, -gap];  // its inside
I1 = [BOARD.x + gap, BOARD.y + gap];

shaft_top = top + shaft;
knob_z0 = min(top_z1 + 0.5, shaft_top - knob_bore);  // a knob's bottom: in the top, if the shaft doesn't reach it
knob_stem = knob_z0 < top_z1;

echo(str("case: ", O1.x - O0.x, " x ", O1.y - O0.y, " x ", top_z1 + below + floor_t, " mm (fits a 256mm bed)"));
echo(str("top screws: M3 x ", floor((floor_t + below + PCB + 6) / 2) * 2, " (pan head), up through the base"));
echo(str("screen screws: M3 x ", floor((top_t + over_glass + S3_FRONT + PCB + 4) / 2) * 2, " (countersunk), into the standoffs"));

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

// words cut into the outside of the base's top wall, under a jack: a line a word ("MIDI IN": MIDI over IN; the jacks
// are 14mm apart)
module wall_label(along, z, s) {
  words = split(s);
  for (i = [0 : len(words) - 1]) translate([along, O1.y - 0.5, z + (len(words) - 1 - i) * 2.9]) rotate([90, 0, 180])
    linear_extrude(1) text(words[i], size = 2.2, halign = "center", valign = "center", font = "Liberation Sans:style=Bold");
}
function split(s, i = 0, w = "") = i >= len(s) ? (w == "" ? [] : [w]) : s[i] == " " ? concat([w], split(s, i + 1, "")) : split(s, i + 1, str(w, s[i]));

// --------------------------------------------------------------------------------- what goes through ---
module openings() {
  for (j = JACKS) wall_hole("top", j[0], top + jack_z, 6.4, 6.4, round = true);
  wall_hole("left", K([0, USB_A[0]]).y, top + usb_a_z, 16.5, 9);
}

// the host board's corner holes the case screws through: not one under the screen board (its standoff's)
function under_screen(p) = p.x < SCREEN_AT.x + S3.x + 2 && p.y < SCREEN_AT.y + S3.y + 2;
function corner_holes() = [for (h = HOLES) if (!under_screen(h)) h];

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

// --------------------------------------------------------------------------------------------- the top ---
// every cap: [where (the case's), size, how high over the top]
function caps() = concat(
  [for (b = BUTTONS) [K(b), button, cap_up]],
  [for (k = KEYS) [K(k), k[3] ? black : white, k[3] ? black_up : cap_up]]);

module cap_hole2d(c, s) { rrect(c, s + [2, 2] * cap_fit, 2); }

module top_part() {
  difference() {
    union() {
      difference() {
        rbox([O0.x, O0.y, seam], [O1.x, O1.y, top_z1], 3);
        rbox([I0.x, I0.y, seam - 1], [I1.x, I1.y, top_z0], 1.5);
      }
      for (h = corner_holes()) translate(K(h)) translate([0, 0, top]) cylinder(d = 6, h = top_z0 - top + eps);
      for (h = S3_HOLES) translate(S(h)) translate([0, 0, screen_bz + PCB]) cylinder(d = 5.6, h = top_z0 - screen_bz - PCB + eps);
      // the caps' guides
      translate([0, 0, top_z0 - guide]) linear_extrude(guide + eps) for (c = caps()) offset(1.2) cap_hole2d(c[0], c[1]);
      // the knobs' LEDs' light pipes' tubes, down to the board (no light spilling)
      for (l = KNOB_LEDS) translate(K(l)) translate([0, 0, top + 0.5]) cylinder(d = 5.9, h = top_z0 - top - 0.5 + eps);
      if (len(battery) == 3) battery_holder();
    }
    for (h = corner_holes()) translate(K(h)) translate([0, 0, top - 1]) cylinder(d = 2.6, h = 11);
    for (h = S3_HOLES) translate(S(h)) {
      translate([0, 0, screen_bz]) cylinder(d = 3.3, h = top_z1);
      translate([0, 0, top_z1 - 1.7]) cylinder(d1 = 3.3, d2 = 6.6, h = 1.7 + eps);  // (countersunk)
    }
    window();
    // the caps: their holes, through the guides; the guides' bottoms chamfered (the caps' flanges seat there)
    for (c = caps()) {
      translate([0, 0, top_z0 - guide - 1]) linear_extrude(guide + top_t + 2) cap_hole2d(c[0], c[1]);
      h = c[1] + [2, 2] * cap_fit;
      translate([c[0].x, c[0].y, top_z0 - guide - eps]) rotate([90, 0, 90]) linear_extrude(h.x, center = true)
        polygon([[-h.y / 2 - 1, 0], [h.y / 2 + 1, 0], [h.y / 2, 1], [-h.y / 2, 1]]);
    }
    for (k = KNOBS) translate(K(k)) translate([0, 0, top_z0 - 1]) cylinder(d = knob_stem ? 11 : 8, h = top_t + 2);
    for (l = KNOB_LEDS) translate(K(l)) translate([0, 0, top]) cylinder(d = 3.5, h = top_z1);
    if (link_slot) translate([LINK[0] - 1, K([0, LINK[3]]).y - 1, top_z0 - 1]) cube([LINK[2] - LINK[0] + 2, LINK[3] - LINK[1] + 2, top_t + 2]);
    openings();
    // the screen board's USB-C (left) and SD card (top: and a notch to push it in)
    wall_hole("left", S([0, S3.y / 2]).y, screen_bz - S3_USB_H / 2, 12.5, 7.5);
    wall_hole("top", S([S3_SD, 0]).x, screen_bz - 1.0, 16, 4);
    translate([S([S3_SD, 0]).x, O1.y + 1, screen_bz - 1.0]) rotate([90, 0, 0]) linear_extrude(wall + 2)
      intersection() { circle(4.5); translate([-5, -5]) square([10, 5 + 2]); }
  }
}

// the screen's window, its edge chamfered on top
module window() {
  w0 = S(S3_WIN[0]);
  w1 = S(S3_WIN[1]);
  module w(o, z, h) translate([0, 0, z]) linear_extrude(h) offset(o) translate(w0) offset(1) offset(-1) square(w1 - w0);
  w(0, top_z0 - 1, top_t + 2);
  hull() { w(0, top_z1 - 1, eps); w(1, top_z1, 1); }
}

// the battery's holder: a frame round it, under a roof held from the top by webs (spread at 45 degrees: they print).
// The battery lies on the board (on foam tape), its wires out of either end
module battery_holder() {
  inner = [battery[0], battery[1]] + [0.5, 0.5];
  outer = inner + [1.6, 1.6];
  c = K(battery_at);
  r0 = top + battery[2] + 0.5;  // the roof's underside
  r1 = r0 + 1.2;
  assert(r1 < top_z0 - 1, "the battery's too thick for the room under the top");
  translate(c) {
    difference() {
      translate([0, 0, top + 1]) linear_extrude(r1 - top - 1) square(outer, center = true);
      translate([0, 0, top]) linear_extrude(r0 - top) square(inner, center = true);
      translate([0, 0, top]) linear_extrude(battery[2] * 0.75) square([outer.x + 1, 8], center = true);  // (the wires)
    }
    n = ceil(outer.x / 12) + 1;
    w0 = max(2, outer.y - 2 * (top_z0 - r1));
    for (i = [0 : n - 1]) translate([-outer.x / 2 + 0.8 + i * (outer.x - 1.6) / (n - 1), 0, 0]) rotate([90, 0, 90])
      linear_extrude(1.6, center = true)
        polygon([[-outer.y / 2, r1 - eps], [outer.y / 2, r1 - eps], [w0 / 2, top_z0 + eps], [-w0 / 2, top_z0 + eps]]);
  }
  y0 = battery_at.y - outer.y / 2;
  y1 = battery_at.y + outer.y / 2;
  if (y0 < SCREEN_AT.y + S3.y - 0.5 || y1 > 85) echo("WARNING: the battery's holder reaches the screen board or the black keys");
}

// -------------------------------------------------------------------------------------------- the caps ---
// a cap, its top at z = top_z1 + up, standing where it's used: hollow, its walls down to just over the board (they
// carry the LED under them up), a stem down to its dome, and a flange under the guide (45 degrees, on its y sides: it
// seats in the guide's chamfer, so the cap can't come out the top)
module cap(s, up) {
  r = 2;
  zt = top_z1 + up;
  z0 = top + dome_h + 1;  // its walls' bottom
  zf = top_z0 - guide;  // its flange's top
  difference() {
    union() {
      translate([0, 0, z0]) linear_extrude(zt - 0.6 - z0) rrect([0, 0], s, r);
      translate([0, 0, zt - 0.6]) linear_extrude(0.6, scale = [(s.x - 1.2) / s.x, (s.y - 1.2) / s.y]) rrect([0, 0], s, r);
    }
    translate([0, 0, z0 - 1]) linear_extrude(zt - 1.2 - z0 + 1) rrect([0, 0], s - [2, 2] * cap_wall, max(0.5, r - cap_wall));
  }
  translate([0, 0, top + dome_h]) cylinder(d = 4, h = zt - 1.2 - top - dome_h + eps);
  translate([0, -0.5, z0]) translate([-s.x / 2 + 0.5, 0, 0]) cube([s.x - 1, 1, zt - 1.2 - z0 + eps]);  // (a rib: stiffer)
  for (m = [0, 1]) mirror([0, m, 0]) rotate([90, 0, 90]) linear_extrude(s.x - 2 * r, center = true)
    polygon([[s.y / 2 - cap_wall, zf - 1], [s.y / 2 + 1, zf - 1], [s.y / 2, zf], [s.y / 2 - cap_wall, zf]]);
}

module pipe() {  // a knob's LED's light pipe, in its tube: from just over the LED to the top's top
  translate([0, 0, top + 1]) cylinder(d = 3.2, h = top_z1 - top - 1);
}

// all of them, laid out to print (top side down)
module caps_print() {
  c = caps();
  for (i = [0 : len(c) - 1])
    translate([(i % 9) * 16, floor(i / 9) * 16, top_z1 + c[i][2]]) rotate([0, 180, 0]) cap(c[i][1], c[i][2]);
  for (i = [0 : len(KNOB_LEDS) - 1]) translate([i * 6, -12, top_z1]) rotate([0, 180, 0]) pipe();
}

// ------------------------------------------------------------------------------------------- the knobs ---
// a knob on its shaft: if the shaft doesn't reach the top, a stem down through it to the shaft
module knob() {
  z1 = top_z1 + 0.5;
  difference() {
    union() {
      if (knob_stem) translate([0, 0, knob_z0]) cylinder(d = 10, h = z1 - knob_z0 + eps);
      translate([0, 0, z1]) cylinder(d = knob_d, h = knob_h - 0.8);
      translate([0, 0, z1 + knob_h - 0.8]) cylinder(d1 = knob_d, d2 = knob_d - 1.6, h = 0.8);
    }
    for (a = [0 : 20 : 359]) rotate(a) translate([knob_d / 2 + 0.3, 0, z1 + 1]) cylinder(d = 1.6, h = knob_h, $fn = 12);
    translate([0, knob_d / 2 - 2.5, z1 + knob_h - 0.6]) cube([1, 4, 2], center = true);  // (its pointer)
    translate([0, 0, knob_z0 - 1]) linear_extrude(min(shaft_top, z1 + knob_h - 2) - knob_z0 + 1.5)
      intersection() { circle(d = 6.15); translate([-4, -3.075]) square([8, 4.65]); }  // (6mm D shaft)
  }
}

module knobs_print() {
  for (i = [0 : 7]) translate([(i % 4) * 18, floor(i / 4) * 18, top_z1 + 0.5 + knob_h]) rotate([0, 180, 0]) knob();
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
    color("#444") translate([-6, -6, top]) cube([12, 12, 7]);  // an EC11's body
    color("#999") translate([0, 0, top]) cylinder(d = 7, h = 11.5);  // its bushing
    color("#ccc") cylinder(d = 6, h = shaft_top);  // its shaft
  }
  for (j = JACKS) color("#666") translate([j[0] - 3, BOARD.y - 12, top]) cube([6, 14, 5]);
  if (len(battery) == 3) color("#3a6fd8") translate(K(battery_at)) translate([0, 0, top + 0.3])
    linear_extrude(battery[2]) square([battery[0], battery[1]], center = true);
}

module preview(lift) {
  color(BASE_COLOR) base();
  stand_ins();
  translate([0, 0, lift]) {
    color(COLOR) top_part();
    color(CAP_COLOR) {
      for (c = caps()) translate(c[0]) cap(c[1], c[2]);
      for (l = KNOB_LEDS) translate(K(l)) pipe();
    }
  }
  translate([0, 0, lift * 1.6]) color("#333") for (k = KNOBS) translate(K(k)) knob();
}

module cut() {
  if (section) intersection() {
    children();
    translate([-50, K([0, 106]).y - 400, -50]) cube([400, 400, 100]);
  }
  else children();
}

cut() {
  if (part == "preview") preview(section ? 0 : 25);
  if (part == "assembled") preview(0);
  if (part == "base") base();
  if (part == "top") translate([BOARD.x, 0, top_z1]) rotate([0, 180, 0]) top_part();  // (turned over, not mirrored)
  if (part == "caps") caps_print();
  if (part == "knobs") knobs_print();
}

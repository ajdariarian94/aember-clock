// aember-clock: the case (OpenSCAD 2021+). All sizes in mm.
//
//   part = "front" | "back"         printable shells (laid flat for printing)
//        | "display" | "pi" | "speaker" | "amp" | "rtc" | "case-front"
//        | "case-back"              parts placed as assembled (cad/build.py)
//        | "assembly"               everything, for a quick look in OpenSCAD
//
// Axes: X = width, Y = depth (the screen faces -Y, at y = 0), Z = height.
// Two shells: the front (bezel + screen pocket) and the back (Pi Zero 2 W,
// speaker under a grille on top, vents, the power cable out of the bottom),
// joined by four M3x16 self-tapping screws from the back.
//
// Check before printing: the display's hole pattern (here the Pi HAT
// pattern of the common 3.5" 480x320 SPI displays) and its panel offset.

part = "assembly";
$fn = 48;

// ---- the parts inside --------------------------------------------------------
disp_pcb = [85.4, 56.2, 1.6];      // 3.5" 480x320 SPI display (Pi HAT size)
disp_panel = [77.0, 52.0, 4.2];    // glass + backlight, in front of the PCB
disp_panel_off = [5.8, 2.1];       // panel corner from the PCB's lower left
disp_view = [73.4, 49.0];          // visible area
disp_holes = [[3.5, 3.5], [61.5, 3.5], [3.5, 52.7], [61.5, 52.7]];

pi_pcb = [65, 30, 1.2];            // Raspberry Pi Zero 2 W
pi_holes = [[3.5, 3.5], [61.5, 3.5], [3.5, 26.5], [61.5, 26.5]];
pi_pwr_x = 54.0;                   // micro-USB PWR (from the PCB's left edge)

speaker_d = 28; speaker_h = 5.5;   // 28 mm, 3 W
amp = [17.8, 19.4, 3];             // MAX98357A I2S amplifier board
rtc = [14, 10, 4];                 // DS3231 mini

// ---- the case ------------------------------------------------------------------
W = 106; H = 78; D = 50;           // outside
Df = 15;                           // depth of the front shell
t = 2.4;                           // wall
r = 7;                             // corner radius (seen from the front)
lip = 3; lip_t = 1.4; gap = 0.25;  // the back shell's lip into the front
boss_d = 7.5; boss_inset = 7.5;
screw_pilot = 2.6; screw_clear = 3.4; screw_head = 6.2;

disp_x = (W - disp_pcb[0]) / 2;    // PCB position (x, z)
disp_z = (H - disp_pcb[1]) / 2;
view_x = disp_x + disp_panel_off[0] + (disp_panel[0] - disp_view[0]) / 2;
view_z = disp_z + disp_panel_off[1] + (disp_panel[1] - disp_view[1]) / 2;

pi_x = (W - pi_pcb[0]) / 2;
pi_z = t + 6;                      // above the floor, ports pointing down
standoff = 5;

boss_pos = [[boss_inset, boss_inset], [W - boss_inset, boss_inset],
            [boss_inset, H - boss_inset], [W - boss_inset, H - boss_inset]];

// A rounded rectangle (seen from the front) of w x h, d deep along +Y.
module rbox(w, h, d, rr) {
  translate([w / 2, 0, h / 2]) rotate([-90, 0, 0])
    linear_extrude(d) offset(rr) square([w - 2 * rr, h - 2 * rr], center = true);
}

module inner(d, extra = 0) {
  translate([t - extra, 0, t - extra])
    rbox(W - 2 * t + 2 * extra, H - 2 * t + 2 * extra, d, max(r - t + extra, 1));
}

// ---- front shell ---------------------------------------------------------------
module case_front() {
  difference() {
    union() {
      difference() {
        rbox(W, H, Df, r);
        translate([0, t, 0]) inner(Df);
      }
      // Screw bosses, display posts.
      for (p = boss_pos) translate([p[0], t, p[1]]) rotate([-90, 0, 0])
        cylinder(d = boss_d, h = Df - t - lip - gap);
      for (h = disp_holes)
        translate([disp_x + h[0], t, disp_z + h[1]]) rotate([-90, 0, 0])
          cylinder(d = 5, h = disp_panel[2]);
    }
    // The window, chamfered towards the front.
    translate([view_x, -0.01, view_z]) hull() {
      cube([disp_view[0], t + 0.02, disp_view[1]]);
      translate([-1.2, 0, -1.2]) cube([disp_view[0] + 2.4, 0.01, disp_view[1] + 2.4]);
    }
    // The panel's pocket behind the bezel.
    translate([disp_x + disp_panel_off[0] - 0.3, t - 0.8, disp_z + disp_panel_off[1] - 0.3])
      cube([disp_panel[0] + 0.6, 0.81, disp_panel[1] + 0.6]);
    for (p = boss_pos) translate([p[0], t + 1, p[1]]) rotate([-90, 0, 0])
      cylinder(d = screw_pilot, h = Df);
    for (h = disp_holes) translate([disp_x + h[0], t + 0.8, disp_z + h[1]])
      rotate([-90, 0, 0]) cylinder(d = 2.2, h = Df);
  }
}

// ---- back shell ----------------------------------------------------------------
module grille() {  // speaker holes on top
  for (ring = [0:3]) {
    n = ring == 0 ? 1 : ring * 6;
    for (i = [0:n - 1]) rotate([0, 0, i * 360 / n + ring * 15])
      translate([ring * 4.6, 0, 0]) cylinder(d = 2.8, h = 10, center = true);
  }
}

module case_back() {
  Db = D - Df;
  difference() {
    union() {
      difference() {
        translate([0, Df, 0]) rbox(W, H, Db, r);
        translate([0, Df - 0.01, 0]) inner(Db - t);
      }
      // The lip that slides into the front shell.
      difference() {
        translate([0, Df - lip, 0]) inner(lip + 0.01, -gap);
        translate([0, Df - lip - 0.01, 0]) inner(lip + 0.1, -gap - lip_t);
      }
      for (p = boss_pos) translate([p[0], Df - gap, p[1]]) rotate([-90, 0, 0])
        cylinder(d = boss_d, h = Db + gap - 0.01);
      // Pi standoffs on the back wall.
      for (h = pi_holes) translate([pi_x + h[0], D - t - standoff, pi_z + h[1]])
        rotate([-90, 0, 0]) cylinder(d = 5, h = standoff + 0.01);
      // Speaker ring under the grille.
      translate([W / 2, Df + Db / 2, H - t - 2]) difference() {
        cylinder(d = speaker_d + 4, h = 2);
        translate([0, 0, -1]) cylinder(d = speaker_d + 0.6, h = 4);
      }
    }
    for (p = boss_pos) {
      translate([p[0], Df - 1, p[1]]) rotate([-90, 0, 0]) cylinder(d = screw_clear, h = D);
      translate([p[0], D - 3, p[1]]) rotate([-90, 0, 0]) cylinder(d = screw_head, h = 4);
    }
    for (h = pi_holes) translate([pi_x + h[0], D - t - standoff - 1, pi_z + h[1]])
      rotate([-90, 0, 0]) cylinder(d = 2.2, h = standoff);
    translate([W / 2, Df + Db / 2, H - t / 2]) grille();
    // Vents in the back, low and high (warm air out at the top).
    for (row = [0, 1]) for (i = [0:7])
      translate([W / 2 - 28 + i * 8, D - t - 1, row == 0 ? 12 : H - 26])
        hull() {
          rotate([-90, 0, 0]) cylinder(d = 3, h = t + 2);
          translate([0, 0, 12]) rotate([-90, 0, 0]) cylinder(d = 3, h = t + 2);
        }
    // Power: micro-USB plug through the floor under the Pi's PWR port.
    translate([pi_x + pi_pwr_x - 6, D - t - standoff - pi_pcb[2] - 9, -1])
      cube([12, 9, t + 2]);
    // Recesses for four 8 mm rubber feet.
    for (x = [14, W - 14]) for (y = [Df + 6, D - 8])
      translate([x, y, -0.01]) cylinder(d = 8.4, h = 1);
  }
}

// ---- the parts, placed -------------------------------------------------------
module display() {
  translate([disp_x, t + disp_panel[2] - 0.8, disp_z]) {
    color([0.05, 0.35, 0.2]) cube([disp_pcb[0], disp_pcb[2], disp_pcb[1]]);
    // the 2x13 header on the back
    color([0.1, 0.1, 0.1]) translate([1, disp_pcb[2], disp_pcb[1] - 6])
      cube([33, 8.5, 5]);
  }
  color([0.08, 0.08, 0.1])
    translate([disp_x + disp_panel_off[0], t - 0.8, disp_z + disp_panel_off[1]])
      cube([disp_panel[0], disp_panel[2], disp_panel[1]]);
}

module pi() {
  y = D - t - standoff - pi_pcb[2];
  translate([pi_x, y, pi_z]) {
    color([0.1, 0.45, 0.2]) cube([pi_pcb[0], pi_pcb[2], pi_pcb[1]]);
    color([0.75, 0.75, 0.78]) {
      translate([12.4 - 4, -3, -1]) cube([8, 3, 4]);       // mini HDMI
      translate([41.4 - 4, -3, -1]) cube([8, 3, 3]);       // USB
      translate([pi_pwr_x - 4, -3, -1]) cube([8, 3, 3]);   // PWR
    }
    color([0.2, 0.2, 0.22]) translate([25, -1.5, 9]) cube([12, 1.5, 12]);  // SoC
  }
}

module speaker() {
  Db = D - Df;
  translate([W / 2, Df + Db / 2, H - t - speaker_h]) {
    color([0.25, 0.25, 0.27]) cylinder(d = speaker_d, h = speaker_h - 1);
    color([0.55, 0.55, 0.6]) translate([0, 0, speaker_h - 1]) cylinder(d = speaker_d - 2, h = 1);
  }
}

module amp_board() {
  color([0.1, 0.25, 0.55]) translate([12, D - t - amp[2], H - 30]) cube([amp[0], amp[2], amp[1]]);
}

module rtc_board() {
  color([0.1, 0.25, 0.55]) translate([W - 26, D - t - rtc[2], H - 28]) cube([rtc[0], rtc[2], rtc[1]]);
}

if (part == "front") rotate([90, 0, 0]) translate([0, -0, 0]) case_front();
else if (part == "back") rotate([-90, 0, 0]) translate([0, -D, 0]) case_back();
else if (part == "case-front") case_front();
else if (part == "case-back") case_back();
else if (part == "display") display();
else if (part == "pi") pi();
else if (part == "speaker") speaker();
else if (part == "amp") amp_board();
else if (part == "rtc") rtc_board();
else {
  color([0.16, 0.17, 0.19]) case_front();
  color([1.0, 0.54, 0.24]) case_back();
  display(); pi(); speaker(); amp_board(); rtc_board();
}

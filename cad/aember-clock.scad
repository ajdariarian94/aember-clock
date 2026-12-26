// aember-clock: the case (OpenSCAD 2021+). All sizes in mm.
//
//   part = "front" | "back"         printable shells (laid flat for printing)
//        | "display" | "pi" | "speaker" | "amp" | "rtc" | "case-front"
//        | "case-back"              parts placed as assembled (cad/build.py)
//        | "assembly"               everything, for a quick look in OpenSCAD
//
// Axes: X = width, Y = depth (the screen faces -Y, at y = 0), Z = height.
//
// The screen: Waveshare 5inch HDMI LCD (H), 800x480, capacitive touch, a
// glass front of 121 x 89.5 mm (visible 108 x 64.8). It has no mounting
// holes to rely on, so it is clamped: it lies in the front shell behind the
// bezel, and the back shell's lip presses on its rim (1 mm foam tape between).
// The lip is open at the sides for the screen's HDMI and USB connectors.
// Two shells: the front (bezel) and the back (Pi Zero 2 W on the back wall,
// speaker under a grille on top, vents, power cable out of the floor),
// joined by four M3x10 self-tapping screws: two from below, two from above,
// into blocks on the lip.
//
// Check before printing (README "Hardware"): the screen's outline,
// thickness, where its visible area sits on the glass, and its connectors.

part = "assembly";
$fn = 48;

// ---- the parts inside --------------------------------------------------------
panel = [121.0, 89.5, 2.0];        // the screen's glass front (w, h, thickness)
disp_view = [108.0, 64.8];         // visible area, centred on the glass
disp_body = [116.0, 84.0, 9.0];    // LCD + PCB behind the glass (w, h, depth)
disp_clear = 0.4;                  // around the glass in its pocket

pi_pcb = [65, 30, 1.2];            // Raspberry Pi Zero 2 W
pi_holes = [[3.5, 3.5], [61.5, 3.5], [3.5, 26.5], [61.5, 26.5]];
pi_pwr_x = 54.0;                   // micro-USB PWR (from the PCB's left edge)

speaker_d = 28; speaker_h = 5.5;   // 28 mm, 3 W
amp = [17.8, 19.4, 3];             // MAX98357A I2S amplifier board
rtc = [14, 10, 4];                 // DS3231 mini

// ---- the case ------------------------------------------------------------------
W = 128.0; H = 97.0; D = 55.0;     // outside
t = 2.4;                           // wall
r = 6;                             // corner radius (seen from the front)
foam = 1.0;                        // foam tape between the screen and the lip
module_d = 11.0;                   // glass + body, front to back
lip = 6; lip_t = 3.2; gap = 0.25;  // the back shell's lip into the front
Df = t + module_d + foam + lip;    // depth of the front shell
side_open = 50;                    // lip opening at the sides (connectors)
screw_pilot = 2.6; screw_clear = 3.4; screw_head = 6.2;
block = [9, lip, 6];               // screw blocks on the lip (x, y, z)
screw_x = [W / 2 - 38, W / 2 + 38];

panel_x = (W - panel[0]) / 2;      // the glass's position (x, z)
panel_z = (H - panel[1]) / 2;
view_x = (W - disp_view[0]) / 2;
view_z = (H - disp_view[1]) / 2;

pi_x = (W - pi_pcb[0]) / 2;
pi_z = t + 12;                     // above the floor, ports pointing down
standoff = 5;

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
      // Ledges that centre the glass (left/right, top/bottom).
      for (x = [t - 0.01, panel_x + panel[0] + disp_clear])
        translate([x, t, H / 2 - 15])
          cube([panel_x - disp_clear - t + 0.01, panel[2], 30]);
    }
    // The window, chamfered towards the front.
    translate([view_x, -0.01, view_z]) hull() {
      cube([disp_view[0], t + 0.02, disp_view[1]]);
      translate([-1.2, 0, -1.2]) cube([disp_view[0] + 2.4, 0.01, disp_view[1] + 2.4]);
    }
    // Screws from below and above, into the lip's blocks.
    for (x = screw_x) for (top = [0, 1]) {
      translate([x, Df - lip / 2, top ? H - t - 1 : -1])
        cylinder(d = screw_clear, h = t + 2);
      translate([x, Df - lip / 2, top ? H - 1.6 : -0.01])
        cylinder(d = screw_head, h = 1.61);
    }
    // Recesses for two 8 mm rubber feet (the back shell has the other two).
    for (x = [16, W - 16]) translate([x, 7, -0.01]) cylinder(d = 8.4, h = 1);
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

module lip_ring() {
  difference() {
    translate([0, Df - lip, 0]) inner(lip + 0.01, -gap);
    translate([0, Df - lip - 0.01, 0]) inner(lip + 0.1, -gap - lip_t);
    // Open at the sides for the screen's connectors.
    for (x = [-1, W - t - gap - lip_t - 1])
      translate([x, Df - lip - 1, H / 2 - side_open / 2])
        cube([t + gap + lip_t + 2, lip + 2, side_open]);
  }
  for (x = screw_x) for (top = [0, 1]) {
    z0 = top ? H - t - gap - lip_t - block[2] + 0.01 : t + gap + lip_t - 0.01;
    translate([x - block[0] / 2, Df - lip, z0]) cube(block);
    // A 45° ramp from the block to the shell's wall: the back shell prints
    // back wall down, and the block would hang in the air without it.
    reach = top ? H - t - z0 : z0 + block[2] - t;
    hull() {
      translate([x - block[0] / 2, Df - 0.01, top ? z0 : t - 0.01])
        cube([block[0], 0.01, reach + 0.01]);
      translate([x - block[0] / 2, Df + reach, top ? H - t - 0.01 : t - 0.01])
        cube([block[0], 0.01, 0.02]);
    }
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
      lip_ring();
      // Pi standoffs on the back wall.
      for (h = pi_holes) translate([pi_x + h[0], D - t - standoff, pi_z + h[1]])
        rotate([-90, 0, 0]) cylinder(d = 5, h = standoff + 0.01);
      // Speaker ring under the grille.
      translate([W / 2, Df + Db / 2, H - t - 2]) difference() {
        cylinder(d = speaker_d + 3, h = 2);
        translate([0, 0, -1]) cylinder(d = speaker_d + 0.6, h = 4);
      }
    }
    for (x = screw_x) for (top = [0, 1])
      translate([x, Df - lip / 2, top ? H - t - 12 : t])
        cylinder(d = screw_pilot, h = 12);
    for (h = pi_holes) translate([pi_x + h[0], D - t - standoff - 1, pi_z + h[1]])
      rotate([-90, 0, 0]) cylinder(d = 2.2, h = standoff);
    translate([W / 2, Df + Db / 2, H - t / 2]) grille();
    // Vents in the back, low and high (warm air out at the top).
    for (row = [0, 1]) for (i = [0:9])
      translate([W / 2 - 36 + i * 8, D - t - 1, row == 0 ? 8 : H - 24])
        hull() {
          rotate([-90, 0, 0]) cylinder(d = 3, h = t + 2);
          translate([0, 0, 12]) rotate([-90, 0, 0]) cylinder(d = 3, h = t + 2);
        }
    // Power: micro-USB plug through the floor under the Pi's PWR port.
    translate([pi_x + pi_pwr_x - 6, D - t - standoff - pi_pcb[2] - 9, -1])
      cube([12, 9, t + 2]);
    // Recesses for two 8 mm rubber feet (the front shell has the other two).
    for (x = [16, W - 16]) translate([x, D - 8, -0.01]) cylinder(d = 8.4, h = 1);
  }
}

// ---- the parts, placed -------------------------------------------------------
module display() {
  // glass, with the black border around the visible area
  color([0.05, 0.05, 0.06]) translate([panel_x, t, panel_z])
    cube([panel[0], panel[2], panel[1]]);
  // LCD and PCB behind it, with HDMI and USB on the back
  bx = (W - disp_body[0]) / 2; bz = (H - disp_body[1]) / 2;
  translate([bx, t + panel[2], bz]) {
    color([0.12, 0.12, 0.13]) cube([disp_body[0], disp_body[2] - 1.6, disp_body[1]]);
    color([0.05, 0.3, 0.15]) translate([0, disp_body[2] - 1.6, 0])
      cube([disp_body[0], 1.6, disp_body[1]]);
    color([0.75, 0.75, 0.78]) {
      translate([disp_body[0] - 16, disp_body[2], disp_body[1] / 2 - 8]) cube([15, 6, 5.5]);
      translate([disp_body[0] - 10, disp_body[2], disp_body[1] / 2 + 4]) cube([8, 3, 3]);
    }
  }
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
  color([0.1, 0.25, 0.55]) translate([14, D - t - amp[2], H - 34]) cube([amp[0], amp[2], amp[1]]);
}

module rtc_board() {
  color([0.1, 0.25, 0.55]) translate([W - 30, D - t - rtc[2], H - 30]) cube([rtc[0], rtc[2], rtc[1]]);
}

if (part == "front") rotate([90, 0, 0]) case_front();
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

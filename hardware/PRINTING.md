# Printing the case

Two parts, both already laid flat for printing, no supports needed:

| File | Lies on the bed with | Size (mm) | Plastic |
|---|---|---|---|
| `cad/stl/front.stl` | the front (bezel) down: the visible face comes out smooth | 128 x 97 x 20 | ~40 g |
| `cad/stl/back.stl` | the back wall down, the lip pointing up | 128 x 97 x 41 | ~85 g |

Together about 125 g: 3–4 € of filament, roughly 6–9 h on a common printer
at 0.2 mm layers (half that on a fast one). Any bed from 180 x 180 mm fits.

## Where to print

- **Own or a friend's printer**: the cheapest.
- **A FabLab / makerspace**: most German cities have one; you pay for
  material and sometimes a small fee, and someone there helps you slice.
- **Online**: upload the two STL files to a print service (Craftcloud,
  JLC3DP, Treatstock, or a local "3D-Druck Service"): about 15–35 € with
  shipping in PLA/PETG, a few days.

## Settings (any slicer: PrusaSlicer, Bambu Studio, Cura, OrcaSlicer)

| Setting | Value | Why |
|---|---|---|
| Material | PLA (easy) or PETG (warm/sunny places: PLA softens at ~55 °C) | |
| Layer height | 0.2 mm | |
| Walls / perimeters | 3 (= 1.2 mm with a 0.4 mm nozzle) | the walls are 2.4 mm: nearly solid, strong screw bosses |
| Top / bottom layers | 5 | |
| Infill | 20 % (gyroid or grid) | only the thick spots have any |
| Supports | **off** | the parts are drawn to print without (the screw blocks have 45° ramps) |
| Brim | 5 mm on the back part if your bed adheres poorly | it is tall and thin-walled |
| Colour | the 3D model shows a dark front and an orange back; any works | |

## Before printing both

Print the **front first** and check it against the **real screen** (the
case is drawn from Waveshare's spec sheet, not a measured part): the glass
must drop into the bezel with a little play and the visible area must sit
in the window. If it is off, change `panel`, `disp_view` or `module_d` in
`cad/aember-clock.scad`, run `aember cad`, print again; then the back.

## Putting it together

1. Stick 1 mm foam tape on the rim of the screen's back (top and bottom
   edge, where the lip presses).
2. Lay the screen face down into the front shell.
3. Screw the Pi onto the back shell's standoffs with 4× M2.5x5 screws (or
   melt/glue it if you have none), ports facing down; stick the amp and
   RTC on the back wall with double-sided tape; the speaker sits in the
   ring under the top grille (a dot of hot glue).
4. Connect the cables (`hardware/BOM.md`, "Wiring"), with the power cable
   through the slot in the floor.
5. Push the back shell's lip into the front shell and drive the four M3x10
   self-tapping screws: two from below, two from above. Don't overtighten
   (PLA strips).
6. Stick the four rubber feet into the recesses underneath.

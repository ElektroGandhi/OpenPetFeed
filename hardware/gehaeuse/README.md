# Case "Milow"

> **To be honest: a first draft.** Case 1.4.3 is printed, plugged together and stands next to the feeder
> (photos in the [README](../../README.md#in-real-life)). But the **mounts do not fit well and break easily**: pins
> had to be cut off, and some parts came out of the printer already broken. With glue it holds. What is written below
> about snap fits and plug-in joints describes the design, not the result.
>
> **A real release would need reworked mounts.** We most likely won't do that: the prototype is enough for us.
> **Anyone who wants to improve the case is very welcome.** The generator and all dimensions are here; hints and pull
> requests are welcome (see [CONTRIBUTING.md](../../CONTRIBUTING.md)).

Milow as a sitting cartoon tomcat modeled on the real Milow, about 13 cm tall, printed in **mixed mode**:

- **Multi-color at the bottom (AMS):** head and body sit on the same plate. In the lowest 22.4 mm (body from the bed,
  head from the neck seam to just above the tip of the nose) the AMS prints the details right into the skin (2 mm
  deep): beige whisker pads with dark rows of dots, a beige nose with a dark rim, a dark line to the mouth and the
  mouth line, a white chin with lower lip and throat, two dark cheek stripes, a black back of the head, white socks on
  the paws, dark stripes on legs and haunches, and a tail with nine narrow rings and a dark tip (it lies flat next to
  the feet).
- **Single color with plug-in parts at the top:** above that everything is dark brown. The large color areas are
  separate single-color parts: a black back cover with tiger points on the flanks, a black head cap with ears and three
  forehead stripes, two black glasses temples (3.2 mm, each a separate part), beige inner ears (they sit in the ears of
  the head cap), and a white blaze from the throat to the belly. They sit in pockets with 0.15 mm clearance and are
  held by pins (Ø 3 mm, three crush ribs) in holes of the base body. Plug them in, do not glue them.

Because both parts lie in the same layers, the details on the body cost no extra color changes. The brown plate takes
just under 11 h (251 changes); black, white and beige are single-color (2.3 h, 0.6 h and 0.2 h). The sunglasses are
all black: the glasses part carries the Waveshare display and is at the same time the whole glasses housing up to the
skin. The head no longer has a box there, only the plug-in slot with the snap grooves (up to 1.4.2 the box was printed
in brown and only hidden by a sleeve). All other joints snap together as before.

| Plate | Part | Print orientation | Supports |
|---|---|---|---|
| brown + AMS | Kater_Koerper (brown, black, white) | upright | normal supports from the build plate only (everything inside stays free) |
| brown + AMS | Kater_Kopf (brown, black, white, beige) | upright on the neck face | tree supports outside; blocked: neck socket, cable channel, cavity behind the display, glasses slot |
| black | Brille_Displaytraeger (with housing) | front down | none |
| black | USB_Halbschale_L, USB_Halbschale_R | parting face down | none |
| black | Rueckendecke (2.4 mm), Kopfkappe with ears (1.6 mm, 1.2 mm at the nape), Buegel_1, Buegel_2 (3.2 mm) | outside up | tree supports under the inside |
| white | Blaesse (2.4 mm) | outside up | tree supports under the inside |
| beige | Innenohr_1, Innenohr_2 (1.6 mm) | outside up | tree supports under the inside |

Part names: Kater_Koerper = body, Kater_Kopf = head, Brille_Displaytraeger = glasses/display carrier,
USB_Halbschale = USB half-shell, Rueckendecke = back cover, Kopfkappe = head cap, Buegel = temple, Blaesse = blaze,
Innenohr = inner ear.

**Plugging in:** every part has one direction (the pins show it). Back cover from behind, blaze from the front, head
cap from behind, then the temples from the side (one pin each in the middle) and the inner ears from the front into
the ears (one pin each, Ø 1.8 mm). The head cap reaches over the curve with its forehead stripes and the points on the
sides of the head: when you put it on, they flex open briefly (about 12 % of the area, free after about 6 mm of
travel). The temples do not flex: up to 1.4.1 they were part of the head cap, wrapped around the head when it was put
on, and broke off. Back cover and head cap start 0.2 mm above the AMS zone; below that the same area is already
printed in black.

![Preview](bilder/vorschau.png)
![Milow from all sides](bilder/streifen_vorschau.png)
![Exploded view](bilder/explosion.png)

## Files
| Folder | Contents |
|---|---|
| `3mf/` | Bambu Studio projects `Milow_P1S_<farbe>.3mf` for the **Bambu Lab P1S**, one plate per color (braun = brown with AMS, schwarz = black, weiss = white, beige; supports and blockers included, generated and sliced by Bambu Studio 02.08.02.61), and `Milow_Standard.3mf` (all parts with color materials for other slicers) |
| `stl/` | every part on its own, in print orientation |
| `bilder/` | views, exploded view with the plug-in parts, sections through snap fits, pockets and pins, insertion simulation |
| `generator/` | parametric model (Python) that everything is generated from |

## Snap fits
| Joint | Principle | Overlap | Strain¹ |
|---|---|---:|---:|
| glasses → head | 2 spring tongues with lugs, grooves in the head; a flat ramp at the front for pulling it off | 0.3 mm | 1.1 % |
| head → body | cross-slotted peg with a bead + 2 rigid cams (cannot twist) | 0.2 mm | 1.6 % |
| USB insert → body | 4 snap arms (top and bottom on each half), printed lengthwise, 60° latch face; release with a screwdriver at the lever notch | 0.45 mm | 1.35 % |
| board ↔ USB half-shells | the board edge sits 1.25 mm deep in the groove of both halves and aligns them; the tunnel holds them together | – | – |

¹ Bending beam 1.5·t·y/L², allowed for PLA snap fits about 2 %. The insertion simulation
(`generator/insertion_test.py`, picture `bilder/einsteck_simulation.png`) shows contact only while passing the lugs
and no stress in the end position.

**Wall thickness** (`generator/wall_check.py`, target ≥ 1.6 mm = 4 lines): head around the glasses slot and the
connector cavity ≥ 1.8 mm, outer wall around the neck socket ≥ 2.6 mm, peg around the cable channel ≥ 2.2 mm.

**Printed, but not as planned** (1.4.3, 2026-11-30): the dimensions are calculated and sliced with Bambu Studio. On
the real print, pins had to be cut off and parts glued, and some broke while printing (see above). The USB half-shells
(since 1.5.0) are not printed yet. If something is too tight or too loose, change the overlap in
`generator/build3.py` (`W_BUMP`, `BEAD`, hooks) and generate again.

## Dimensions that must match the electronics
- Display: Waveshare drawing 44.5 × 24.55 mm, 6.6 mm to the back of the board, standoffs 4 mm, hole pattern
  39 × 17.4 mm. The M2 holes are slots in height (±0.5 mm, covering 16.4…18.4 mm), 0.3 mm of air around the display.
  Values in `generator/catsdf.py` (`DISP_*`, `HOLE_*`).
- The board's USB-C: slot on both sides of the glasses (13 mm high). The cable fits when the glasses are pulled off.
- Micro-USB board 15 × 14 × 1.6 mm (15 mm at the socket edge), socket about 3 mm high, about 0.6 mm overhang.
  Since 3.1.1 a shoulder at the back on each side (1.5 mm, next to the cable exit) holds the board when a plug is
  pushed in (before, it slid inward into the cable chamber) (`PCB_*`, `REC_OVH` in `build3.py`). Solder the wires on
  directly. Behind the board is a cable chamber (1.0 cm³, enough for 5–10 cm of slack on 4 Dupont wires), exit
  8 × 4 mm, split.

**USB insert since 1.5.0: two half-shells.** The old cassette was printed lying on its top plate; its rails,
hold-downs and hooks stood upright and broke at the layer lines. Now each half lies on its parting face: groove,
chambers and snap arms lie in the layers, and the snap arms flex along the fibers. The body is unchanged, only the two
halves need reprinting (`3mf/Milow_P1S_schwarz_usb.3mf`, 0.3 h).
![USB half-shells](bilder/usb_halbschalen.png)
- Cable channel Ø 8 mm from the cavity behind the display through the neck into the body: only the bare wire ends go
  through, the Dupont sockets stay on the display.

## Generating again
```sh
cd generator
python3 -m venv ../.venv && ../.venv/bin/pip install -r requirements.txt
../.venv/bin/python build3.py ../out/parts3.pkl 0.35 61.5 ../out/cache.pkl   # model + snap parts (about 2 min)
../.venv/bin/python wall_check.py ../out/parts3.pkl                            # wall thickness
../.venv/bin/python insertion_test.py ../out/parts3.pkl ../bilder/einsteck_simulation.png
../.venv/bin/python sections3.py ../out/parts3.pkl ../bilder/schnitte.png
../.venv/bin/python export3.py ../out/parts3.pkl ../out                        # standard 3MF, STLs, previews (about 7 min)
```
Then copy `out/stl/*` to `stl/`, `out/Milow_Standard.3mf` to `3mf/` and the pictures to `bilder/`. Quick color
preview without meshing: `streifen_vorschau.py` (stripes in `catsdf.py`: `RUMPF_STREIFEN`, `SPINE_*`,
`STRIPE_WMUL`). Eyes in the case: `augen_im_gehaeuse.py`, title picture: `titelbild.py`.

**Bambu projects** (optional; needs the unpacked Bambu Studio AppImage under `$BAMBU_WORK/squashfs-root`):
```sh
export BAMBU_WORK=~/bambu-work PYTHON=../.venv/bin/python
sh bambu/build_all.sh ../out ../3mf       # build projects, slice, check colors and supports (about 3 min per printer)
sh bambu/render_views.sh ../3mf ../out/bambu_ansicht.png     # Bambu 3D view, needs a Wayland session
$PYTHON bambu/gcode_bild.py $BAMBU_WORK/fin_P1S_braun/plate_1.gcode ../bilder/gcode_farben_bambu_studio.png
```
For the body, `build_all.sh` sets normal supports from the build plate only (tree supports would grow through the
USB tunnel into the body), and tree supports for the head. It puts support blockers into every cavity of head and body
(`out/sperre/`, part type `support_blocker`) and then checks every support line in the G-code against these cavities
(`bambu/support_check.py`). The cavities are shaped so that their ceilings carry themselves (inside of the body
≥ 62° steep, blending smoothly into the cable channel) or print as short bridges (glasses slot 14 mm, connector cavity
22 mm, USB tunnel 10 mm). `make_stubs.sh` and `flatten_presets.py` set up the Bambu Studio command line (without
WebKit, complete profiles with AMS change G-code); `glxshim.c` + OSMesa allow the 3D view without a screen.

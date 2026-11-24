# Gehäuse „Milow“

Milow als sitzender Cartoon-Kater nach dem echten Milow, gedruckt mit vier Filamenten: karamellfarbenes Fell mit breiten
schwarzen Streifen und fast schwarzem Rücken, weißes Kinn, weiße Kehle und V-Latz, weiße Pfoten, beiges Bauchband,
beige Backen und Innenohren, schwarze Nase; innen ist alles schwarz (Karamell nur als 2-mm-Haut); alle Farbgrenzen fransen wie Fell aus; etwa 13 cm hoch – mit seinem schwarzen Streifen genau
auf der Wirbelsäule (am Kopf schmal, über dem Rücken breit, zum Schwanz wieder schmal). Die Sonnenbrille ist das
Waveshare-Display. Vier Teile, alle Verbindungen rasten (PLA), nichts wird geklebt:

| Teil | Druckausrichtung | Stützen |
|---|---|---|
| Kater_Koerper | aufrecht | normale Stützen nur vom Druckbett aus (innen bleibt alles frei) |
| Kater_Kopf | aufrecht auf der Halsfläche | Baumstützen außen (Kinn/Wangen); gesperrt: Halsbuchse, Kabelkanal, Hohlraum hinter dem Display, Brillenschacht |
| Brille_Displaytraeger | Front nach unten | keine |
| USB_Einsatz (schwarz, Rückenfarbe) | Deckplatte nach unten | keine |

![Vorschau](bilder/vorschau.png)
![Milow von allen Seiten](bilder/streifen_vorschau.png)
![Explosionsansicht](bilder/explosion.png)

## Dateien
| Ordner | Inhalt |
|---|---|
| `3mf/` | Bambu-Studio-Projekte für **X1C, P1S, A1** (4 Filamente mit Farbe, Stützen samt Sperren, von Bambu Studio 02.08.02.61 erzeugt und gesliced) und `Milow_Standard.3mf` (Standard-3MF mit Farbmaterialien für andere Slicer) |
| `stl/` | jedes Farbteil einzeln, in Druckposition (zusammen importieren = ein Objekt je Teil) |
| `bilder/` | Ansichten, Schnitte durch die Rastverbindungen, Einsteck-Simulation, Farben aus dem echten G-Code |
| `generator/` | parametrisches Modell (Python), aus dem alles erzeugt wird |

## Rastverbindungen
| Verbindung | Prinzip | Überdeckung | Dehnung¹ |
|---|---|---:|---:|
| Brille → Kopf | 2 federnde Zungen mit Nasen, Nuten im Kopf; vorn flache Rampe zum Abziehen | 0,3 mm | 1,1 % |
| Kopf → Körper | kreuzgeschlitzter Zapfen mit Wulst + 2 starre Nocken (verdrehsicher) | 0,2 mm | 1,6 % |
| USB-Einsatz → Körper | 2 Schnapphaken mit gerader Rastfläche; Lösen mit Schraubendreher über die Hebelkerbe | 0,6 mm | 0,7 % |
| Platine → USB-Einsatz | Schienen mit Niederhaltern + 2 Rastnasen | 0,35 mm | 0,8 % |

¹ Biegebalken 1,5·t·y/L², zulässig für PLA-Schnappverbindungen ca. 2 %. Die Einsteck-Simulation
(`generator/insertion_test.py`, Bild `bilder/einsteck_simulation.png`) zeigt: Kontakt nur beim Überfahren der Nasen,
Endlage spannungsfrei.

**Wandstärken** (`generator/wall_check.py`, Ziel ≥ 1,6 mm = 4 Linien): Kopf um Brillenschacht und Stecker-Hohlraum
≥ 1,8 mm, Außenwand um die Halsbuchse ≥ 2,6 mm, Zapfen um den Kabelkanal ≥ 2,2 mm.

**Noch nicht gedruckt.** Alle Maße sind gerechnet und mit Bambu Studio gesliced, aber nicht am echten Druck geprüft.
Sitzt etwas zu stramm oder zu locker, die Überdeckung in `generator/build3.py` ändern (`W_BUMP`, `BEAD`, Haken) und
neu erzeugen.

## Maße, die zur Elektronik passen müssen
- Display: Waveshare-Zeichnung 44,5 × 24,55 mm, 6,6 mm bis zur Platinenrückseite, Abstandsbolzen 4 mm,
  Lochbild 39 × 17,4 mm; die M2-Löcher sind in der Höhe Langlöcher (±0,5 mm, deckt 16,4…18,4 mm ab), 0,3 mm Luft
  rund ums Display. Werte in `generator/catsdf.py` (`DISP_*`, `HOLE_*`).
- USB-C des Boards: Schlitz an beiden Seiten der Brille (13 mm hoch) – Kabel passt, wenn die Brille abgezogen ist.
- Micro-USB-Platine 13,5 × 16 × 1,6 mm, Buchse ca. 3 mm hoch, ca. 0,6 mm Überstand (`PCB_*`, `REC_OVH` in
  `build3.py`). Kabel direkt anlöten – eine gerade Stiftleiste auf dieser Platine passt nicht in den Einsatz.
- Kabelkanal Ø 8 mm vom Hohlraum hinter dem Display durch den Hals bis in den Körper: es gehen nur die offenen
  Kabelenden hindurch, die Dupont-Buchsen bleiben am Display.

## Neu erzeugen
```sh
cd generator
python3 -m venv ../.venv && ../.venv/bin/pip install -r requirements.txt
../.venv/bin/python build3.py ../out/parts3.pkl 0.35 61.5 ../out/cache.pkl   # Modell + Rastteile (ca. 2 min)
../.venv/bin/python wall_check.py ../out/parts3.pkl                            # Wandstärken
../.venv/bin/python insertion_test.py ../out/parts3.pkl ../bilder/einsteck_simulation.png
../.venv/bin/python sections3.py ../out/parts3.pkl ../bilder/schnitte.png
../.venv/bin/python export3.py ../out/parts3.pkl ../out                        # Standard-3MF, STLs, Vorschauen (ca. 7 min)
```
Danach `out/stl/*` nach `stl/`, `out/Milow_Standard.3mf` nach `3mf/`, die Bilder
nach `bilder/`. Schnelle Farbvorschau ohne Meshing: `streifen_vorschau.py` (Streifen in `catsdf.py`:
`RUMPF_STREIFEN`, `SPINE_*`, `STRIPE_WMUL`). Augen im Gehäuse: `augen_im_gehaeuse.py`, Titelbild: `titelbild.py`.

**Bambu-Projekte** (optional; braucht das entpackte Bambu-Studio-AppImage unter `$BAMBU_WORK/squashfs-root`):
```sh
export BAMBU_WORK=~/bambu-work PYTHON=../.venv/bin/python
sh bambu/build_all.sh ../out ../3mf       # Projekte bauen, slicen, Farben und Stützen prüfen (je Drucker ~3 min)
sh bambu/render_views.sh ../3mf ../out/bambu_ansicht.png     # Bambu-3D-Ansicht, braucht eine Wayland-Sitzung
$PYTHON bambu/gcode_bild.py $BAMBU_WORK/fin_X1C/plate_1.gcode ../bilder/gcode_farben_bambu_studio.png
```
`build_all.sh` setzt für den Körper normale Stützen nur vom Druckbett (Baumstützen würden durch den USB-Tunnel in
den Körper wachsen), für den Kopf Baumstützen, legt in Kopf und Körper Stützensperren in alle Innenräume
(`out/sperre/`, Teiltyp `support_blocker`) und prüft danach im G-Code jede Stützlinie gegen diese Räume
(`bambu/support_check.py`). Die Innenräume sind so geformt, dass ihre Decken sich selbst tragen (Innenraum des Körpers
≥ 62° steil, glatt in den Kabelkanal übergehend) oder als kurze Brücken drucken (Brillenschacht 14 mm,
Stecker-Hohlraum 22 mm, USB-Tunnel 10 mm). `make_stubs.sh` und `flatten_presets.py` richten die Kommandozeile von Bambu
Studio ein (ohne WebKit, vollständige Profile mit AMS-Wechsel-G-Code); `glxshim.c` + OSMesa erlauben die
3D-Ansicht ohne Bildschirm.

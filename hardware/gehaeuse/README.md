# Gehäuse „Milow“

> **Ehrlich gesagt: ein erster Entwurf, der so nicht wirklich funktioniert.** Das Gehäuse 1.4.3 ist gedruckt und
> steht neben dem Napf (Fotos im [README](../../README.md#so-sieht-er-in-echt-aus)), aber es **hält nur mit Kleber**:
> Stifte mussten abgeschnitten werden, Rast- und Steckverbindungen greifen nicht wie geplant, und einige Teile kamen
> schon gebrochen aus dem Drucker. Alles, was unten über Rastungen und Steckverbindungen steht, beschreibt den Entwurf,
> nicht das Ergebnis.
>
> **Für ein echtes Release müsste das Gehäuse überarbeitet werden.** Das haben wir voraussichtlich nicht vor: Der
> geklebte Prototyp reicht uns. **Wer das Gehäuse verbessern möchte, ist herzlich willkommen.** Generator und Maße
> liegen hier; Hinweise und Pull-Requests gern (siehe [CONTRIBUTING.md](../../CONTRIBUTING.md)).

Milow als sitzender Cartoon-Kater nach dem echten Milow, etwa 13 cm hoch, im **Mischdruck**:

- **Unten mehrfarbig (AMS):** Kopf und Körper liegen auf derselben Platte. In den unteren 22,4 mm (Körper ab dem Bett,
  Kopf ab der Halsnaht, knapp über die Nasenspitze) druckt das AMS die Details direkt in die Haut (2 mm tief): beige
  Schnurrhaarpolster mit dunklen Punktreihen, beige Nase mit dunklem Rand, dunkler Strich zum Mund und Mundlinie, weißes
  Kinn mit Unterlippe und Kehle, zwei dunkle Wangenstreifen, schwarzer Hinterkopf, weiße Socken an den Pfoten, dunkle
  Bein- und Keulenstreifen, ein Schwanz mit neun schmalen Ringen und dunkler Spitze (liegt flach neben den Füßen).
- **Oben einfarbig mit Steckteilen:** darüber ist alles dunkelbraun; die großen Farbflächen sind eigene, einfarbige
  Teile – schwarze Rückendecke mit Tigerzacken an den Flanken, schwarze Kopfkappe mit Ohren und drei Stirnstreifen,
  zwei schwarze Brillenbügel (3,2 mm, je ein eigenes Teil), beige Innenohren (stecken in den Ohren der Kopfkappe), weiße Blässe von der Kehle bis
  zum Bauch. Sie sitzen in 0,15 mm weiten Taschen und halten mit Stiften (Ø 3 mm, drei
  Quetschrippen) in Bohrungen des Grundkörpers – einstecken, nicht kleben.

Weil beide Teile in denselben Schichten liegen, kosten die Details am Körper keine zusätzlichen Farbwechsel. Die
braune Platte dauert knapp 11 h (251 Wechsel), Schwarz, Weiß und Beige sind einfarbig (2,3 h, 0,6 h und 0,2 h). Die
Sonnenbrille ist ganz schwarz: Das Brillenteil trägt das Waveshare-Display und ist zugleich das ganze Brillengehäuse bis
an die Haut. Der Kopf hat dort keinen Kasten mehr, nur den Steckschacht mit den Rastnuten (bis 1.4.2 war der Kasten
braun gedruckt und nur von einer Manschette verdeckt). Alle übrigen Verbindungen rasten wie bisher.

| Platte | Teil | Druckausrichtung | Stützen |
|---|---|---|---|
| braun + AMS | Kater_Koerper (braun, schwarz, weiß) | aufrecht | normale Stützen nur vom Druckbett aus (innen bleibt alles frei) |
| braun + AMS | Kater_Kopf (braun, schwarz, weiß, beige) | aufrecht auf der Halsfläche | Baumstützen außen; gesperrt: Halsbuchse, Kabelkanal, Hohlraum hinter dem Display, Brillenschacht |
| schwarz | Brille_Displaytraeger (mit Gehäuse) | Front nach unten | keine |
| schwarz | USB_Halbschale_L, USB_Halbschale_R | Trennfläche nach unten | keine |
| schwarz | Rueckendecke (2,4 mm), Kopfkappe mit Ohren (1,6 mm, im Nacken 1,2 mm), Buegel_1, Buegel_2 (3,2 mm) | Außenseite oben | Baumstützen unter der Innenseite |
| weiß | Blaesse (2,4 mm) | Außenseite oben | Baumstützen unter der Innenseite |
| beige | Innenohr_1, Innenohr_2 (1,6 mm) | Außenseite oben | Baumstützen unter der Innenseite |

**Einstecken:** jedes Teil hat eine Richtung (die Stifte zeigen sie an) – Rückendecke von hinten, Blässe von vorn,
Kopfkappe von hinten, danach die Bügel von der Seite (je ein Stift in der Mitte) und die Innenohren von vorn in die
Ohren (je ein Stift Ø 1,8 mm). Die Kopfkappe greift mit den Stirnstreifen und den Zacken an den Kopfseiten über die
Rundung: beim Aufsetzen federn sie kurz auf (etwa 12 % der Fläche, nach etwa 6 mm Weg frei). Die Bügel federn nicht:
Bis 1.4.1 waren sie Teil der Kopfkappe, griffen beim Aufsetzen um den Kopf und brachen ab. Rückendecke und Kopfkappe beginnen 0,2 mm über
der AMS-Zone; darunter ist dieselbe Fläche schon schwarz gedruckt.

![Vorschau](bilder/vorschau.png)
![Milow von allen Seiten](bilder/streifen_vorschau.png)
![Explosionsansicht](bilder/explosion.png)

## Dateien
| Ordner | Inhalt |
|---|---|
| `3mf/` | Bambu-Studio-Projekte `Milow_P1S_<farbe>.3mf` für den **Bambu Lab P1S**, je eine Platte pro Farbe (braun mit AMS, schwarz, weiss, beige; Stützen samt Sperren, von Bambu Studio 02.08.02.61 erzeugt und gesliced) und `Milow_Standard.3mf` (alle Teile mit Farbmaterialien für andere Slicer) |
| `stl/` | jedes Teil einzeln, in Druckausrichtung |
| `bilder/` | Ansichten, Explosionsansicht mit den Steckteilen, Schnitte durch Rastverbindungen, Taschen und Stifte, Einsteck-Simulation |
| `generator/` | parametrisches Modell (Python), aus dem alles erzeugt wird |

## Rastverbindungen
| Verbindung | Prinzip | Überdeckung | Dehnung¹ |
|---|---|---:|---:|
| Brille → Kopf | 2 federnde Zungen mit Nasen, Nuten im Kopf; vorn flache Rampe zum Abziehen | 0,3 mm | 1,1 % |
| Kopf → Körper | kreuzgeschlitzter Zapfen mit Wulst + 2 starre Nocken (verdrehsicher) | 0,2 mm | 1,6 % |
| USB-Einsatz → Körper | 4 Rastarme (oben und unten je Hälfte), längs gedruckt, Rastfläche 60°; Lösen mit Schraubendreher über die Hebelkerbe | 0,45 mm | 1,35 % |
| Platine ↔ USB-Halbschalen | Platinenkante liegt 1,25 mm tief in der Nut beider Hälften und richtet sie aus; der Tunnel hält sie zusammen | – | – |

¹ Biegebalken 1,5·t·y/L², zulässig für PLA-Schnappverbindungen ca. 2 %. Die Einsteck-Simulation
(`generator/insertion_test.py`, Bild `bilder/einsteck_simulation.png`) zeigt: Kontakt nur beim Überfahren der Nasen,
Endlage spannungsfrei.

**Wandstärken** (`generator/wall_check.py`, Ziel ≥ 1,6 mm = 4 Linien): Kopf um Brillenschacht und Stecker-Hohlraum
≥ 1,8 mm, Außenwand um die Halsbuchse ≥ 2,6 mm, Zapfen um den Kabelkanal ≥ 2,2 mm.

**Gedruckt, aber nicht wie geplant** (1.4.3, 30.11.2026): Die Maße sind gerechnet und mit Bambu Studio gesliced. Am
echten Druck mussten Stifte abgeschnitten und Teile geklebt werden, einige brachen schon beim Drucken (siehe oben).
Die USB-Halbschalen (seit 1.5.0) sind noch nicht gedruckt. Sitzt etwas zu stramm oder zu locker, die Überdeckung in `generator/build3.py` ändern (`W_BUMP`, `BEAD`, Haken) und
neu erzeugen.

## Maße, die zur Elektronik passen müssen
- Display: Waveshare-Zeichnung 44,5 × 24,55 mm, 6,6 mm bis zur Platinenrückseite, Abstandsbolzen 4 mm,
  Lochbild 39 × 17,4 mm; die M2-Löcher sind in der Höhe Langlöcher (±0,5 mm, deckt 16,4…18,4 mm ab), 0,3 mm Luft
  rund ums Display. Werte in `generator/catsdf.py` (`DISP_*`, `HOLE_*`).
- USB-C des Boards: Schlitz an beiden Seiten der Brille (13 mm hoch) – Kabel passt, wenn die Brille abgezogen ist.
- Micro-USB-Platine 15 × 14 × 1,6 mm (15 mm an der Buchsenkante), Buchse ca. 3 mm hoch, ca. 0,6 mm Überstand.
  Seit 3.1.1 hält hinten je eine Schulter (1,5 mm, neben dem Kabelabgang) die Platine, wenn ein Stecker eingesteckt wird
  (vorher rutschte sie nach innen in die Kabelkammer)
  (`PCB_*`, `REC_OVH` in `build3.py`). Kabel direkt anlöten. Hinter der Platine eine Kabelkammer (1,0 cm³, reicht für
  5–10 cm Reserve von 4 Dupont-Kabeln), Ausgang 8 × 4 mm, geteilt.

**USB-Einsatz seit 1.5.0: zwei Halbschalen.** Die alte Kassette lag beim Druck mit der Deckplatte auf dem Bett; ihre
Schienen, Niederhalter und Haken standen senkrecht und brachen an den Schichtgrenzen. Jetzt liegt jede Hälfte auf ihrer
Trennfläche: Nut, Kammern und Rastarme liegen in den Schichten, die Rastarme federn längs der Fasern. Der Körper ist
unverändert, nachgedruckt werden nur die zwei Hälften (`3mf/Milow_P1S_schwarz_usb.3mf`, 0,3 h).
![USB-Halbschalen](bilder/usb_halbschalen.png)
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
$PYTHON bambu/gcode_bild.py $BAMBU_WORK/fin_P1S_braun/plate_1.gcode ../bilder/gcode_farben_bambu_studio.png
```
`build_all.sh` setzt für den Körper normale Stützen nur vom Druckbett (Baumstützen würden durch den USB-Tunnel in
den Körper wachsen), für den Kopf Baumstützen, legt in Kopf und Körper Stützensperren in alle Innenräume
(`out/sperre/`, Teiltyp `support_blocker`) und prüft danach im G-Code jede Stützlinie gegen diese Räume
(`bambu/support_check.py`). Die Innenräume sind so geformt, dass ihre Decken sich selbst tragen (Innenraum des Körpers
≥ 62° steil, glatt in den Kabelkanal übergehend) oder als kurze Brücken drucken (Brillenschacht 14 mm,
Stecker-Hohlraum 22 mm, USB-Tunnel 10 mm). `make_stubs.sh` und `flatten_presets.py` richten die Kommandozeile von Bambu
Studio ein (ohne WebKit, vollständige Profile mit AMS-Wechsel-G-Code); `glxshim.c` + OSMesa erlauben die
3D-Ansicht ohne Bildschirm.

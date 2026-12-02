# Stückliste

## Elektronik

| Anz. | Teil | Hinweise |
|---:|---|---|
| 1 | **Waveshare ESP32-C6-Touch-LCD-1.47** | ESP32-C6FH8, 8 MB Flash, 1,47"-Display 172×320 (JD9853), Touch AXS5106L. Die Version mit Touch und den 4 M2-Messing-Abstandsbolzen (4 mm) auf der Rückseite |
| 1 | Stiftleiste 2,54 mm, 1×11 | mindestens an der Reihe mit VBUS/GND einlöten, Stifte nach hinten |
| 4 | Schraube M2 × 4, Zylinderkopf (DIN 912 / ISO 4762, Kopf ≤ 4 mm Ø) | Display in den Brillen-Träger schrauben (in die Abstandsbolzen); M2 × 5 geht auch |
| 1 | Micro-USB-Buchsenplatine 15 × 14 mm (15 mm Buchsenkante), 5-polig (VBUS, D−, D+, ID, GND), **ohne Stiftleiste** | Stromanschluss am Schwanzansatz, liegt zwischen den zwei USB-Halbschalen; Kabel direkt anlöten |
| 2–4 | Dupont-Kabel **Buchse auf offenes Ende**, ca. 20 cm | VBUS und GND vom Board zur Micro-USB-Platine, für Daten dazu D+ und D−. Ersatz: Buchse/Buchse, ein Ende abschneiden und abisolieren |
| 1 | USB-Netzteil 5 V, ≥ 1 A, mit Micro-USB-Kabel | Dauerbetrieb; 1 A reicht mit Reserve für WLAN-Spitzen |
| 1 | USB-C-Kabel | nur zum Flashen |
| – | **SurePet Feeder Connect** (vorhanden) | geprüft mit Hardware 12 / Firmware 406. Der Original-Hub wird nicht gebraucht |

## Druck (Gehäuse „Milow“)

Vier Druckplatten (Bambu PLA, Bambu Lab P1S). Nur die braune Platte braucht das AMS: Kopf und Körper sind in den
unteren 22,4 mm mehrfarbig (Schnauze, Nase, Kinn, Wangenstreifen, Pfoten, Schwanz), darüber einfarbig braun mit
Steckteilen. Schwarz, Weiß und Beige sind einfarbige Platten ohne Farbwechsel.

| Platte | Filament | Teile | Druckzeit P1S¹ | Menge¹ |
|---|---|---|---:|---:|
| braun (AMS, 4 Spulen) | Matte Dark Brown `#7D6556` + Schwarz, Weiß, Beige | Kater-Körper, Kater-Kopf | ≈ 10,5 h | ≈ 112 g braun, je ≈ 20 g schwarz / weiß, ≈ 28 g beige |
| schwarz | Matte Charcoal `#000000` | Brille mit Gehäuse, Kopfkappe mit Ohren, zwei Bügel, Rückendecke, zwei USB-Halbschalen | ≈ 2,4 h | ≈ 38 g |
| schwarz, nur USB | Matte Charcoal `#000000` | nur die zwei USB-Halbschalen (`Milow_P1S_schwarz_usb.3mf`, zum Nachdrucken) | ≈ 0,3 h | ≈ 4 g |
| weiß | Matte Ivory White `#FFFFFF` | Blässe | ≈ 0,6 h | ≈ 6 g |
| beige | Basic Beige `#F7E6DE` | zwei Innenohren | ≈ 0,2 h | ≈ 1 g |

Beige: Basic Beige `#F7E6DE` (Schnurrhaarpolster, Nase und die zwei Innenohren).

¹ Aus dem Slicer (Bambu Studio 02.08.02.61, 0,2-mm-Schichten). Die braune Platte hat 251 Farbwechsel; die Mengen von
Schwarz, Weiß und Beige dort sind überwiegend Spülung und Reinigungsturm (gedruckt werden nur je 2 bis 6 g). Kein Druck dauert länger als 11 h; die Platten lassen sich auf verschiedene Tage verteilen.

## Werkzeug
- Lötkolben (Stiftleiste am Board, Kabel an der Micro-USB-Platine), Seitenschneider, Abisolierzange
- Innensechskant-Schlüssel 1,5 mm (für M2-Zylinderkopfschrauben) bzw. passender Schraubendreher
- Pinzette (Kabel durch den Körper ziehen), kleiner Flachschraubendreher (USB-Einsatz wieder lösen)
- Rechner mit USB zum Flashen (nur `esptool` für die fertige Firmware, oder ESP-IDF 5.5 zum Selbstbauen)

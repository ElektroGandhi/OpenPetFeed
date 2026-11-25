# Stückliste

## Elektronik

| Anz. | Teil | Hinweise |
|---:|---|---|
| 1 | **Waveshare ESP32-C6-Touch-LCD-1.47** | ESP32-C6FH8, 8 MB Flash, 1,47"-Display 172×320 (JD9853), Touch AXS5106L. Die Version mit Touch und den 4 M2-Messing-Abstandsbolzen (4 mm) auf der Rückseite |
| 1 | Stiftleiste 2,54 mm, 1×11 | mindestens an der Reihe mit VBUS/GND einlöten, Stifte nach hinten |
| 4 | Schraube M2 × 4, Zylinderkopf (DIN 912 / ISO 4762, Kopf ≤ 4 mm Ø) | Display in den Brillen-Träger schrauben (in die Abstandsbolzen); M2 × 5 geht auch |
| 1 | Micro-USB-Buchsenplatine 13,5 × 16 mm, 5-polig (VBUS, D−, D+, ID, GND), **ohne Stiftleiste** | Stromanschluss am Schwanzansatz, rastet in den USB-Einsatz; Kabel direkt anlöten |
| 2 | Dupont-Kabel **Buchse auf offenes Ende**, ca. 20 cm | VBUS und GND vom Board zur Micro-USB-Platine. Ersatz: Buchse/Buchse, ein Ende abschneiden und abisolieren |
| 1 | USB-Netzteil 5 V, ≥ 1 A, mit Micro-USB-Kabel | Dauerbetrieb; 1 A reicht mit Reserve für WLAN-Spitzen |
| 1 | USB-C-Kabel | nur zum Flashen |
| – | **SurePet Feeder Connect** (vorhanden) | geprüft mit Hardware 12 / Firmware 406. Der Original-Hub wird nicht gebraucht |

## Druck (Gehäuse „Milow“)

Vier Druckplatten, je eine Farbe – kein Farbwechsel, kein AMS nötig (Bambu PLA):

| Platte | Filament | Teile | Druckzeit P1S/X1C¹ | Menge¹ |
|---|---|---|---:|---:|
| braun | Matte Dark Brown `#7D6556` | Kater-Körper, Kater-Kopf | ≈ 3,0 h | ≈ 81 g |
| schwarz | Matte Charcoal `#000000` | Rückendecke, Kopfkappe mit Ohren, Brille, USB-Einsatz | ≈ 2,3 h | ≈ 33 g |
| weiß | Matte Ivory White `#FFFFFF` | Blässe, Kinn, 2 Pfoten-Teile | ≈ 1,0 h | ≈ 13 g |
| beige | Basic Beige `#F7E6DE` | Nase | ≈ 0,1 h | < 1 g |

¹ Aus dem Slicer (Bambu Studio 02.08.02.61, 0,2-mm-Schichten). Zusammen ≈ 6,4 h und ≈ 128 g (A1: 3,6 h / 2,6 h /
1,1 h / 0,2 h, zusammen ≈ 7,5 h); die Platten lassen sich auf verschiedene Tage verteilen.

## Werkzeug
- Lötkolben (Stiftleiste am Board, Kabel an der Micro-USB-Platine), Seitenschneider, Abisolierzange
- Innensechskant-Schlüssel 1,5 mm (für M2-Zylinderkopfschrauben) bzw. passender Schraubendreher
- Pinzette (Kabel durch den Körper ziehen), kleiner Flachschraubendreher (USB-Einsatz wieder lösen)
- Rechner mit USB zum Flashen (nur `esptool` für die fertige Firmware, oder ESP-IDF 5.5 zum Selbstbauen)

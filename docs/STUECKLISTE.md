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

Drei Druckplatten (Bambu PLA). Die braune Platte braucht das AMS: Kopf und Körper sind in den unteren 22,4 mm
mehrfarbig (Schnauze, Nase, Kinn, Wangenstreifen, Pfoten, Schwanz), darüber einfarbig braun mit Steckteilen.
Die Steckteil-Platte nutzt das AMS ebenfalls, druckt aber ein Teil nach dem anderen (nur drei Farbwechsel, kein
Spülabfall). Die Kopfkappe ist zu hoch dafür und hat eine eigene schwarze Platte.

| Platte | Filament | Teile | Druckzeit P1S/X1C¹ | Menge¹ |
|---|---|---|---:|---:|
| braun (AMS, 4 Spulen) | Matte Dark Brown `#7D6556` + Schwarz, Weiß, Beige | Kater-Körper, Kater-Kopf | ≈ 10,6 h | ≈ 115 g braun, je ≈ 20 g schwarz / weiß, ≈ 28 g beige |
| Steckteile (AMS, nacheinander) | Schwarz, Weiß, Beige | Rückendecke, Brille mit Manschette, zwei Bügel, USB-Einsatz (schwarz); Blässe (weiß); zwei Innenohren (beige) | ≈ 2,1 h | ≈ 22 g schwarz, ≈ 6 g weiß, ≈ 1 g beige |
| schwarz | Matte Charcoal `#000000` | Kopfkappe mit Ohren | ≈ 1,1 h | ≈ 14 g |

Beige: Basic Beige `#F7E6DE` (Schnurrhaarpolster, Nase und die zwei Innenohren).

¹ Aus dem Slicer (Bambu Studio 02.08.02.61, 0,2-mm-Schichten). Die braune Platte hat 250 Farbwechsel; die Mengen von
Schwarz, Weiß und Beige dort sind überwiegend Spülung und Reinigungsturm (gedruckt werden nur je 2 bis 6 g). A1: 10,7 h /
2,4 h / 1,3 h. Kein Druck dauert länger als 11 h; die Platten lassen sich auf verschiedene Tage verteilen.

## Werkzeug
- Lötkolben (Stiftleiste am Board, Kabel an der Micro-USB-Platine), Seitenschneider, Abisolierzange
- Innensechskant-Schlüssel 1,5 mm (für M2-Zylinderkopfschrauben) bzw. passender Schraubendreher
- Pinzette (Kabel durch den Körper ziehen), kleiner Flachschraubendreher (USB-Einsatz wieder lösen)
- Rechner mit USB zum Flashen (nur `esptool` für die fertige Firmware, oder ESP-IDF 5.5 zum Selbstbauen)

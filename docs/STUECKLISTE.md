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

| Filament (PLA) | Farbe | Menge X1C/P1S¹ | Menge A1¹ |
|---|---|---:|---:|
| 1 | dunkelbraun `#7D6556` – Bambu PLA Matte Dark Brown (Grundfell) | ≈ 160 g | ≈ 132 g |
| 2 | schwarz `#000000` – Bambu PLA Matte Charcoal (Streifen, Brille, USB-Klappe) | ≈ 78 g | ≈ 76 g |
| 3 | karamell `#AE835B` – Bambu PLA Matte Caramel (Backen, Bauch) | ≈ 41 g | ≈ 37 g |
| 4 | weiß `#FFFFFF` – Bambu PLA Matte Ivory White (Latz, Kinn, Pfoten) | ≈ 58 g | ≈ 49 g |
| 5 | beige `#F7E6DE` – Bambu PLA Basic Beige (Nase, Innenohren) | ≈ 47 g | ≈ 40 g |

¹ Aus dem Slicer (Bambu Studio 02.08.02.61) inklusive Spülmengen beim Farbwechsel – das Modell selbst braucht
deutlich weniger. Druckzeit ca. 27 h (A1: 26 h), 775 Farbwechsel. Vor dem Druck die Restmengen der Spulen prüfen
(vor allem Schwarz: ≈ 78 g). Optional: Stütz-Trennfilament als Kontaktschicht
unter Kinn/Wangen des Kopfes.

Gedruckte Teile: Kater-Körper, Kater-Kopf, Brille (Display-Träger, schwarz), USB-Einsatz (schwarz wie der Rücken). Alle Verbindungen
rasten ein, es wird nichts geklebt.

## Werkzeug
- Lötkolben (Stiftleiste am Board, Kabel an der Micro-USB-Platine), Seitenschneider, Abisolierzange
- Innensechskant-Schlüssel 1,5 mm (für M2-Zylinderkopfschrauben) bzw. passender Schraubendreher
- Pinzette (Kabel durch den Körper ziehen), kleiner Flachschraubendreher (USB-Einsatz wieder lösen)
- Rechner mit USB zum Flashen (nur `esptool` für die fertige Firmware, oder ESP-IDF 5.5 zum Selbstbauen)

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

## Druck (Gehäuse „Cool Cat“)

| Filament (PLA) | Farbe | Menge X1C/P1S¹ | Menge A1¹ |
|---|---|---:|---:|
| 1 | braun `#7A4A23` | ≈ 150 g | ≈ 120 g |
| 2 | schwarz `#161616` | ≈ 70 g | ≈ 67 g |
| 3 | beige `#E8D3A8` | ≈ 102 g | ≈ 90 g |
| 4 | weiß `#F4F4F2` | ≈ 14 g | ≈ 12 g |
| 5 | rot `#C81E1E` | ≈ 11 g | ≈ 10 g |

¹ Aus dem Slicer (Bambu Studio 02.09.01.70) inklusive Spülmengen beim Farbwechsel – das Modell selbst braucht
deutlich weniger. Druckzeit ca. 24 h (A1: 23 h), 694 Farbwechsel. Optional: Stütz-Trennfilament als Kontaktschicht
unter Kinn/Wangen des Kopfes.

Gedruckte Teile: Kater-Körper, Kater-Kopf, Brille (Display-Träger, schwarz), USB-Einsatz. Alle Verbindungen
rasten ein, es wird nichts geklebt.

## Werkzeug
- Lötkolben (Stiftleiste am Board, Kabel an der Micro-USB-Platine), Seitenschneider, Abisolierzange
- Innensechskant-Schlüssel 1,5 mm (für M2-Zylinderkopfschrauben) bzw. passender Schraubendreher
- Pinzette (Kabel durch den Körper ziehen), kleiner Flachschraubendreher (USB-Einsatz wieder lösen)
- Rechner mit USB zum Flashen (nur `esptool` für die fertige Firmware, oder ESP-IDF 5.5 zum Selbstbauen)

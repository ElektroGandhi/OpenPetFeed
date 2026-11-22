# Fremdcode in `components/`

| Ordner | Herkunft | Lizenz |
|---|---|---|
| `esp_lcd_jd9853/` | Treiber für den JD9853-Displaycontroller aus dem Beispielcode von Waveshare zum ESP32-C6-Touch-LCD-1.47, auf Basis der `esp_lcd`-Treiber von Espressif (© 2022–2023 Espressif Systems) | Apache-2.0 (SPDX-Kopf in der Quelle), Text: [LICENSE-Apache-2.0.txt](LICENSE-Apache-2.0.txt) |
| `esp_lcd_touch_axs5106/` | Touch-Treiber AXS5106 aus demselben Waveshare-Beispielcode, aufgebaut wie Espressifs `esp_lcd_touch`-Treiber | wie das Original; die Quelle trägt keinen eigenen Lizenzkopf |

Änderungen in diesem Projekt: nur Build-Einstellungen (`CMakeLists.txt`: eine Warnung für eine ungenutzte
Hilfsfunktion abgeschaltet). Die Lizenzen von OpenCatFeed (MIT, CC BY-SA 4.0) gelten für diese Ordner nicht.

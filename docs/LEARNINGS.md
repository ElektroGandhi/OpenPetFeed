# Lernnotizen (Stand 3.0.0, 03.12.2026)

Diese Datei ist für die nächste Sitzung am Projekt. Sie hält fest, was in den Sitzungen bis 3.0.0 gelernt wurde.
Was geprüft ist und was nicht, steht in [ENTWICKLUNG.md](ENTWICKLUNG.md).

## Stand

- Gehäuse 1.4.3 (USB-Einsatz seit 1.5.0 zweiteilig, noch nicht gedruckt). Auf dem Board läuft Firmware 1.8.0
  (App 3.1.0).
- 1.4.3 wurde gedruckt, zusammengebaut und läuft (30.11.2026, Fotos im README). Vorher (1.4.1) brachen die Bügel ab;
  daraus wurden in 1.4.2 eigene Steckteile. Die Testliste unten ist damit nur teilweise ausgewertet.
- **Das Gehäuse ist ein Provisorium** (Nutzer, 03.12.2026): Stifte mussten abgeschnitten und vieles geklebt werden,
  einige Teile kamen schon gebrochen aus dem Drucker. Wer es verbessern möchte, ist willkommen.

### Was beim ersten Druck zu prüfen ist

1. Brille in den Kopf: Rasten beide Zungen ein? Liegt das schwarze Gehäuse am Gesicht an?
2. Bügel (je 1 Stift): Halten sie? Brechen sie beim Einstecken?
3. Kopfkappe: Lässt sie sich von hinten aufsetzen, ohne zu brechen?
4. Stifte aller Steckteile: Presssitz zu fest oder zu lose?
5. Kopf auf Körper, USB-Halbschalen in Körper: rasten die vier Arme ein, hält die Platine in der Nut?
6. Stiftleiste des Boards durch den Durchbruch der Brille (30,4 mm breit, Leiste ca. 28 mm): Stößt sie an?
7. Augen: Öffnen sie sich erst nach einer Befüllung von Hand (Klappe „Hand auf“, dann „Hand zu“)?

### Verdrahtung (Board von hinten, USB-C oben)

| Micro-USB-Platine | Board-Pin | Lage |
|---|---|---|
| VBUS | VBUS | linke Reihe, 1. Pin |
| GND | GND | linke Reihe, 2. Pin |
| D+ | GPIO13 (USB_DP) | rechte Reihe, 7. Pin |
| D− | GPIO12 (USB_DN) | rechte Reihe, 8. Pin |
| ID | frei | |

- Rechte Reihe von oben: VBAT, GND, GND, 3V3, SCL, SDA, 13, 12, 9, 8, 7. **VBAT nie mit 5 V verbinden.**
- Linke Reihe von oben: VBUS, GND, TXD, RXD, RST, 1, 2, 3, 4, 5, 6.
- Die unteren Pins (5, 6 links, 7, 8 rechts) dürfen weg, wenn die Leiste anstößt.
- GPIO12/13 und VBUS hängen parallel an der USB-C-Buchse. Nie USB-C und Micro-USB gleichzeitig anstecken.
- Strom nur über VBUS/GND an der Micro-USB-Buchse: laut Nutzer lief das zunächst **nicht**; die Ursache wurde in der
  Sitzung nicht geklärt (Messen: 5 V an Platine, 5 V am Board-VBUS, 3V3). Erst nachmessen, dann ändern.
- Daten über 20 cm Dupont-Litze: D+ und D− verdrillen. Ob Flashen darüber klappt, ist **ungetestet**.
- Quelle: Waveshare-Zeichnung „ESP32-C6-Touch-LCD-1.47“, docs.waveshare.com.

## Vorgaben des Nutzers

- Die Sonnenbrille ist ganz schwarz. Das war das Konzept von Tag 1. Eine braune Brille ist ein Konzeptbruch.
- Nur noch Bambu Lab P1S. Eine Druckplatte je Farbe: braun (mit AMS), schwarz, weiß, beige.
- Die braune Platte druckt unten mehrfarbig per AMS, darüber braun mit Taschen für die Steckteile.
- „Druck nach Objekt“ (mehrere Farben nacheinander auf einer Platte) funktioniert nicht. Nicht wieder vorschlagen.
- Jeder Druck dauert höchstens 12 h. Die Kinder schlafen sonst nicht.
- Optik nach Fotos des echten Katers Milow.
- Der Napf in den Bildern ist ein Blender-Render (`docs/bilder/quelle/napf_render.py`). Den GPU-Block (OptiX)
  dort immer behalten.
- Keine Sure-Petcare-Marke, -Logos oder -Grafiken.
- Keine Zugangsdaten in Code, Dateien, Doku oder Chat.
- Flash-Backups eines Boards enthalten WLAN-Zugangsdaten. Sie kommen nie ins Git.
- Vor dem Flashen fragen. OTA nur nach erfolgreichem `idf.py build`.
- Entscheidungen als Auswahlfragen stellen. Der Nutzer sieht schlecht.

## Gehäuse: Lehren

- **Dünne Stege nie senkrecht zum Bett drucken, wenn sie Last tragen.** Die alte USB-Kassette (bis 1.4.3) lag mit der
  Deckplatte auf dem Bett, alle Schienen und Haken brachen an den Schichtgrenzen. Lösung 1.5.0: Teil in zwei Hälften
  teilen, jede liegt auf der Trennfläche, Federn liegen längs der Fasern.

- Teile, die beim Aufsetzen um den Kopf greifen, müssen federn. **Dicker macht es schlimmer.** Die Bügel brachen
  in 1.4.1 ab; in 1.4.2 wurden sie eigene Steckteile.
- Abziehweg messen: das Teil entlang seiner Einsteckrichtung `d` um 0,5 … 12 mm verschieben und mit dem Kopf
  schneiden. Jede Überschneidung außer den Quetschrippen ist ein Hinterschnitt.
- Alle Stifte eines Steckteils müssen in Einsteckrichtung zeigen. Stifte an gebogenen Enden gehen nicht.
- Die Kopfkappe hat eine feste Einsteckrichtung (`build3.KAPPE_D`). Die Drucklage ist davon getrennt
  (Schlüssel `'druck'`). Sonst schneidet der Slicer falsch.
- Nach jeder Änderung an `catsdf.py` oder an der Zuordnung der Steckteile: `out/cache.pkl` beiseitelegen. Sonst
  baut der Generator den alten Kopf.
- Bambu: Bei einteiligen Objekten den Farbslot auf Objekt-Ebene setzen.
- Der Filamentverbrauch wird von der Spülung bestimmt. Schwarz nach hell kostet etwa 0,6 g je Wechsel.

## 2.0.0: mehrere Näpfe, Hund, Kalorien – Lehren

- Die Such-API von Open Pet Food Facts antwortet nach einer Seite mit HTTP 401. Für viele Daten den Gesamtexport nehmen
  (`openpetfoodfacts-products.jsonl.gz`); die Nährwerte stehen dort unter `nutrition.input_sets[].nutrients`.
- Energieangaben in der offenen Datenbank sind oft kJ statt kcal oder je kg statt je 100 g. Nie übernehmen, ohne sie
  gegen die FEDIAF-Formel aus den Bestandteilen zu prüfen (bis 2.1.1: `tools/futter/futter_bauen.py`, in der Git-Historie).
- 2.2.0 hat die Datenbank wieder entfernt: Im Alltag füllt man fast immer dasselbe Futter ein. Eine Suche in hundert
  Sorten war umständlicher, als einmal die Packung abzutippen; geblieben sind die vier Richtwerte (Median trocken/nass).
- Ein Fenster (`.sheet`) ohne Höhengrenze wuchs über den oberen Bildschirmrand hinaus: Titel und Namensfeld waren
  nicht mehr erreichbar. Fenster bekommen `max-height` und scrollen innen; `test_tiere.mjs` prüft das mit allen
  Abschnitten aufgeklappt.
- Neue Flash-Bereiche ohne USB: `esp_partition_register_external` auf den freien Bereich hinter der Tabelle
  (0x730000…). Die Partitionstabelle bleibt gleich, das Update geht per WLAN.
- Alte Verlaufseinträge behalten ihre Bedeutung: freies Byte `dev` = Napf + 1, 0 = alt = Napf 1.
- Home Assistant: Napf 1 behält Kennungen und Topics, sonst verliert der Nutzer seine Automationen.
- Zahlenfelder (`type=number`) nehmen „4,5“ mit Komma nicht an: Textfeld mit `inputmode="decimal"` und selbst umwandeln.
- Farben der Schalen (links türkis, rechts orange) gelten in jedem Look – im Hunde-Look `--right` fest setzen, nicht
  vom Akzent ableiten.
- Display-Simulator: die 15-s-Sperre vergeht dort nicht von selbst, Szenen setzen den Zustand ausdrücklich.

## 3.0.0: Tier, Gesundheit, schlankes Display – Lehren

- **NVS voll:** Der Haupt-NVS (24 KB) war mit Kopplung, WLAN, Tieren und Futterverlauf fast belegt; Sorten mit
  Packungsangaben und Gesundheitsdaten passten nicht mehr hinein. Lösung ohne USB: ein zweiter NVS-Bereich `nvs2` im
  freien Flash (64 KB ab 0x7F0000), zur Laufzeit angemeldet mit `esp_partition_register_external` und
  `nvs_flash_init_partition`, wie die Fotobereiche. Die Partitionstabelle bleibt gleich, das Update geht per WLAN.
  Die alten Schlüssel (`sorts`, `f<N>`) werden weiter geschrieben, damit ein Rückfall auf 1.6.0 nichts verliert.
- **cJSON liest rekursiv.** Ein Text mit einigen Hundert `[` passt in 2 KB und lässt den Stack des Webservers (6 KB)
  oder der MQTT-Aufgabe überlaufen. Deshalb vor dem Parsen die Klammertiefe zählen (außerhalb von Zeichenketten) und
  mehr als 8 Ebenen ablehnen.
- **`toISOString()` liefert den UTC-Tag.** Zwischen Mitternacht und 1 Uhr (Sommerzeit: 2 Uhr) hätte die App so den
  Vortag gezählt. Die App rechnet Tage mit einem eigenen Helfer für den lokalen Tag (`isoDay`), wie das Board.
- **Lange Antworten in Stücken senden:** 180 Klo-Tage oder 16 Sorten mit Zusatzstoffen kosten als cJSON-Baum
  20 KB Heap und mehr. Die Firmware schreibt sie Element für Element aus kleinen Puffern.
- **LVGL-Budget:** Ohne die Seiten „Statistik“ und „Heute“ sinkt die Spitze im Simulator von 53 508 B auf 43 784 B.
  Das Budget steht jetzt bei 45 300 B (Spitze + 1,5 KB), damit eine größere Änderung sofort auffällt. Nie über
  54 000 B anheben.

## Werkzeuge: Lehren

- **Speicher deckeln.** Der volle Lauf (Modell, Export, Bambu) belegte ungebremst 18 GB und wurde vom System
  beendet. Der Editor stürzte mit. Begrenzen: `( ulimit -v 12582912; <lauf> )`. Im Flatpak gibt es kein
  `systemd-run`.
- `git … main` ist mehrdeutig, weil es den Ordner `main/` gibt. Schreiben: `refs/heads/main --`.
- Firmware: `CONFIG_LV_MEM_CUSTOM` (LVGL-Speicher aus dem Heap) hängt das Board in der Bilddrehung auf.
- Firmware: Der feste LVGL-Pool (48 KB) war beim ersten 1.5.0-Bau voll: eine neue Display-Seite mit Karten und
  Balken (+5 KB im Simulator) ließ das Board beim Start mit weißem Display stehen. LVGLs Standard bei einem
  Speicherfehler ist `while(1);` – kein Neustart, also auch **kein automatischer Rückfall**; erst Strom aus/an
  brachte 1.4.0 zurück. Seitdem: `main/lvgl_cfg/lv_assert_reset.h` macht daraus einen Absturz mit Neustart (der
  Rückfall greift von selbst), der Display-Simulator hat ein Speicherbudget (bis 2.2.0 54 000 B am PC, 1.4.0 lag bei 52 693 B; seit 3.0.0
  45 300 B),
  und neue Seiten bekommen so wenige LVGL-Objekte wie möglich (eine Textzeile mit Farbbefehlen statt Karten).
- Firmware: Alte NVS-Schlüssel beim Update **nicht löschen**, solange die neue Version nicht bestätigt ist: der
  gescheiterte 1.5.0-Start fiel auf 1.4.0 zurück, und Milows Gewicht und Futter waren nur deshalb noch da.
  Den 48-KB-Pool lassen.
- Firmware: Der Arbeitsspeicher wurde unter 1.5.0 knapp (30 KB frei, Tiefstwert nach einigen Stunden 3,4 KB).
  Größter Posten war Code im IRAM, der auf dem ESP32-C6 vom selben RAM abgeht: allein die WLAN-Optionen
  `CONFIG_ESP_WIFI_*IRAM_OPT` belegten rund 46 KB. Abgeschaltet (1.5.1) waren danach 74 KB frei; das WLAN ist
  etwas langsamer, für das Board egal. Messen mit `idf.py size` (Zeile `.text` unter DIRAM) und am Board mit
  `/api/storage` → `heap_low` (wann am tiefsten, was lief da).
- Gitea liefert in API-Antworten Links mit `localhost:3000` (ROOT_URL). Links von Hand korrigieren.
- `tools/gitea.py` legt Pull-Requests und Releases an. Server und Repo kommen aus `GITEA_URL` und `GITEA_REPO`
  (nichts davon steht im Repo). Den Zugang liest es aus `~/.git-credentials` und gibt
  ihn nie aus.

## Veröffentlichen

1. Auf dem lokalen `main` committen.
2. Einen sauberen Commit mit demselben Baum auf den Zweig `veroeffentlichung` setzen:
   `git commit-tree HEAD^{tree} -p veroeffentlichung -m "…"`, dann `git update-ref`.
3. Diesen Commit als `release/x.y.z` pushen. Direkt auf `main` wird nicht gepusht.
4. `python3 tools/gitea.py pr …` legt den Pull-Request an. Er wird als Fast-Forward gemergt.
5. Tag setzen, `python3 tools/gitea.py release …` lädt die Dateien hoch.

Die Arbeits-Historie wird nicht veröffentlicht. Sie enthält eine private Mailadresse.

## Spiegel auf GitHub

- Öffentlich: `github.com/ElektroGandhi/OpenPetFeed`, gleiche Historie und gleiche Releases wie im privaten Gitea.
- Vor dem Spiegeln wurde die ganze Historie von persönlichen Daten befreit (Name, private Domain). Neue Dateien
  vorher mit `tools/check_docs.py` prüfen; ein Name in einem alten Commit lässt sich nur durch Umschreiben entfernen.
- GitHub-CI (`.github/workflows/ci.yml`) fährt alle Tests außer dem Display-Simulator; Gitea-CI nur Funk und Doku.

## Was auf Gitea fehlt (bewusst)

- Das Flash-Backup der Werks-Firmware des Boards (enthält WLAN-Zugangsdaten). Es wurde am 28.11.2026 gelöscht.
  Die Waveshare-Firmware gibt es beim Hersteller.
- Boot-Mitschnitte aus `captures/` (enthielten WLAN-Daten). Gelöscht.
- Bau-Zwischenstände (`build/`, `out/`, Caches). Sie lassen sich aus dem Repo neu erzeugen.

## 3.1.0: Lehren

- Eine eingelegte SD-Karte kostet dauerhaft Arbeitsspeicher (FAT-Puffer). Mit Karte fiel 1.7.0 auf 6,7 KB und blieb
  stehen, ohne neu zu starten: Der Task-Watchdog meldete nur. Seit 1.8.0 startet er nach 20 s neu, die Funk-Schleife
  ist angemeldet, und die Display-Puffer sind halb so groß (20 Zeilen, rund 20 KB mehr frei).
- Beim Futter eintragen nach „seit wann“ fragen: Ein Eintrag „ab jetzt“ lässt die 7-Tage-Nährwerte leer.

## 3.3.0: Lehren
- **Anzeige und Einstellungen trennen.** Die Tier-Seite war ein langes Formular; niemand scrollt dort nach unten. Jetzt
  zeigt sie nur Werte (Kacheln), alles Einstellbare liegt auf „Bearbeiten“ (ein Reiter je Tier). Tests erkennen die
  Bearbeiten-Seite an `.edithead`.
- **Ein gespeicherter Struct darf nur hinten wachsen.** `pet_ext_t` bekam `flags` am Ende; `pets_ext_get` nimmt auch
  die alte Länge (`offsetof(pet_ext_t, flags)`) an, die neuen Felder sind dann 0. 0 muss deshalb der alte Zustand sein
  (hier: Gewicht automatisch an).
- **Automatik nie gegen die Hand.** Das Klo-Gewicht geht nur ins Profil, wenn der Tag kein Gewicht von Hand hat, und nur
  bei höchstens 20 % Abweichung (eine Fehlmessung darf das Kalorienziel nicht springen lassen).
- **Hochkant prüfen:** vier `type=time`-Felder nebeneinander passen nicht auf 390 px. Die Kontrast- und
  Tippflächenprüfung läuft jetzt auch über Bearbeiten-Seite, Körper-Check, Pläne und Zusätze (320 und 390 px).

## 3.4.0: Lehren
- **Der Watchdog sah nur die Funkschleife.** Am 04.12. hing der Webserver, Augen und MQTT liefen weiter – kein Neustart,
  bis der Strom gezogen wurde. Ein Wächter muss das prüfen, was ausfällt: jetzt eine eigene Aufgabe, die die Laufzeit
  der Web-Anfrage misst und den Webserver über 127.0.0.1 anfragt. Der Grund landet im RTC-Speicher (übersteht den
  Neustart, nicht das Stromziehen).
- **Sockets zählen:** lwIP hatte 10, der Webserver allein durfte 7 + 3 intern. Jetzt 5.
- **Was das Board rechnet, rechnet die App gleich** (`kcal_fill_split` = `kcalFillSplit`, 216 Fälle im Kalorientest).
- **Weißer Bildschirm (3.4.2):** Eine App, die erst nach der ersten Antwort zeichnet und ohne Zeitlimit alle 10 s neu
  lädt, staut einen Server, der eine Anfrage nach der anderen beantwortet. Sofort etwas zeigen, jede Anfrage begrenzen,
  Ladevorgänge nicht überlappen lassen.
- **Napf-Waage beim Öffnen (3.4.4):** Der „vorher“-Wert entsteht, wenn die Katze schon auf die Schale drückt (+1–4 g,
  eine leere Schale zeigt 2,2–2,5 g). Gefressen wird deshalb gegen das gerechnet, was nach dem letzten Ereignis übrig
  war; nur „Hand zu“ (Auffüllen) darf mehr Futter bringen.

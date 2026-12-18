<p align="center"><img src="docs/bilder/milow.svg" width="150" alt="Milow, das OpenCatFeed-Maskottchen"></p>

<h1 align="center">OpenCatFeed</h1>

<p align="center"><b>Milows Napf-Hub: offline, im Kater, mit Augen.</b><br>
Der smarte Teil für den SurePet Feeder Connect – ohne Cloud, ohne 100-€-Hub, mit App auf dem Homescreen.</p>

<p align="center">
<img alt="Version" src="https://img.shields.io/badge/Version-3.10.1-e8873a">
<img alt="Status" src="https://img.shields.io/badge/Status-Prototyp%2C%20l%C3%A4uft%20bei%20Milow-c77d1f">
<a href="https://github.com/ElektroGandhi/OpenPetFeed/actions"><img alt="Tests" src="https://github.com/ElektroGandhi/OpenPetFeed/actions/workflows/ci.yml/badge.svg"></a>
<img alt="ESP32-C6" src="https://img.shields.io/badge/ESP32--C6-ESP--IDF%205.5-E7352C">
<img alt="Offline" src="https://img.shields.io/badge/Cloud-keine-2fa592">
<img alt="Home Assistant" src="https://img.shields.io/badge/Home%20Assistant-HACS%20%7C%20MQTT-41BDF5">
<img alt="3D-Druck" src="https://img.shields.io/badge/3D--Druck-4%20Farben%2C%20Bambu%20P1S-7a4a23">
<img alt="Lizenz" src="https://img.shields.io/badge/Lizenz-MIT%20%2B%20CC%20BY--SA-blue">
</p>

<p align="center">
<a href="#so-sieht-er-in-echt-aus">Fotos</a> · <a href="#was-milow-kann">Funktionen</a> · <a href="#nachbauen-in-5-schritten">Nachbauen</a> · <a href="#firmware-flashen">Flashen</a> · <a href="#für-bastler">Für Bastler</a> · <a href="https://github.com/ElektroGandhi/OpenPetFeed/releases/latest">Download</a> · <a href="README.md">🇬🇧 English</a>
</p>

![Milow mit Display-Sonnenbrille und die App auf dem Handy](docs/bilder/titelbild.png)

> **Projektstand (Dezember 2026): Prototyp, der für uns reicht.**
> - **Software:** Firmware und App laufen bei Milow jeden Tag und können alles, was wir brauchen. Neue Versionen gibt es
>   ab und zu, aber ohne Fahrplan.
> - **Gehäuse:** ein **erster Entwurf**. Es ist gesteckt, aber die Halterungen passen nicht gut und brechen schnell;
>   mit Kleber hält es. Für ein echtes Release müssten sie nachentwickelt werden. Das haben wir voraussichtlich nicht vor, denn unser Prototyp genügt uns.
>   Wer das Gehäuse verbessern möchte, ist herzlich willkommen ([Gehäuse-README](hardware/gehaeuse/README.md)).

## So sieht er in echt aus

Gedruckt, zusammengesteckt, aufgestellt: Milow auf dem Nachttisch. Das Display ist die Sonnenbrille, die Augen laufen
auf dem Board.

<p align="center">
<img src="docs/bilder/foto_portrait.jpg" width="31%" alt="Milow von vorn, Augen auf dem Display">
<img src="docs/bilder/foto_tag.jpg" width="31%" alt="Milow im Profil, schwarzes Brillengehäuse">
<img src="docs/bilder/foto_nacht.jpg" width="31%" alt="Milow im Dunkeln, die Augen leuchten">
</p>

## Die Geschichte

Das ist **Milow**. Milow ist ein Tigerkater mit einem schwarzen Streifen genau auf der Wirbelsäule – und mit Arthrose.
Damit sein Futter auch wirklich bei ihm ankommt und nicht beim Hund, zog ein **SurePet Feeder Connect** bei uns
ein: Die Klappe öffnet nur für Milows Chip.

Die smarten Funktionen wollten wir natürlich auch. Wie viel hat er gefressen? Wann? Ist der Napf noch voll?
Dafür hätte es allerdings noch einen Hub für rund 100 € gebraucht – samt Cloud-Konto.

Meine Frau sah sich das an und sagte: **„Lös das.“**

Herausgekommen ist **OpenCatFeed**: ein kleiner Milow aus dem 3D-Drucker, der neben dem Napf sitzt. Seine
Sonnenbrille ist ein Display, und seine Augen zeigen, wie voll die Näpfe sind. In ihm steckt ein ESP32-C6, der
direkt mit dem Napf funkt – ganz ohne Cloud. Fürs Handy gibt es eine App für den Homescreen, die Milow selbst
ausliefert: kein App-Store, kein Konto, einfach lostippen.

<p align="center"><img src="docs/bilder/augen.gif" width="560" alt="Milows Augen: volle Näpfe, blinzeln, fressen, zufrieden, halb voll"></p>
<p align="center"><sub>Volle Näpfe · Blinzeln · Milow frisst · zufrieden „^ ^“ · die Augen nur so weit offen, wie die Näpfe voll sind ·
nachgefüllt. Gerendert mit dem echten Code aus der Firmware.</sub></p>

## Was Milow kann

| | |
|---|---|
| 👀 **Augen statt Zahlen** | Jedes Auge ist so weit offen, wie sein Napf voll ist – links grün, rechts bernstein. Leer heißt: Lid zu. Frisst Milow, werden die Pupillen groß und zappelig, danach gibt's ein zufriedenes „^ ^“. Steht er vor leeren Näpfen (unter 5 g), guckt er in diesem Moment stattdessen traurig – ab dem zehnten vergeblichen Besuch wütend, bis nachgefüllt ist. |
| 📱 **App auf dem Homescreen** | Heute, Verlauf, Einblicke, Tier und Napf, mit Name und Foto der Katze – auf jedem Handy dieselbe Katze. Hell und dunkel, auch auf kleinen Bildschirmen. Ist der Hub nicht erreichbar, gibt es statt einer Fehlermeldung einen frechen Spruch. |
| 🐶 **Katze, Hund oder beides** | Bis zu 4 Tiere und 4 Näpfe an einem Hub. Ein Tier darf mehrere Näpfe haben, mehrere Tiere einen Napf: jede Mahlzeit zählt für das Tier, dessen Chip der Napf gelesen hat. Die App sieht katzig, hundig oder – bei beiden im Haus – neutral aus. |
| 👥 **Gemeinsame Seite** | Ab zwei Tieren schaltet „Heute“ oben auf „Alle Tiere“ um: wer heute wie viel gefressen hat, wer wann an welchem Napf war und wer im Schnitt mehr oder weniger als empfohlen frisst. |
| 🔥 **Kalorien und Ernährung** (Schalter, ab Werk aus) | Futter je Schale: eigene Sorten einmal von der Packung eintragen (kcal, Bestandteile und bis zu 4 Zusatzstoffe wie Taurin), danach reicht einmal Antippen; Mischungen aus bis zu 4 Sorten (Anteile in Prozent); ohne Packung ein Richtwert für Trocken- oder Nassfutter. Mit Verlauf: Ein Futterwechsel lässt sich nachtragen, jede Mahlzeit rechnet mit dem Futter von damals. Der Napf vergleicht mit dem Tagesziel aus dem Gewicht. |
| 🩺 **Tier und Gesundheit** | Der Reiter „Tier“: Gewicht (von Hand oder vom Katzenklo). **Verläufe** über bis zu 6 Monate: Gewicht mit Trendlinie und Idealgewicht („nimmt ab wie geplant?“), Kalorien pro Tag gegen das Tagesziel, Klo-Besuche pro Tag – Punkt antippen zeigt Datum und Wert. Nährwerte der letzten 7 Tage, verglichen mit den Mindestwerten der FEDIAF, mit Ampel – ein Hinweis, keine Diagnose. Zusätze extra wie Gelenkpulver. Katzenklo-Besuche über Home Assistant. Medikamente mit Plan; Home Assistant meldet „Medikament fällig“. Ein Tagebuch für Auffälligkeiten mit Fotos – das Tagebuch nur mit SD-Karte. |
| ⚖️ **Idealgewicht** | Profil mit Geschlecht, Kastration, Alter, Aktivität und Freigang; Körperzustand 1–9 oder bei Katzen gemessen (Feline BMI). Daraus Idealgewicht und ein passendes Kalorienziel, bei Übergewicht ein sanftes Abnehmziel. Freigänger: Die App sagt, dass draußen Gefressenes fehlt. |
| ⚙️ **Einstellungen hinter dem Zahnrad** | WLAN, Home Assistant, Näpfe, Chips, Display, Nachtruhe, Speicher und Firmware liegen oben rechts hinter dem Zahnrad. Die Reiter unten bleiben für den Alltag. |
| 📟 **Display auch ohne App** | Grammzahl, Zielgewicht, Tara, Koppeln und **Chip anlernen** gehen am Display: Der nächste Chip am Napf gehört Tier 1. Welche Chips die Klappe öffnen, lernt der Napf selbst mit seiner eigenen Taste. Steht der Schalter „App“ auf aus, hat der Hub gar kein WLAN. |
| 🔒 **Display-Sperre** | Kinderhände und Pfoten verstellen nichts: Bedienen erst nach 5 s Drücken, ein Countdown zeigt es an. Wischen über die Augen wechselt den Napf und zeigt kurz den Namen. |
| 🔌 **Keine Cloud** | Kein Konto, kein Original-Hub, kein Internet nötig. Alles bleibt im eigenen WLAN. |
| 🏠 **Home Assistant** | Eigene Integration **OpenPetFeed** über HACS (ohne MQTT-Broker, Katzenklo-Anbindung eingebaut, [siehe unten](#home-assistant)) – oder per MQTT: Gewichte, letzte Mahlzeit, Fressdauer, Klappe, Tier am Napf, Kalorien, Tara, Zielgewicht, „Medikament fällig“, Klo-Besuche – je Napf und je Tier ein Gerät. Home Assistant kann jeden Klo-Besuch schicken (Gewicht, Dauer, Urin oder Kot). |
| ⚖️ **Tara & Zielgewicht** | Am Display oder in der App, mit Rückfrage – damit niemand aus Versehen etwas verstellt. |
| 🌙 **Nachtruhe** | Display nachts aus, Antippen weckt. Helligkeit einstellbar. |
| 🐾 **Wer war's?** | Der Napf meldet die Chipnummer. Ordne sie in der App deinem Tier zu – Besuche fremder Tiere zählen dann nicht mit. |
| ❤️ **Lieblingsschale** | Welche Schale nach dem Befüllen am schnellsten leer ist. Oder ganz einfach: eine große Schale über beide Wiegezellen. |
| 🥫 **Lieblingsfutter** | Die Schale mit dem Lieblingsfutter ist oft schnell leer. Ist sie leer, macht ihr Auge das andere nach – so guckt niemand den ganzen Tag einäugig. |
| 🔄 **Updates ohne Kabel** | Neue Firmware per WLAN aus der App oder von der SD-Karte. Startet sie nicht sauber, kehrt der Napf von selbst zur alten zurück. |
| 💾 **SD-Karte** | Auf Wunsch landet der ganze Verlauf zusätzlich auf einer microSD-Karte – dann geht nie etwas verloren. Das Tagebuch mit seinen Fotos liegt nur dort. |
| 🧹 **SD-Karte formatieren** | Direkt aus der App (Einstellungen → Speicher, zweimal tippen): FAT32 mit dem neutralen Namen „OPENCATFEED“. |
| 🖨️ **Zum Nachdrucken** | Unten feine Details per AMS (Schnauze, Nase, Pfoten, Schwanz), darüber große einfarbige Steckteile. Kein Druck dauert länger als 11 h. Gedacht ist: alles rastet oder steckt. Beim ersten Druck musste trotzdem viel geklebt werden – das Gehäuse ist ein erster Entwurf: Die Halterungen passen nicht gut und brechen schnell (siehe [Ehrlicher Stand](#ehrlicher-stand)). |

## Sprachen

App, Display und die Namen in Home Assistant (MQTT) gibt es auf Deutsch und Englisch. Umschalten in der App unter
Einstellungen → Sprache; Display und MQTT-Namen wechseln nach dem Neustart, den der Hub dafür selbst auslöst.
Deutsch ist voreingestellt. Die HACS-Integration folgt der Sprache von Home Assistant. Weitere Sprachen sind
willkommen, wie das geht, steht in [CONTRIBUTING.md](CONTRIBUTING.md#translations).

## So funktioniert's

<p align="center"><img src="docs/bilder/napf.png" width="520" alt="Der Futterautomat: flache weiße Wanne mit grauer Matte, schräg aufsteigendes Ringband mit Chip-Leser, durchsichtige Seitenscheiben, geteilte Schale mit hochgeklapptem Deckel"></p>
<p align="center"><i>So sieht der Napf aus: Die Katze steckt den Kopf durch das Ringband (darin der Chip-Leser), der durchsichtige Deckel klappt nach hinten auf und gibt die geteilte Schale frei; darunter wiegen Wiegezellen das Futter. Gerendert nach Herstellermaßen (32 × 23 × 20 cm), ohne Marke.</i></p>

```mermaid
flowchart LR
    N["🥣 Feeder Connect<br/>(der Napf)"] <-- "Funk (IEEE 802.15.4)" --> M["🐈 Milow<br/>ESP32-C6 + Display"]
    M <-- "WLAN" --> A["📱 App auf dem Homescreen"]
    M <-. "HTTP: Integration OpenPetFeed (HACS), optional" .-> H["🏠 Home Assistant"]
    M -. "oder MQTT, optional" .-> H
```

Milow ersetzt den Original-Hub: Er koppelt sich mit dem Napf, hört Klappe, Gewichte und Batterie mit, schickt Tara
und Zielgewicht und merkt sich den Verlauf (rund 32 000 Ereignisse). Die App holt sich alles direkt von ihm.

## Nachbauen in 5 Schritten

1. **Drucken** – `hardware/gehaeuse/3mf/Milow_P1S_braun.3mf` (Bambu Lab P1S; vier Platten: `_braun` mit AMS ca. 11 h, `_schwarz` 2,3 h, `_weiss` 0,6 h, `_beige` 0,2 h) in Bambu Studio öffnen und drucken.
2. **Flashen** – Board per USB-C an den Rechner, eine Datei aufspielen (siehe [unten](#firmware-flashen)).
3. **Zusammenstecken** – Display in die Brille schrauben, zwei Kabel durch den Kater ziehen, Micro-USB-Buchse anlöten, alles einrasten.
4. **WLAN** – Ab Werk ist die App aus: am Display zur Hub-Seite wischen und „App: aus“ zweimal tippen. Milow startet neu und zeigt Netzname und sein eigenes Passwort an. Handy verbinden, Heim-WLAN eintragen.
5. **Koppeln** – „Koppeln“ am Display, dann die Connect-Taste am Napf. Fertig – Milow schaut.

👉 Schritt für Schritt: **[Aufbau-Anleitung](docs/AUFBAU.md)** · Alle Teile: **[Stückliste](docs/STUECKLISTE.md)**

## Bilder

| Augen hinter der Sonnenbrille | Antippen: die Zahlen | Chip anlernen, ganz ohne App |
|:---:|:---:|:---:|
| <img src="docs/display/01_augen.png" width="270" alt="Display: Augen"> | <img src="docs/display/02_napf.png" width="270" alt="Display: Napf"> | <img src="docs/display/30_hub_chip_anlernen.png" width="270" alt="Display: Chip anlernen"> |
| **Zielgewicht nur per −/+** | **Verlauf** | **Einrichten: Passwort groß** |
| <img src="docs/display/04_ziel_200g.png" width="270" alt="Display: Zielgewicht"> | <img src="docs/display/06_verlauf.png" width="270" alt="Display: Verlauf"> | <img src="docs/display/11_hub_wlan_einrichten.png" width="270" alt="Display: WLAN einrichten"> |

<p align="center">
<img src="docs/app/light-home.png" width="23%" alt="App: Heute"> <img src="docs/app/light-timeline.png" width="23%" alt="App: Verlauf">
<img src="docs/app/light-insights.png" width="23%" alt="App: Einblicke"> <img src="docs/app/dark-feeder.png" width="23%" alt="App: Napf, dunkel">
</p>
<p align="center">
<img src="docs/app/hund-home.png" width="23%" alt="App im Hunde-Look"> <img src="docs/app/mix-home.png" width="23%" alt="App mit Katze und Hund: neutraler Look, Napf-Auswahl oben">
<img src="docs/app/light-futter.png" width="23%" alt="App: Futter wählen"> <img src="docs/display/21_sperre_countdown.png" width="23%" alt="Display: 5 s halten zum Bedienen">
</p>
<p align="center">
<img src="docs/app/light-tier.png" width="23%" alt="App: Reiter Tier – Alter, Zeichen für Geschlecht und Kastration, Gewicht, Körper, Tagesbedarf, Ernährung"> <img src="docs/app/light-tier-bearbeiten.png" width="23%" alt="App: Tier bearbeiten – Steckbrief, Gewicht automatisch vom Katzenklo, Tagesziel automatisch, Futter, Medikamente"> <img src="docs/app/light-gesundheit.png" width="23%" alt="App: Nährwerte der letzten 7 Tage gegen die FEDIAF-Mindestwerte, Zusätze extra">
<img src="docs/app/light-settings.png" width="23%" alt="App: Einstellungen hinter dem Zahnrad mit Chips und Display">
</p>
<p align="center"><sub>Die App mit 30 Tagen Beispieldaten, oben als Katze, in der Mitte als Hund, gemischt und bei der Futterwahl, rechts der
Countdown der Display-Sperre; unten der Reiter „Tier“ mit Gesundheit und die Einstellungen hinter dem Zahnrad. Alle
Display-Bilder stammen aus dem Simulator mit der echten Oberfläche.</sub></p>

<p align="center"><img src="hardware/gehaeuse/bilder/explosion.png" width="80%" alt="Gehäuse: Explosionsansicht"></p>
<p align="center"><sub>Vier Teile: Körper, Kopf, Brille (das Display) und der USB-Einsatz (zwei Halbschalen) am Schwanzansatz.</sub></p>

## Ehrlicher Stand

- ✅ **Am echten Napf erprobt** (Feeder Connect, Hardware 12 / Firmware 406, mit dem Prototyp): Koppeln, Klappe,
  Gewichte, Batterie, Tara, Verlauf.
- ✅ **Firmware 1.12.1 (3.7.1) läuft auf dem echten Board** seit 05.12.2026, per WLAN (Füllziel aus dem Tagesziel, Web-Wächter; davor 1.9.0: Tier-Seite mit „Bearbeiten“, Gewicht vom Katzenklo): Milows Profil, Erkrankungen
  und ein Medikament „bei Bedarf“ eingetragen, alle Werte in Home Assistant; mit SD-Karte rund 50 KB frei (1.7.0 mit
  Karte: Tiefstwert 6,7 KB, einmal hängen geblieben – seitdem kleinere Display-Puffer und Neustart bei Hängern). Mit 1.5.0 (2.1.0) wurden Milow, sein Chip, Gewicht, Futter, Einstellungen und alle
  235 Verlaufseinträge übernommen. Der erste Bau blieb beim Start hängen (LVGL-Speicher, siehe docs/LEARNINGS.md); seitdem startet das Board
  in so einem Fall neu und fällt von selbst auf die alte Version zurück.
- ✅ **Firmware 1.4.0 (2.0.0)** lief vorher auf dem Board; Verlauf, Kopplung und Name
  blieben erhalten. Mehrere Näpfe, Hund, Kalorien und Display-Sperre sind am PC getestet (Simulator, Board-Mock,
  Home-Assistant-Vorlagen, 128 Kalorien-Fälle Board = App). Ein zweiter Napf war noch nicht gekoppelt.
- ✅ **Firmware 1.3.1 läuft auf dem echten Board**, installiert per WLAN mit automatischem Rückfall. Der Napf meldet
  Milows Chipnummer bei jeder Mahlzeit. Dazu viele Tests ohne Board (Display-Simulator, Web-App, MQTT, Statistik,
  Fotospeicher, Gehäuse-Wandstärken, Rastverbindungen, Stützen im G-Code).
- ✅ **SD-Karte steckt im echten Board** (seit 04.12.2026, 59 GB, Tagebuch und Klo-Protokoll bereit). 🧪 Formatieren aus der App
  und die große Schale sind am echten Napf noch ungetestet.
- 🖨️ **Das Gehäuse ist ein erster Entwurf.** Gedruckt und zusammengesteckt (1.4.3), aber die Halterungen passen nicht
  gut und brechen schnell: Stifte mussten abgeschnitten werden, einige Teile kamen schon gebrochen aus dem Drucker.
  Mit Kleber hält es. Milow steht trotzdem, die Augen laufen (Fotos oben). Für ein
  echtes Release müssten die Halterungen nachentwickelt werden; das ist nicht geplant. Verbesserungen sind herzlich willkommen
  ([Gehäuse-README](hardware/gehaeuse/README.md)). Seit 1.5.0 besteht der USB-Einsatz aus zwei Halbschalen, seit 3.1.1
  mit Anschlag hinter der Platine; gedruckt sind sie noch nicht.
- ✅ **Die LEDs am Napf folgen dem Zielgewicht** (am echten Napf geprüft, Dezember 2026): Sie zeigen, wie voll jede
  Schale gemessen am Ziel ist, auch beim automatischen Füllziel aus dem Tagesziel (seit 1.10.0).
  🧪 Die Schließverzögerung wird gesendet, ihre Wirkung am Napf ist noch nicht geprüft.
- 🧪 **Home-Assistant-Integration „OpenPetFeed“** (dritter Weg neben Web-App und MQTT, seit 3.8.0): am PC gegen den
  Board-Mock geprüft (Home-Assistant-Tests, hassfest und HACS-Prüfung in der CI). Mit dem echten Board noch nicht
  installiert; dort laufen weiter MQTT und eine Klo-Automation.

Was wie geprüft ist und was als Nächstes kommt: [docs/ENTWICKLUNG.md](docs/ENTWICKLUNG.md).

## Home Assistant

Zwei Wege, einer reicht (beide zusammen ergeben doppelte Geräte):

**Integration „OpenPetFeed“ (HACS, empfohlen):** HACS → Integrationen → ⋮ → Benutzerdefinierte Repositories →
`https://github.com/ElektroGandhi/OpenPetFeed`, Typ *Integration* → **OpenPetFeed** installieren, Home Assistant neu
starten. Der Napf-Hub erscheint unter Einstellungen → Geräte & Dienste als gefunden (DHCP), sonst *Integration
hinzufügen* → OpenPetFeed → IP. Ist in der App der Zugangsschutz an, den Schlüssel eintragen.
- Je Napf: Schalen, Zielgewichte, Füllziel jetzt, Batterie, Klappe, Verbindung; Knopf *Waage auf null*.
- Je Tier: Gewicht, Idealgewicht, heute gefressen, Mahlzeiten, Kalorien heute, Tagesziel, letzte Mahlzeit, nächste Gabe,
  Medikament fällig; Knopf *Medikament gegeben*.
- **Katzenklo:** *Konfigurieren* → je Tier die Entitäten des Katzenklos (letzte Benutzung, Gewicht, Aufenthaltszeit).
  Jeder Besuch und ein später nachgeliefertes Gewicht gehen an den Napf-Hub. Eine eigene Automation dafür dann löschen.
- Aktionen: `openpetfeed.tare`, `set_target`, `fill_target`, `med_given`, `litter_visit`.
- Braucht Firmware 1.12.0 oder neuer. Code: `custom_components/openpetfeed`, Tests: `tools/hass/test.sh`.

**MQTT:** In der App unter Einstellungen → Home Assistant (MQTT) einen Broker eintragen; die Geräte erscheinen per
MQTT-Discovery (Themen in [docs/API.md](docs/API.md)).

## Firmware flashen

`firmware/` enthält die fertige Firmware **1.13.3** (Prüfsummen in `SHA256SUMS`). Werkzeug: [esptool](https://github.com/espressif/esptool)
(`pip install esptool`). Port unter Windows z. B. `COM5`, unter macOS `/dev/cu.usbmodem…`.

**Erstinstallation** (eine Datei, setzt alle Einstellungen zurück):
```sh
esptool --chip esp32c6 --port /dev/ttyACM0 -b 921600 write_flash 0x0 firmware/opencatfeed-1.13.3-komplett.bin
```

**Von 1.0.0 / 1.1.0 auf 1.2.x, einmalig per USB** (neue Speicheraufteilung mit zwei Programmbereichen; Kopplung, WLAN,
Tara, Verlauf und Name bleiben erhalten, ein Foto bitte neu hochladen):
```sh
cd firmware
esptool --chip esp32c6 --port /dev/ttyACM0 -b 921600 write_flash \
  0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 ota_data_initial.bin 0x20000 opencatfeed.bin
```

**Ab 1.2.0 ohne Kabel:**
- Web-App → Zahnrad (Einstellungen) → Firmware → „Firmware-Datei wählen“ (`opencatfeed.bin`), oder
  `curl --data-binary @firmware/opencatfeed.bin http://opencatfeed.local/api/update`
- oder `opencatfeed.bin` ins Hauptverzeichnis der SD-Karte (FAT32) legen und neu starten.

Eine neue Version bestätigt sich selbst, sobald sie 30 s läuft und im WLAN ist. Sonst startet nach 5 Minuten wieder
die vorherige.

## Sicherheit

Milow hat ab Werk **keine Anmeldung**: Wer im selben WLAN ist, kann die Werte sehen und Tara, Zielgewicht und
Einstellungen ändern. Ein optionaler Zugangsschlüssel (Einstellungen → Zugangsschutz) schützt alle Änderungen; Lesen
bleibt im Heimnetz offen. So oder so nur ins eigene Heim-WLAN, nicht in offene Netze, und den Port nicht ins Internet freigeben. Passwörter
(WLAN, MQTT) liegen nur im Flash des Boards und werden nie wieder angezeigt – unverschlüsselt: Wer das Board in der
Hand hat, könnte sie auslesen. Wer keine App braucht, schaltet sie am Display aus (Hub-Seite, „App“): Dann hat der Hub
gar kein WLAN.

## Für Bastler

<details>
<summary><b>Firmware selbst bauen</b></summary>

```sh
# einmalig: ESP-IDF 5.5 installieren (Linux/macOS; Windows: ESP-IDF-Installer von Espressif)
git clone -b v5.5.6 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf   # getestet mit 5.5.6
~/esp/esp-idf/install.sh esp32c6

# dieses Repo flach klonen: nur der aktuelle Stand (die volle Historie ist wegen alter 3MF-/STL-Fassungen ~640 MB)
git clone --depth 1 https://github.com/ElektroGandhi/OpenPetFeed.git && cd OpenPetFeed

. ~/esp/esp-idf/export.sh
idf.py build                       # lädt LVGL 8.4, esp_lvgl_port, mdns (Versionen in dependencies.lock)
idf.py -p /dev/ttyACM0 flash monitor
```
</details>

<details>
<summary><b>Tests ohne Board</b></summary>

| Befehl | Prüft |
|---|---|
| **`tools/run_tests.sh [schnell]`** | **alle C-, Python- und Web-Tests unten auf einmal** (ohne Augen-Vorschau und Gehäuse-Prüfungen; `schnell` ohne Display-Simulator und Web-App); dazu `tools/check_docs.py`: tote Links, Versionen, Prüfsummen, Zugangsdaten, Richtwerte |
| `tools/display_sim/run.sh [ordner]` | echte Display-Oberfläche (LVGL) am PC: Bilder aller Seiten, keine abgeschnittenen Texte, Budget für den LVGL-Speicher |
| `python3 tools/augen_gif.py out.gif`, `tools/eye_preview.c` | Augen-Renderer: Animation und alle Zustände |
| `tools/test_catstats.sh` | Statistik auf dem Board = Formeln der Web-App, auch mit Zufallsverläufen |
| `tools/test_kcal.sh` | Kalorien: Board (`main/kcal.c`) = Web-App, 128 Fälle, Tagesziel, Energieformel |
| `tools/test_catinfo.sh` | Name/Foto/Chip-Speicher: A/B-Plätze, abgebrochener Upload, Stromausfall, Chip → Tier, Übernahme aus 1.4 |
| `tools/test_pets.sh` | Tiere und Futter: Übernahme aus 1.4, Futterverlauf (sortiert, Korrektur, Löschen), kcal je Tier nach Chip an mehreren Näpfen, „Meine Sorten“ (speichern, voll bei 16, löschen, Übernahme aus den Näpfen), Sorten mit Packungsangaben in `nvs2` und Rückfall auf 1.6.0 |
| `tools/test_health.sh` | Gesundheit (`main/health.c`, `web_health.c`): Tage in Ortszeit samt Zeitumstellung, Zusätze, Medikamentenpläne (nächste Gabe, fällig), Klo- und Gewichtstage, Ring von 180 Tagen, `klo.jsonl` auf der SD-Karte, HTTP-Schnittstelle |
| `tools/test_diary.sh` | Tagebuch auf der SD-Karte (`main/diary.c`): neueste zuerst, je Tier, Blättern, Löschen samt Foto, Kartenwechsel, kaputte Zeilen, Gaben für die Medikamente, ohne Karte |
| `tools/test_memwatch.sh` | Speicherwächter (`main/memwatch.c`): Tiefstwert, wann, was lief |
| `tools/test_mqtt_ha.sh` | MQTT: Discovery-JSON, HA-Vorlagen (Jinja2), Befehle, Gesundheit je Tier, Klo-Besuche (`klo/set`), Neustart des Clients |
| `tools/webtest/run.sh` | Web-App gegen einen Board-Mock: Upload, zweites Handy, ohne Verbindung, 320 px, Kontrast, Tippflächen, Speicher, Update, große Schale, Chips; `test_gesundheit.mjs`: Reiter „Tier“ mit Gesundheit, Tagebuch mit und ohne SD-Karte, Formatieren, Spruch ohne Verbindung |
| `python3 tools/test_surepet.py` | Funkprotokoll: Decoder/Encoder |
| `hardware/gehaeuse/generator/` | `wall_check.py`, `insertion_test.py`, `bambu/support_check.py`: Wände, Rastungen, Stützen |

Benötigt: gcc, zlib, Node.js, Python 3 mit `jinja2`, ESP-IDF (cJSON für den MQTT-Test); für Display-Simulator `idf.py build` (lädt LVGL); für die Web-Tests
`npm install` in `tools/webtest/` und Chromium (`npx playwright install chromium-headless-shell`).
</details>

<details>
<summary><b>Was wo liegt</b></summary>

| | |
|---|---|
| `main/` | Firmware: Funk (`radio.c`, `surepet_proto.c`, `hub.c`), Oberfläche und Augen (`ui_hub.c`, `eye_draw.c`), WLAN und App (`net.c`, `web.c`), Verlauf und Statistik (`catlog.c`, `catstats.c`), Name/Foto/Chips (`catinfo.c`), Tiere, Futter, „Meine Sorten“ (`pets.c`, `kcal.c`), Gesundheit (`health.c`, `web_health.c`), Tagebuch (`diary.c`, `web_diary.c`), zweiter NVS-Bereich `nvs2` (`store2.c`), Einstellungen (`settings.c`), Speicherwächter (`memwatch.c`), MQTT (`mqtt_ha.c`), Updates (`ota.c`), SD-Karte (`storage.c`), USB-Konsole (`console.c`) |
| `web/` | die App – eine einzige HTML-Datei, steckt in der Firmware |
| `hardware/gehaeuse/` | 3MF, STL, Bilder und der Generator, aus dem alles erzeugt wird ([README](hardware/gehaeuse/README.md)) |
| `docs/` | [Aufbau](docs/AUFBAU.md), [Stückliste](docs/STUECKLISTE.md), [API](docs/API.md), [Funkprotokoll](docs/PROTOKOLL.md), [Entwicklung](docs/ENTWICKLUNG.md) |
| `tools/` | Flashen, Mitschnitte, Display-Simulator, Tests |
| `firmware/` | fertige Firmware, dazu der am Napf erprobte Prototyp |
</details>

## Danke

An alle, die das Funkprotokoll des Feeder Connect vor uns entschlüsselt haben:
[mretallack/catfeeder](https://github.com/mretallack/catfeeder) und
[PetHubLocal](https://github.com/PetHubLocal/pethublocal) (Peter Lambrechtsen). Ohne eure Vorarbeit hätte Milow nie
den ersten Satz verstanden. Mehr dazu in [docs/PROTOKOLL.md](docs/PROTOKOLL.md).

## Rechtliches

OpenCatFeed ist ein unabhängiges Hobbyprojekt und steht in **keiner Verbindung zu Sure Petcare**. „SurePet“,
„Sure Petcare“ und „Feeder Connect“ sind Marken ihrer Inhaber und werden nur genannt, um zu beschreiben, mit welchem
Gerät die Firmware zusammenarbeitet. Es werden keine Logos, Grafiken oder Software von Sure Petcare verwendet; das
Funkprotokoll wurde zur Herstellung der Interoperabilität analysiert. Nutzung auf eigene Gefahr – Milow ersetzt nicht
den Blick in den Napf.

## Lizenz

Code (`main/`, `web/`, `tools/`, `custom_components/`, `hardware/gehaeuse/generator/`): [MIT](LICENSE) ·
Modelle, Bilder und Doku: [CC BY-SA 4.0](LICENSE-CC-BY-SA-4.0.txt) ·
`components/`: Fremdcode mit eigenen Lizenzen ([NOTICE](components/NOTICE.md)) · Übersicht: [LICENSES.md](LICENSES.md)

<p align="center"><sub>Ideas by BLOTTO, vibed by OPUS</sub></p>

Mitmachen: [CONTRIBUTING.md](CONTRIBUTING.md) · Änderungen: [CHANGELOG.md](CHANGELOG.md) · Sicherheit: [SECURITY.md](SECURITY.md) · Lernnotizen: [docs/LEARNINGS.md](docs/LEARNINGS.md)

<p align="center"><sub>Gemacht mit 🐾 für Milow – und für alle Katzen, die ihren Napf mit niemandem teilen wollen.</sub></p>

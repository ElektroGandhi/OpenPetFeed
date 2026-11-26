# Aufbau – vom Druck bis zur Katze im Home Assistant

Teile siehe [STUECKLISTE.md](STUECKLISTE.md), Gehäuse-Details in [../hardware/gehaeuse/README.md](../hardware/gehaeuse/README.md).
Zeitbedarf: ca. 14 h Druck (drei Platten, die längste 10,6 h), 1 h Löten und Zusammenbau, 15 min Einrichten.

## 1. Gehäuse drucken
1. Die drei Projektdateien aus `hardware/gehaeuse/3mf/` nacheinander in Bambu Studio öffnen und drucken:
   `Milow_<Drucker>_braun.3mf`, `_steckteile`, `_schwarz` (Drucker: X1C, P1S oder A1; fertig eingestellt und gesliced).
   Braun und Steckteile brauchen das AMS mit vier Spulen (Slot 1 braun, 2 schwarz, 3 weiß, 4 beige). Die braune
   Platte dauert knapp 11 h. Auf der Steckteil-Platte druckt der Drucker ein Teil nach dem anderen, jedes in seiner
   Farbe (2,1 h, nur drei Farbwechsel). Die schwarze Platte ist nur die Kopfkappe (1,1 h): Mit 50 mm ist sie zu hoch,
   um mit anderen Teilen nacheinander gedruckt zu werden.
   Andere Slicer: `Milow_Standard.3mf` (Farben als 3MF-Materialien) oder die STLs in `stl/` –
   dann Stützen nur außen setzen: Körper „nur vom Druckbett“ (normale, keine Baumstützen), Kopf ohne Stützen in
   Halsbuchse, Kabelkanal, Hohlraum hinter dem Display und Brillenschacht.
2. Filamente und Mengen: [Stückliste](STUECKLISTE.md).
3. Stützen entfernen (außen an Kopf und Körper, an den Innenseiten der Steckteile). In den Hohlräumen gibt es keine.

## 2. Firmware aufspielen
Am einfachsten **vor** dem Zusammenbau: Board per USB-C an den Rechner.
- **Fertige Firmware:** siehe [../README.md](../README.md#firmware-flashen) (eine Datei für die Erstinstallation).
- **Selbst bauen:** siehe [../README.md](../README.md#für-bastler).

Beim ersten Flashen immer die **Partitionstabelle mitflashen**. Danach gehen Updates ohne Kabel: per WLAN aus der
Web-App oder als Datei auf der SD-Karte. Kopplung, WLAN und Verlauf bleiben dabei erhalten.
Später kommt man an die USB-C-Buchse, indem man die Brille aus dem Kopf zieht (Schlitz für den Stecker an beiden Seiten).

## 3. Elektronik vorbereiten
1. Stiftleiste an das Waveshare-Board löten, Stifte nach hinten (mindestens die Reihe mit **VBUS** und **GND**).
2. Zwei Dupont-Kabel (Buchse auf offenes Ende, ca. 20 cm) auf **VBUS** und **GND** stecken. Farben merken
   (z. B. rot = VBUS, schwarz = GND).
3. Die Micro-USB-Platine **noch nicht** anlöten – die offenen Enden müssen erst durch den Kater.

## 4. Zusammenbauen (alles rastet oder steckt)
0. **Steckteile einsetzen** – jedes in seine Tasche, die Stifte zeigen die Richtung: in den Körper die Blässe (von
   vorn) und die Rückendecke (von hinten); auf den Kopf die Kopfkappe (von hinten aufsetzen, die Stirnstreifen
   und Kopfseiten-Zacken federn kurz auf), danach die beiden Bügel von der Seite und die beiden beigen Innenohren
   von vorn in die Ohren. Schnauze, Nase, Kinn und Pfoten sind schon farbig gedruckt.
   Fest andrücken, bis die Teile bündig sitzen; die Quetschrippen der Stifte halten sie.
1. **Display → Brille:** Display von vorne in die Brille legen, von hinten mit 4 × M2 × 4 in die Abstandsbolzen
   schrauben. Die Stiftleiste ragt durch die Öffnung nach hinten.
2. **Kabel durch den Kater:** die offenen Enden von vorne durch den Brillenschacht in den Kopf schieben, durch den
   Kabelkanal nach unten aus der Halsbuchse heraus, dann von oben durch den Zapfen in den Körper. Mit einer Pinzette
   durch die Öffnung am Schwanzansatz greifen und die Enden dort herausziehen. Die Dupont-Buchsen bleiben am Display.
3. **Brille → Kopf:** gerade eindrücken, bis beide Zungen einrasten. Die schwarze Manschette gleitet dabei über den
   Kasten am Kopf.
4. **Kopf → Körper:** Kopf auf den Zapfen setzen (die zwei Nocken geben die Richtung vor) und einrasten.
   Kabel dabei hinten nachziehen.
5. **Jetzt löten:** die Enden an die Micro-USB-Platine, VBUS → VBUS, GND → GND. Kabel direkt anlöten – eine
   Stiftleiste auf der Micro-USB-Platine passt nicht in den USB-Einsatz.
6. **Platine → USB-Einsatz:** von hinten in die Schienen schieben, bis sie einklickt (Buchse nach außen).
7. **USB-Einsatz → Körper:** überschüssiges Kabel in den Körper schieben, Einsatz am Schwanzansatz eindrücken, bis die
   Haken einrasten. Herausnehmen: kleinen Schraubendreher in die Kerbe unter der Platte stecken und heraushebeln.
8. Netzteil anstecken. Stehen die Augen auf dem Kopf: Display antippen, zur Hub-Seite (Seite 5) wischen, „↻ 180“.

## 5. Einrichten
1. **WLAN:** Beim ersten Start zeigt das Display die Hub-Seite mit dem Setup-WLAN **OpenCatFeed-Setup** und dem
   **Passwort dieses Geräts** (groß, gelb; jedes Gerät hat ein eigenes). Handy damit verbinden, im Browser
   `http://192.168.4.1` öffnen, Heim-WLAN aus der Liste wählen, Passwort eintragen, speichern. Das Board startet
   neu und verbindet sich.
   Neues Heim-WLAN (neuer Router, neues Passwort)? Auf der Hub-Seite lange auf den WLAN-Text drücken: Das Board
   öffnet für 10 Minuten wieder das Setup-WLAN (der Napf-Funk pausiert so lange).
2. **Web-App:** Im Heim-WLAN `http://opencatfeed.local` öffnen (oder die IP-Adresse von der Hub-Seite).
   iPhone: Teilen → „Zum Home-Bildschirm“. Auf Bild oder Namen tippen und Name und Foto der Katze eintragen –
   das liegt auf dem Board, alle Handys sehen dieselbe Katze.
3. **Napf koppeln:** Am Display auf der Hub-Seite „Koppeln“ tippen, dann innerhalb von 2 Minuten am Feeder Connect
   die Connect-Taste drücken. Die Kopplung überlebt Neustarts und Updates.
4. **Tara und Zielgewicht:** Seite 2 am Display oder „Napf“ in der Web-App. Tara: Schalen leeren, zweimal tippen.
5. **Home Assistant (optional):** In der Web-App unter „Napf“ → „Home Assistant (MQTT)“ (oder
   `http://opencatfeed.local/mqtt`) den Broker eintragen, z. B. `mqtt://homeassistant.local:1883`, mit Benutzer und
   Passwort. Das Gerät „OpenCatFeed“ erscheint in der MQTT-Integration von selbst. Details: [API.md](API.md).

## 6. Was das Display zeigt
- Klappe zu: zwei Katzenaugen hinter der Sonnenbrille, links grün, rechts bernstein. Jedes Auge ist so weit offen,
  wie sein Napf gefüllt ist (im Verhältnis zum Zielgewicht oder zur letzten Befüllung); leer = Lid zu.
- Nassfutter-Napf (einstellbar) leer: dieses Auge macht das andere nach.
- Katze am Napf: Glas wird heller, große zappelige Pupillen; nach einer Mahlzeit kurz zufriedene „^ ^“.
- Antippen: normale Ansicht mit 5 Seiten (Napf, Tara/Ziel, Verlauf, Statistik, Hub); nach 15 s zurück zu den Augen.
- Nachtruhe (einstellbar): Display aus, Antippen weckt für 30 s.

## Fehlersuche
| Problem | Abhilfe |
|---|---|
| Passwort des Setup-WLANs vergessen | steht auf der Hub-Seite, solange das Setup-WLAN offen ist; außerdem im seriellen Log beim Start |
| Anderes WLAN eintragen | `http://opencatfeed.local/wifi` – oder auf der Hub-Seite lange auf den WLAN-Text drücken (Setup-WLAN für 10 min) |
| `opencatfeed.local` nicht erreichbar | IP-Adresse von der Hub-Seite am Display verwenden (manche Android-Handys kennen kein mDNS) |
| App zeigt „Keine Verbindung zum Napf-Hub“ | Handy im selben WLAN? Board an? „Nochmal versuchen“ |
| Napf zeigt „offline“ / roter Punkt | Abstand verringern; nach Neu-Koppeln ggf. Batterien des Napfs kurz entnehmen |
| „Batterien kurz raus“ am Display | Napf einmal neu starten (Batterien kurz raus) – danach sind die Werte lesbar |
| Update über WLAN schlägt fehl | Schalter „Updates über WLAN“ (Web-App → Napf → Firmware) an? Es geht nur `opencatfeed.bin`, keine Komplettdatei. Läuft die neue Version nicht an, ist nach 5 min die alte wieder da |
| SD-Karte wird nicht erkannt | als FAT32 formatieren; die Web-App zeigt unter „Speicher“ den Grund |
| Board meldet sich im WLAN, ist aber nicht erreichbar | USB-Konsole: `status` zeigt WLAN und freien Speicher; nach 45 s ohne Fortschritt startet das Board den Verbindungsversuch selbst neu |
| Augen sitzen nicht mittig hinter der Brille | in `main/ui_hub.c` das Vorzeichen in `eye_cx()` tauschen, neu bauen |
| Brille sitzt zu stramm / zu locker | Überdeckung `W_BUMP` in `hardware/gehaeuse/generator/build3.py` anpassen, neu erzeugen |

# Aufbau – vom Druck bis zur Katze im Home Assistant

Teile siehe [STUECKLISTE.md](STUECKLISTE.md), Gehäuse-Details in [../hardware/gehaeuse/README.md](../hardware/gehaeuse/README.md).
Zeitbedarf: ca. 14 h Druck (vier Platten, die längste 10,5 h), 1 h Löten und Zusammenbau, 15 min Einrichten.

## 1. Gehäuse drucken
1. Die vier Projektdateien aus `hardware/gehaeuse/3mf/` in Bambu Studio öffnen und drucken (Bambu Lab P1S, fertig
   eingestellt und gesliced): `Milow_P1S_braun.3mf`, `_schwarz`, `_weiss`, `_beige`. Die braune Platte braucht das
   AMS mit vier Spulen (Slot 1 braun, 2 schwarz, 3 weiß, 4 beige) und dauert knapp 11 h: unten mehrfarbig, darüber
   braun mit Taschen für die Steckteile. Schwarz (2,3 h), weiß (0,6 h) und beige (0,2 h) sind einfarbig.
   Andere Slicer: `Milow_Standard.3mf` (Farben als 3MF-Materialien) oder die STLs in `stl/` –
   dann Stützen nur außen setzen: Körper „nur vom Druckbett“ (normale, keine Baumstützen), Kopf ohne Stützen in
   Halsbuchse, Kabelkanal, Hohlraum hinter dem Display und Brillenschacht.
2. Filamente und Mengen: [Stückliste](STUECKLISTE.md).
3. Stützen entfernen (außen an Kopf und Körper, an den Innenseiten der Steckteile). In den Hohlräumen gibt es keine.

## 2. Firmware aufspielen
Am einfachsten **vor** dem Zusammenbau: Board per USB-C an den Rechner.
- **Fertige Firmware:** siehe [../README.de.md](../README.de.md#firmware-flashen) (eine Datei für die Erstinstallation).
- **Selbst bauen:** siehe [../README.de.md](../README.de.md#für-bastler).

Beim ersten Flashen immer die **Partitionstabelle mitflashen**. Danach gehen Updates ohne Kabel: per WLAN aus der
Web-App oder als Datei auf der SD-Karte. Kopplung, WLAN und Verlauf bleiben dabei erhalten.
Später kommt man an die USB-C-Buchse, indem man die Brille aus dem Kopf zieht (Schlitz für den Stecker an beiden Seiten).

## 3. Elektronik vorbereiten
1. Stiftleiste an das Waveshare-Board löten, Stifte nach hinten (mindestens die Reihe mit **VBUS** und **GND**).
2. Zwei Dupont-Kabel (Buchse auf offenes Ende, ca. 20 cm) auf **VBUS** und **GND** stecken. Farben merken
   (z. B. rot = VBUS, schwarz = GND).
3. Die Micro-USB-Platine **noch nicht** anlöten – die offenen Enden müssen erst durch den Kater.

## 4. Zusammenbauen

Gedacht ist: Alles rastet oder steckt. Beim ersten Druck (Gehäuse 1.4.3) klappte das nicht überall. Stifte mussten
abgeschnitten und vieles geklebt werden, einige Teile kamen schon gebrochen aus dem Drucker. Kleber bereithalten.
Das Gehäuse ist ein Provisorium; mehr dazu in der [Gehäuse-README](../hardware/gehaeuse/README.md).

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
3. **Brille → Kopf:** gerade eindrücken, bis beide Zungen einrasten. Das schwarze Brillengehäuse liegt dann am
   Gesicht an.
4. **Kopf → Körper:** Kopf auf den Zapfen setzen (die zwei Nocken geben die Richtung vor) und einrasten.
   Kabel dabei hinten nachziehen.
5. **Jetzt löten:** die Enden an die Micro-USB-Platine (15 × 14 mm), VBUS → VBUS, GND → GND, für Daten zusätzlich
   D+ → GPIO13 und D− → GPIO12 am Board (Belegung: [LEARNINGS.md](LEARNINGS.md#verdrahtung-board-von-hinten-usb-c-oben)).
   Kabel direkt anlöten, ohne Stiftleiste.
6. **Platine → USB-Halbschalen:** die Platine mit der Buchse nach vorn (zur Deckplatte) in die Nut der linken Hälfte
   legen, die Kabel nach hinten in die Kabelkammer falten (Reserve von 5–10 cm passt hinein) und durch den halben
   Ausgang führen. Die rechte Hälfte von der Seite aufsetzen: Die Platine richtet beide Hälften aus.
   ![USB-Halbschalen](../hardware/gehaeuse/bilder/usb_halbschalen.png)
7. **Einsatz → Körper:** beide Hälften zusammenhalten und mit der Deckplatte nach außen ganz in die Öffnung am
   Schwanzansatz schieben, bis die vier Rastarme hinter der Tunnelkante einrasten. Was an Kabel nicht in die Kammer
   passt, vorher in den Körper schieben. Herausnehmen: kleinen Schraubendreher in die Kerbe unter der Platte stecken
   und heraushebeln.
8. Netzteil anstecken. Stehen die Augen auf dem Kopf: Display 5 s gedrückt halten (Countdown), zur Hub-Seite (Seite 4)
   wischen, „↻ 180“.

## 5. Einrichten
1. **WLAN:** Ab Werk ist die App aus (seit Firmware 1.7.0): Das Board hat dann kein WLAN, Napf und Display laufen
   trotzdem. Zum Einrichten am Display zur Hub-Seite wischen und „App: aus“ zweimal tippen. Das Board startet neu
   und zeigt auf der Hub-Seite das Setup-WLAN **OpenCatFeed-Setup** mit dem **Passwort dieses Geräts** (groß, gelb;
   jedes Gerät hat ein eigenes). Handy damit verbinden, im Browser `http://192.168.4.1` öffnen, Heim-WLAN aus der
   Liste wählen, Passwort eintragen, speichern. Das Board startet neu und verbindet sich.
   Neues Heim-WLAN (neuer Router, neues Passwort)? Auf der Hub-Seite lange auf den WLAN-Text drücken: Das Board
   öffnet für 10 Minuten wieder das Setup-WLAN (der Napf-Funk pausiert so lange).
2. **Web-App:** Im Heim-WLAN `http://opencatfeed.local` öffnen (oder die IP-Adresse von der Hub-Seite).
   iPhone: Teilen → „Zum Home-Bildschirm“. Im Reiter „Tier“ auf Bild oder Namen tippen und Name und Foto der Katze
   eintragen – das liegt auf dem Board, alle Handys sehen dieselbe Katze. Alles, was man nur einmal einstellt, liegt
   hinter dem **Zahnrad** oben rechts: WLAN, Home Assistant, Näpfe, Chips, Display, Speicher, Firmware.
3. **Napf koppeln:** Am Display auf der Hub-Seite „Koppeln“ tippen, dann innerhalb von 2 Minuten am Feeder Connect
   die Connect-Taste drücken. Die Kopplung überlebt Neustarts und Updates.
   **Weitere Näpfe** (bis zu 4): genauso koppeln, am Display oder in der Web-App unter Zahnrad → „Näpfe“ →
   „Weiteren Napf koppeln“. Tiere (bis zu 4) sind unabhängig vom Napf: im Reiter „Tier“ mit „Weiteres Tier“ Name,
   Foto und Art (Katze oder Hund) eintragen; jede Mahlzeit gehört dem Tier ihres Chips.
   **Chip zuordnen:** am Display auf der Hub-Seite „Chip anlernen“ tippen und das Tier an den Napf lassen. Der
   nächste Chip gehört dann Tier 1 (gibt es noch keins, entsteht die Katze „Milow“). Weitere Tiere: in der Web-App
   unter Zahnrad → „Chips“. Welche Chips die Klappe öffnen, lernt der Napf selbst mit seiner Taste.
4. **Futter und Kalorien:** In der Web-App im Reiter „Tier“ unter „Gesundheit“ den Schalter „Kalorien und
   Ernährung“ einschalten (ab Werk aus). Gewicht und Aktivität eintragen, dann unter „Futter in Napf N“ je Schale
   das Futter: eine Sorte aus „Meine Sorten“ antippen, eine neue Sorte von der Packung eintragen (kcal je 100 g oder
   die analytischen Bestandteile, dazu bis zu 4 Zusatzstoffe; sie bleibt für alle Handys gespeichert, höchstens 16),
   eine Mischung aus bis zu 4 Sorten oder ohne Packung einen Richtwert. Daraus rechnet der Napf die Kalorien jeder
   Mahlzeit und das Tagesziel. Mit Bestandteilen zeigt „Nährwerte (7 Tage)“ Protein und Fett im Vergleich mit den
   Mindestwerten der FEDIAF.
5. **Gesundheit (optional):** Mit dem Schalter „Medikamente“ erscheinen die Pläne (bis zu 6 je Tier). Das Tagebuch
   braucht eine SD-Karte im Hub (FAT32; formatieren geht unter Zahnrad → „Speicher“). Ohne Karte zählt „Gegeben“ nur
   für den Plan. Die Werte vom Katzenklo schickt Home Assistant (siehe [API.md](API.md)).
6. **Tara und Zielgewicht:** Seite 2 am Display oder „Napf“ in der Web-App. Tara: Schalen leeren, zweimal tippen.
7. **Home Assistant (optional):** In der Web-App unter Zahnrad → „Home Assistant (MQTT)“ (oder
   `http://opencatfeed.local/mqtt`) den Broker eintragen, z. B. `mqtt://homeassistant.local:1883`, mit Benutzer und
   Passwort. Das Gerät „OpenCatFeed“ (je weiterem Napf und je Tier ein eigenes) erscheint in der MQTT-Integration von selbst. Details: [API.md](API.md).

## 6. Was das Display zeigt
- Klappe zu: zwei Katzenaugen hinter der Sonnenbrille, links grün, rechts bernstein. Jedes Auge ist so weit offen,
  wie sein Napf gefüllt ist (im Verhältnis zum Zielgewicht oder zur letzten Befüllung); leer = Lid zu.
- Schale mit dem Lieblingsfutter (einstellbar: Web-App → „Napf“ → „Lieblingsfutter“) leer: dieses Auge macht das
  andere nach.
- Katze am Napf: Glas wird heller, große zappelige Pupillen; nach einer Mahlzeit kurz zufriedene „^ ^“.
- **Gesperrt** (Normalzustand, damit Kinderhände und Pfoten nichts verstellen): Finger auf das Display legen – nach
  1 s erscheint ein Countdown, nach 5 s öffnet die normale Ansicht mit 4 Seiten (Napf, Tara/Ziel, Verlauf, Hub).
  Nach 15 s ohne Berührung wieder Augen und gesperrt. Ohne gekoppelten Napf gibt es keine Sperre.
- **Hub-Seite:** „Koppeln“; „Chip anlernen“ (120 s lang gehört der nächste Chip, den ein Napf meldet, Tier 1;
  noch einmal tippen bricht ab); „App: an/aus“ (zweimal tippen, das Board startet neu; aus = kein WLAN, keine App, kein
  Home Assistant, Napf und Display laufen weiter); „↻ 180“; darunter WLAN (lange drücken: Setup-WLAN), Funk und
  „Entkoppeln“ (lange drücken).
- **Mehrere Näpfe:** gesperrt über die Augen wischen – die Augen des nächsten Napfs, kurz mit dem Namen des Tiers.
  Alle Seiten zeigen dann diesen Napf. Das Display bleibt im Katzen-Look, auch bei einem Hund.
- Nachtruhe (einstellbar): Display aus, Antippen weckt für 30 s.

## Fehlersuche
| Problem | Abhilfe |
|---|---|
| Passwort des Setup-WLANs vergessen | steht auf der Hub-Seite, solange das Setup-WLAN offen ist; außerdem im seriellen Log beim Start |
| Anderes WLAN eintragen | `http://opencatfeed.local/wifi` – oder auf der Hub-Seite lange auf den WLAN-Text drücken (Setup-WLAN für 10 min) |
| `opencatfeed.local` nicht erreichbar | IP-Adresse von der Hub-Seite am Display verwenden (manche Android-Handys kennen kein mDNS) |
| App zeigt einen frechen Spruch statt der Werte | kein Kontakt zum Hub: Handy im selben WLAN? Board an? „Nochmal versuchen“ |
| Hub-Seite meldet „Kein WLAN: App ist aus“ | „App: aus“ zweimal tippen, das Board startet neu (ohne eingetragenes WLAN ins Setup-WLAN) |
| Napf zeigt „offline“ / roter Punkt | Abstand verringern; nach Neu-Koppeln ggf. Batterien des Napfs kurz entnehmen |
| „Batterien kurz raus“ am Display | Napf einmal neu starten (Batterien kurz raus) – danach sind die Werte lesbar |
| Update über WLAN schlägt fehl | Schalter „Updates über WLAN“ (Web-App → Zahnrad → Firmware) an? Es geht nur `opencatfeed.bin`, keine Komplettdatei. Läuft die neue Version nicht an, ist nach 5 min die alte wieder da |
| SD-Karte wird nicht erkannt | Die Web-App zeigt unter Zahnrad → „Speicher“ den Grund. Dort lässt sich die Karte formatieren (FAT32, Name „OPENCATFEED“, zweimal tippen; alles darauf ist danach weg). Eine neu eingesteckte Karte bindet das Board binnen 60 s ein |
| Tagebuch: „braucht eine SD-Karte“ | Karte einstecken (FAT32); Tagebuch und Fotos liegen nur dort |
| Board meldet sich im WLAN, ist aber nicht erreichbar | USB-Konsole: `status` zeigt WLAN und freien Speicher; nach 45 s ohne Fortschritt startet das Board den Verbindungsversuch selbst neu |
| Augen sitzen nicht mittig hinter der Brille | in `main/ui_hub.c` das Vorzeichen in `eye_cx()` tauschen, neu bauen |
| Brille sitzt zu stramm / zu locker | Überdeckung `W_BUMP` in `hardware/gehaeuse/generator/build3.py` anpassen, neu erzeugen |

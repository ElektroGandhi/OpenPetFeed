# Aufbau – vom Druck bis zur Katze im Home Assistant

Teile siehe [STUECKLISTE.md](STUECKLISTE.md), Gehäuse-Details in [../hardware/gehaeuse/README.md](../hardware/gehaeuse/README.md).
Zeitbedarf: ca. 24 h Druck, 1 h Löten und Zusammenbau, 15 min Einrichten.

## 1. Gehäuse drucken
1. Die passende Projektdatei aus `hardware/gehaeuse/3mf/` in Bambu Studio öffnen:
   `CoolCat_DisplayHub_X1C.3mf`, `…_P1S.3mf` oder `…_A1.3mf` (fertig eingestellt und gesliced, 5 Filamente).
   Andere Slicer: `CoolCat_DisplayHub_Standard.3mf` (Farben als 3MF-Materialien) oder die STLs in `stl/` –
   dann Stützen nur außen setzen: Körper „nur vom Druckbett“ (normale, keine Baumstützen), Kopf ohne Stützen in
   Halsbuchse, Kabelkanal, Hohlraum hinter dem Display und Brillenschacht.
2. Filamente den AMS-Plätzen zuordnen: 1 braun, 2 schwarz, 3 beige, 4 weiß, 5 rot. Drucken.
3. Stützen entfernen (Kinn/Wangen des Kopfes, Pfoten/Schwanz des Körpers). Innen gibt es keine Stützen.

## 2. Firmware aufspielen
Am einfachsten **vor** dem Zusammenbau: Board per USB-C an den Rechner.
- **Fertige Firmware:** siehe [../README.md](../README.md#fertige-firmware-flashen) (Bootloader, Partitionstabelle, App).
- **Selbst bauen:** siehe [../README.md](../README.md#selbst-bauen).

Beim ersten Flashen immer die **Partitionstabelle mitflashen**. Spätere Updates behalten Kopplung, WLAN und Verlauf.
Später kommt man an die USB-C-Buchse, indem man die Brille aus dem Kopf zieht (Schlitz für den Stecker an beiden Seiten).

## 3. Elektronik vorbereiten
1. Stiftleiste an das Waveshare-Board löten, Stifte nach hinten (mindestens die Reihe mit **VBUS** und **GND**).
2. Zwei Dupont-Kabel (Buchse auf offenes Ende, ca. 20 cm) auf **VBUS** und **GND** stecken. Farben merken
   (z. B. rot = VBUS, schwarz = GND).
3. Die Micro-USB-Platine **noch nicht** anlöten – die offenen Enden müssen erst durch den Kater.

## 4. Zusammenbauen (alles rastet)
1. **Display → Brille:** Display von vorne in die Brille legen, von hinten mit 4 × M2 × 4 in die Abstandsbolzen
   schrauben. Die Stiftleiste ragt durch die Öffnung nach hinten.
2. **Kabel durch den Kater:** die offenen Enden von vorne durch den Brillenschacht in den Kopf schieben, durch den
   Kabelkanal nach unten aus der Halsbuchse heraus, dann von oben durch den Zapfen in den Körper. Mit einer Pinzette
   durch die Öffnung am Schwanzansatz greifen und die Enden dort herausziehen. Die Dupont-Buchsen bleiben am Display.
3. **Brille → Kopf:** eindrücken, bis beide Zungen einrasten.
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
   Ist das Heim-WLAN später einmal nicht erreichbar (neuer Router, neues Passwort), öffnet sich nach etwa einer
   halben Minute wieder das Setup-WLAN – das Display zeigt dann wieder Name und Passwort.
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
| Anderes WLAN eintragen | `http://opencatfeed.local/wifi` – oder altes WLAN aus: nach ~30 s öffnet sich das Setup-WLAN |
| `opencatfeed.local` nicht erreichbar | IP-Adresse von der Hub-Seite am Display verwenden (manche Android-Handys kennen kein mDNS) |
| App zeigt „Keine Verbindung zum Napf-Hub“ | Handy im selben WLAN? Board an? „Nochmal versuchen“ |
| Napf zeigt „offline“ / roter Punkt | Abstand verringern; nach Neu-Koppeln ggf. Batterien des Napfs kurz entnehmen |
| „Batterien kurz raus“ am Display | Napf einmal neu starten (Batterien kurz raus) – danach sind die Werte lesbar |
| Augen sitzen nicht mittig hinter der Brille | in `main/ui_hub.c` das Vorzeichen in `eye_cx()` tauschen, neu bauen |
| Brille sitzt zu stramm / zu locker | Überdeckung `W_BUMP` in `hardware/gehaeuse/generator/build3.py` anpassen, neu erzeugen |

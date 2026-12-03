# Konzept 2.0: mehrere Näpfe, Hund und Katze, Kalorien, Display-Sperre

Stand 02.12.2026. Entscheidungen des Nutzers, alles kommt als **ein** Update (Firmware 1.4.0, App, Doku).
**Umgesetzt in 2.0.0** (siehe CHANGELOG); was am echten Gerät noch offen ist: docs/ENTWICKLUNG.md.
**2.1.0 (Firmware 1.5.0) ändert drei Entscheidungen**, siehe „Nachtrag 2.1.0“ unten. **2.2.0 (Firmware 1.6.0) ersetzt
die Futterdatenbank**, siehe „Nachtrag 2.2.0“.

## Entscheidungen

| Thema | Entscheidung |
|---|---|
| Näpfe | bis zu 4 Feeder Connect an einem Board (Funk kann das schon: `HUB_MAX_DEVS 4`) |
| Tiere | **ein Tier je Napf**: Name, Foto, Hund oder Katze, Gewicht, Faktor, Kalorienziel |
| Fremde Tiere | wie bisher über Chipnummern: ein Chip ohne Namen zählt nicht mit |
| Futter | Datenbank Hund **und** Katze, trocken und nass; geprüfter Import aus Open Pet Food Facts (ODbL) plus Eingabe von der Packung |
| Kalorien | kcal je Mahlzeit, Tag, Woche; Tagesziel aus dem Gewicht (70 × kg^0,75 × Faktor), von Hand überschreibbar |
| App-Aussehen | alle Näpfe Katze: Katzen-Look (wie bisher). Alle Hund: Hunde-Look. Gemischt: neutraler Look |
| Display | bleibt im Katzen-Look. Mehr als ein Napf: Augen je Napf durchwischen, dabei einige Sekunden den Namen zeigen |
| Display-Sperre | Bedienung erst nach **5 s Drücken**: nach 1 s erscheint ein Countdown, bei 0 öffnet das Menü. Auch mit nur einem Napf |
| Zweiter Napf | noch nicht vorhanden: Test am PC (Simulator, Mock) und mit dem einen echten Napf; Abnahme mit zwei Näpfen später |

## Futterdaten

- Quelle: Gesamtexport von Open Pet Food Facts (`openpetfoodfacts-products.jsonl.gz`). Die Such-API sperrt nach
  einer Seite mit HTTP 401, der Export ist der vorgesehene Weg für Massendaten.
- Energie wird **nicht** übernommen, sondern aus den analytischen Bestandteilen nachgerechnet
  (modifizierte Atwater-Faktoren nach FEDIAF/NRC): ME = 3,5 × Rohprotein + 8,5 × Rohfett + 3,5 × NfE kcal/100 g,
  NfE = 100 − Protein − Fett − Faser − Asche − Feuchte. Ein deklarierter Wert dient nur zur Gegenprüfung.
- Plausibel: trocken (Feuchte ≤ 14 %) 280–480 kcal/100 g, nass (Feuchte ≥ 60 %) 50–160 kcal/100 g; Summe der
  Bestandteile ≤ 100 %; Protein ≥ 4 %. Was durchfällt, kommt nicht in die Datenbank.
- Fehlt Asche oder Feuchte, wird nichts geschätzt: der Eintrag fällt weg (lieber klein und richtig).
- Richtwerte je Art und Typ (falls die eigene Sorte fehlt), klar als Richtwert gekennzeichnet.
- Datei `web/futter.json`, Lizenz ODbL mit Namensnennung (README, Datei-Kopf).

## Datenmodell auf dem Board

- **Verlauf** (`catlog_rec_t`): bisher freies Byte `reserved[0]` = Napf-Nummer + 1 (0 = alter Eintrag = Napf 1).
  Statistik je Napf.
- **Tiere** (`pets`, NVS): je Napf-Platz (Funkadresse des Napfs als Schlüssel) Name, Art, Gewicht (g), Faktor (%),
  Kalorienziel von Hand (0 = berechnet), Futter je Schale als Liste mit Startzeit (kcal/100 g × 10, Name), damit alte
  Mahlzeiten nach einem Futterwechsel richtig bleiben.
- **Fotos**: Tier 1 behält die Partition `photo`. Tier 2–4 bekommen je 256 KB im bisher ungenutzten Flash ab
  0x730000, zur Laufzeit angemeldet (`esp_partition_register_external`), damit das Update per WLAN geht.

## Display

- Gesperrt (Normalzustand): Augen des gewählten Napfs. Wischen links/rechts: nächster Napf, Name 3 s eingeblendet.
- Finger auf dem Display: nach 1 s Countdown 4-3-2-1, nach 5 s offen. Loslassen bricht ab.
- Offen: die bisherigen Seiten, bezogen auf den gewählten Napf. 15 s ohne Berührung: wieder gesperrt.
- Ohne gekoppelten Napf oder im WLAN-Setup: keine Sperre (sonst kommt man nicht zum Koppeln).

## Web-App

- Napf-Auswahl oben (bei mehr als einem Napf), je Napf: Tier-Profil, Futter je Schale, Kalorien.
- Aussehen nach Art: Katze, Hund, neutral (gemischt). Kontrast ≥ 4,5:1 und Tippflächen ≥ 44 px in allen drei.

## Home Assistant

- Napf 1 behält alle bisherigen Entitäten (keine Umbenennung). Napf 2–4 als eigene Geräte mit Suffix.
- Neu je Napf: kcal heute, kcal letzte Mahlzeit, Ziel in %.

## Nachtrag 2.1.0: Tiere nach Chip, gemeinsame Seite, Kalorien-Schalter

Entscheidungen des Nutzers vom 02.12.2026:

| Thema | Entscheidung |
|---|---|
| Tier und Napf | getrennt: ein Tier kann mehrere Näpfe haben, an einem Napf können mehrere Tiere fressen |
| Zuordnung | **nach Chipnummer**: jede Mahlzeit gehört dem Tier ihres Chips, egal an welchem Napf. Ohne Chip: dem einzigen Tier, wenn es genau eins gibt, sonst niemandem; unbekannter Chip = fremdes Tier |
| Futter | hängt an der Schale des Napfs, mit Verlauf (10 Wechsel je Schale), nachträglich einsortierbar und löschbar, damit die Rechnung nach einem Wechsel stimmt |
| Gemeinsame Seite | ab zwei Tieren: wer wie viel frisst, wer wann, wer mehr oder weniger als empfohlen; in App, Home Assistant (je Tier ein Gerät) und Display (Seite „Heute“; in 3.0.0 entfernt, siehe unten) |
| Kalorien-Tracking | eigener Schalter, ab Werk aus; aus = keine Futterauswahl und keine Kalorien |
| Ausrollen | komplett: Tests, per WLAN aufs Board, Milows Verlauf prüfen, Release 2.1.0 auf Gitea und GitHub |

Umsetzung: `main/pets.c` (Tiere, Futter je Napf, Tageswerte je Tier), `main/catinfo.c` (Chip → Tier), Übernahme
der 1.4-Daten beim ersten Start (Profil von Tier 1 und Futter von Napf 1 aus `p0`; Milows Chip über ihren Namen).
Tests: `tools/test_pets.sh`, `tools/test_catinfo.sh`, `tools/test_mqtt_ha.sh`, Display-Simulator Szenen 22c und 26–29.

Seit 3.0.0 (Firmware 1.7.0) gibt es die Display-Seite „Heute“ nicht mehr, die gemeinsame Seite steht nur noch in der
App unter „Heute“ → „Alle Tiere“ (siehe [KONZEPT_TIER_GESUNDHEIT.md](KONZEPT_TIER_GESUNDHEIT.md)).

## Nachtrag 2.2.0: eigene Sorten statt Datenbank, Mischung, Standardnamen

Entscheidungen des Nutzers vom 02.12.2026:

| Thema | Entscheidung |
|---|---|
| Futterdatenbank | **entfernt** (`web/futter.json`, `tools/futter/`): schlecht nutzbar, weil man meist dasselbe Futter einfüllt |
| Eigene Sorten | bleiben: einmal von der Packung eintragen, danach reicht einmal Antippen. Liste „Meine Sorten“ auf dem Board (16 Plätze, alle Handys sehen sie) |
| Richtwerte | bleiben: Katze trocken 375 / nass 77, Hund trocken 347 / nass 90 kcal je 100 g (Median der geprüften Sorten von 2.0.0) |
| Mischung | bis zu 4 Sorten je Schale, Anteil nach Gewicht in Prozent, zusammen 100 % |
| Tier ohne Namen | Hund „Aayla“, Katze „Milow“; ist der Name vergeben, „Milow 2“ usw. |

Die Zeile „Futter“ unter „Entscheidungen“ und der Abschnitt „Futterdaten“ beschreiben den Stand von 2.0.0 bis 2.1.1.

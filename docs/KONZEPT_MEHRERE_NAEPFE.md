# Konzept 2.0: mehrere Näpfe, Hund und Katze, Kalorien, Display-Sperre

Stand 02.12.2026. Entscheidungen des Nutzers, alles kommt als **ein** Update (Firmware 1.4.0, App, Doku).
**Umgesetzt in 2.0.0** (siehe CHANGELOG); was am echten Gerät noch offen ist: docs/ENTWICKLUNG.md.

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

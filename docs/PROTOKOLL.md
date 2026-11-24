# SurePet Feeder Connect – Funkprotokoll

Stand: 2026-11-20. Alles mit ✅ ist durch `tools/test_surepet.py` an echten Mitschnitten belegt.
Alles mit ❓ ist offen.

## Quellen

| Quelle | Was sie liefert |
|---|---|
| [mretallack/catfeeder](https://github.com/mretallack/catfeeder) | Funk-Zustandsautomat (Pi + MRF24J40), echte Mitschnitte in `docs/Protocol.md` inkl. Hub→Feeder |
| [plambrechtsen/pethublocal](https://github.com/plambrechtsen/pethublocal) `zigsniff/README.md` | XOR-Schlüssel, Aussage „Funk-Payload ab Byte 7 == Cloud-Nachricht“, Wemos-Hub-Code |
| [PetHubLocal/pethublocal](https://github.com/PetHubLocal/pethublocal) `message.py`, `generate.py`, `enums.py` | Nachrichtenformate, Befehlsvorlagen, Testvektoren |
| [pethublocal.github.io](https://pethublocal.github.io) `devices/feeder.md`, `common.md` | Feeder-Doku (Zielgewicht, Tara, Schließverzögerung) |

## Schicht 1: IEEE 802.15.4

- Kanal 15 (Hub-Bootlog „Read channel f“), PAN `0x3421` (Bootlog „Set PANID to 3421“) ❓ ob das PAN pro Hub gleich ist
- Langadressen (8 Byte), PAN-Kompression, Hub = PAN-Coordinator (Wemos-Code)
- Funkchip egal: MRF24J40 im Original-Hub, ESP32-C6 hier. Die MiWi-Logik ist Software.

## Schicht 2: SurePet-Funkrahmen (MAC-Payload)

| Byte 0 | Name | Richtung | Bedeutung |
|---|---|---|---|
| `08` | BEACON | Feeder→Hub | Lebenszeichen alle ~2–5 s. Byte 2 ≠ 0: „ich habe Daten“ |
| `09` | MORE | Hub→Feeder | Antwort auf Beacon mit Daten: „schick“ |
| `0a` | END | beide | Nichts mehr zu tun |
| `01` | DATA | beide | Verschlüsselte Nachricht, siehe unten |
| `02` | DATA-ACK | beide | `02 <seq> <seq der DATA> 00` |
| `13` / `14` | START / START-ACK | Feeder / Hub | Gerät startet bzw. meldet sich an |

Byte 1 ist immer die Funk-Sequenznummer des Senders.

### DATA-Rahmen (Typ 01) ✅

Die gesamte Payload wird mit dem Schlüssel XOR-verknüpft (`surepet.KEY`, 75 Byte). Schlüsselbytes 0–3 sind 0, Bytes 0–3 gehen also im Klartext über die Luft.
Schlüssel = Peters Schlüssel, aber Byte 4 = `0x9e` (aus catfeeders älterem Schlüssel) statt `0x9a`.

```
Byte  0   01
      1   Sequenz
      2   Richtung: 2a = Feeder→Hub, 2d = Hub→Feeder
      3   58
      4   Frame-Länge − 2 ✅ (18→10, 45→2b, 49→2f)
      5   7e  (SurePets geänderte MiWi-Protocol-ID)
   6..n-2 Body = Cloud-Nachricht
    n-1   Prüfbyte
```

**Prüfbyte** ✅: XOR aller entschlüsselten Bytes ab Index 2, Prüfbyte eingeschlossen, = `0xB2`.
Also `chk = 0xB2 ⊕ XOR(klartext[2 .. n-2])`. Das gilt für alle 11 bekannten Frames (18, 45, 49 Byte, beide Richtungen).
Daran ist das ESP32-Projekt von 2023 gescheitert.

**Beweis fürs Senden** ✅: `build_data()` erzeugt aus Zähler, Zeitstempel und ACK-Typ alle 6 mitgeschnittenen
Hub→Feeder-Frames byte-genau.

## Schicht 3: Cloud-Nachricht (Body)

Feeder→Hub (Richtung `2a`) entspricht „126“: mehrere Nachrichten, jede mit Längenbyte davor.
Hub→Feeder (Richtung `2d`) entspricht „127“: genau eine Nachricht ohne Längenbyte.

```
[Typ][00][Zähler LE16][Zeitstempel 4][Daten…]
```

- **Zähler:** Ein ACK trägt den Zähler der bestätigten Nachricht ✅
- **Zeitstempel** (LE32, UTC): Jahr-2000 (6 Bit) | Monat (4) | Tag (5) | Stunde (5) | Minute (6) | Sekunde (6).
  Der catfeeder-Mitschnitt dekodiert zu 2021-02-22 18:56–18:57, passend zum Mitschnittdatum ✅

| Typ | Name | Richtung | Daten |
|---|---|---|---|
| `00` | Ack | beide | `<bestätigter Typ> 00 00` ✅ |
| `01` | Get | Hub→ | `<Typ> [ff]` |
| `07` | SetTime | Hub→ | `00 00 00 00 07` |
| `09` | Config | beide | `<Sub> <int32 LE>`, siehe unten |
| `0b` | DeviceInfo | Feeder→ | Hardware/Firmware |
| `0c` | Battery | Feeder→ | int32 mV ✅ (Testvektor 6,062 V) |
| `0d` | ZeroScales | Hub→ | `00 19 00 00 00 03 00 00 00 00 01 <1 links/2 rechts/3 beide>` |
| `16` | Status16 | Feeder→ | ❓ kommt bei jedem manuellen Öffnen |
| `18` | Feed | Feeder→ | Tag(7) Aktion(1) Sekunden(2) Schalen(1) L-von L-bis R-von R-bis (int32, g×100) ✅ |

Config-Subtypen (`09`): `0a` Zielgewicht links/einzeln, `0b` Zielgewicht rechts (g×100),
`0c` Anzahl Schalen, `0d` Schließverzögerung (0 / 4000 / 20000 ms), `14` Custom Mode,
`17`/`18` absolutes Tara-Gewicht links/rechts, `05` Training, `12` immer 500.

Feed-Aktionen: 0 Tier öffnet, 1 Tier schließt, 2 Eindringling, 4 manuell auf, 5 manuell zu, 6 Tara.

## Offene Punkte

1. ✅ Header-Byte 4 gelöst (Länge − 2). Damit sind alle Befehle ohne Mitschnitt erzeugbar.
2. ❓ Wie ein Hub-Befehl zugestellt wird: Wartet der Hub auf den nächsten Beacon und sendet dann DATA?
   Der catfeeder-Mitschnitt bei 17,39 s spricht dafür (Beacon → Hub-DATA → Feeder-ACK).
3. ❓ Pairing/Assoziierung: Wemos-Code antwortet mit MAC-Command `02 fe ff 00`.
4. ❓ Schlüssel nur 75 Byte bekannt (letztes Byte 00 wirkt geraten); längere Frames lassen sich nicht entschlüsseln.
5. ❓ Pairing ist aus catfeeder/MiWi rekonstruiert (Beacon `FF 45 00 00 7E 02 00`, Association Response), am echten Napf noch ungetestet.

## Abfragen am echten Napf (FW 406, 2026-11-23)

Mit `POST /api/get {"type": T[, "sub": S]}` (Get `01 T [S]`) und `GET /api/log` (letzte 16 Hub-Meldungen) geprüft:

| Get | Antwort |
|---|---|
| `0b` | DeviceInfo: Hardware 12, Firmware 406 ✅ |
| `0c` | Battery: 6,35 V ✅ |
| `10` | `a3250000 560200816f1c b464 ff001e` (15 B) ❓ erstes int32 = 9635 (Zähler/Laufzeit?) |
| `16` | `01000000 560200816f1c` ❓ |
| `11` mit Sub 0/1 | `01000000 560200816f1c` ❓ (gleicher Inhalt wie `16`) |
| `17` | leer |
| `09` (ff, 0a, 0b, 0c, 0d, 05, 14, 17, 18), `14`, `18` | nur Ack, keine Daten |

`560200816f1c` steckt in drei Antworten, ist nicht die Hub-Adresse und passt nicht offensichtlich zu einer
FDX-B-Chipnummer. Vergleich mit dem Chip-Feld der nächsten Feed-Meldung (wird jetzt als „Chip …“ geloggt) steht aus.

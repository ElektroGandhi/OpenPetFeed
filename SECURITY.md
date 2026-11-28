# Sicherheit

OpenCatFeed läuft im Heimnetz und spricht nur lokal: WLAN, MQTT zum eigenen Broker, Funk zum Napf. Es gibt keine Cloud.

## Schwachstelle melden

Bitte **nicht** öffentlich als Issue, wenn andere dadurch angreifbar werden. Schreib stattdessen eine private
Nachricht an den Betreiber des Repos auf GitHub (Profil `ElektroGandhi`) oder eröffne ein Issue mit dem Hinweis „Sicherheit“
ohne Einzelheiten, dann nehmen wir den privaten Weg.

## Was wir schon so machen

- Das Setup-WLAN hat ein **eigenes, zufälliges Passwort je Gerät**; es steht nur auf dem Display.
- Zugangsdaten (WLAN, MQTT) liegen im Flash des Boards, nie im Code oder im Repo.
- Updates über WLAN lassen sich in der Web-App ausschalten (Haken „Updates über WLAN“).
- `tools/check_docs.py` sucht im Repo nach Passwörtern, privaten Schlüsseln, Heimnetz-Adressen und Mailadressen.

## Bekannte Grenzen

- Die Web-App und `/api/*` sind im Heimnetz **nicht angemeldet**. Wer im WLAN ist, kann Einstellungen ändern.
  Das Board gehört nicht ins Internet, keine Portfreigabe einrichten.
- Der Funk zum Napf nutzt das Protokoll des Herstellers; Schlüssel-Bytes sind teilweise unbekannt
  ([docs/PROTOKOLL.md](docs/PROTOKOLL.md)).
- Ein vollständiges Flash-Backup eines Boards enthält dessen WLAN-Zugangsdaten. Nie veröffentlichen.

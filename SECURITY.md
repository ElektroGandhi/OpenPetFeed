# Security

OpenCatFeed runs in your home network and only talks locally: Wi-Fi, MQTT to your own broker, radio to the feeder.
There is no cloud.

## Reporting a vulnerability

Please do **not** open a public issue if that would expose other users to attacks. Instead, send a private message to
the repo maintainer on GitHub (profile `ElektroGandhi`), or open an issue titled "Security" without any details, and we
will move to a private channel.

## What we already do

- The setup Wi-Fi has its **own random password per device**. It is only shown on the display.
- Credentials (Wi-Fi, MQTT) are stored in the board's flash, never in the code or the repo.
- Updates over Wi-Fi can be switched off in the web app (switch in Settings → Firmware).
- `tools/check_docs.py` searches the repo for passwords, private keys, home network addresses and e-mail addresses.

## Known limits

- By default the web app and `/api/*` have **no login** in the home network: anyone on the Wi-Fi can change settings.
  An optional access key (Settings → Access protection, since firmware 1.12.0) protects all writing requests; reading
  stays open. The board does not belong on the internet; do not set up port forwarding.
- The radio link to the feeder uses the manufacturer's protocol; some key bytes are still unknown
  ([docs/PROTOKOLL.md](docs/PROTOKOLL.md), German).
- A full flash backup of a board contains its Wi-Fi credentials. Never publish one.

#!/bin/sh
# Veröffentlicht den Stand auf einem Git-Server (Gitea, GitHub, ...):
#   tools/publish_gitea.sh https://<server>/<benutzer>/OpenCatFeed.git
# Vorher das (leere) Repository auf dem Server anlegen. Git fragt nach Benutzer und Token/Passwort.
# Gibt es einen Zweig "veroeffentlichung" (ein einzelner, sauberer Commit), wird dieser als "main" gepusht,
# sonst der aktuelle Stand (HEAD). Tags (z. B. v1.0.0) werden mitgeschickt.
set -e
cd "$(dirname "$0")/.."
URL=$1
[ -n "$URL" ] || { echo "Aufruf: $0 <git-url>"; exit 2; }
BR=$(git rev-parse --verify -q veroeffentlichung >/dev/null && echo veroeffentlichung || echo HEAD)
git push "$URL" "$BR:refs/heads/main"
git push "$URL" --tags
echo "Fertig: ${URL%.git}"

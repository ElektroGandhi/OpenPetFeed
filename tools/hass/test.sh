#!/bin/sh
# Home-Assistant-Integration „OpenPetFeed“ (custom_components/openpetfeed) gegen echtes Home Assistant testen.
# Braucht pytest-homeassistant-custom-component (pip install -r tools/hass/requirements.txt); OCF_HA_PYTHON = Python
# einer solchen Umgebung (Standard: python3). Ohne das Paket: Hinweis und Rückgabewert 3 (run_tests.sh überspringt).
cd "$(dirname "$0")" || exit 2
py=${OCF_HA_PYTHON:-python3}
"$py" -c "import pytest_homeassistant_custom_component" 2>/dev/null || { echo "pytest-homeassistant-custom-component fehlt (OCF_HA_PYTHON setzen)"; exit 3; }
"$py" -m pytest -q -p no:cacheprovider

"""Fixtures: a fake feeder hub (aioclient_mock) with Milow at feeder 1."""

import pytest

pytest_plugins = "pytest_homeassistant_custom_component"

HOST = "http://192.0.2.10"
INFO = {"api": 1, "fw": "1.12.1", "variant": "milow", "id": "5a420c", "name": "OpenCatFeed", "token_on": False}
STATE = {"dev": 0, "devs": [{"dev": 0, "online": True, "pets": [0]}], "v": 7, "online": True, "lid_open": False,
         "left_g": 14.3, "right_g": 20.1, "target_l": 0, "target_r": 20, "battery_v": 6.1,
         "pets": [{"pet": 0, "name": "Milow", "species": "cat", "g_today": 91, "meals_today": 7, "last_t": 1797360000,
                   "kcal_today": 155, "kcal_known": True, "kcal_goal": 235}]}
CAT = {"pet": 0, "name": "Milow", "species": "cat", "weight_g": 7800, "goal": 235, "ideal_g": 6500}
FILL = {"dev": 0, "on": True, "ok": True, "can_g": 70, "goal": 235, "wet_g": 70, "dry_g": 44, "wet_now": 0, "dry_now": 20}
SETTINGS = {"kcal_on": True, "med_on": True}
MEDS = {"pet": 0, "due": True, "next": 1797400000, "meds": []}


@pytest.fixture(autouse=True)
def auto_enable_custom_integrations(enable_custom_integrations):
    yield


@pytest.fixture
def hub(aioclient_mock):
    aioclient_mock.get(f"{HOST}/api/info", json=INFO)
    aioclient_mock.get(f"{HOST}/api/state?dev=0", json=STATE)
    aioclient_mock.get(f"{HOST}/api/settings", json=SETTINGS)
    aioclient_mock.get(f"{HOST}/api/cat?pet=0", json=CAT)
    aioclient_mock.get(f"{HOST}/api/fill?dev=0", json=FILL)
    aioclient_mock.get(f"{HOST}/api/meds?pet=0", json=MEDS)
    aioclient_mock.post(f"{HOST}/api/litter", json={"pet": 0, "days": []})
    aioclient_mock.post(f"{HOST}/api/tare", json={"ok": True})
    return aioclient_mock

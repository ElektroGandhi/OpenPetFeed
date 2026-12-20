"""Setup, entities, litter box forwarding and an action against a fake hub."""

from datetime import timedelta

import pytest

from homeassistant import config_entries
from homeassistant.const import CONF_HOST
from homeassistant.core import HomeAssistant
from homeassistant.data_entry_flow import FlowResultType
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers import device_registry as dr
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.util import dt as dt_util
from pytest_homeassistant_custom_component.common import MockConfigEntry

from custom_components.openpetfeed.api import OpenPetFeedApi, OpenPetFeedError
from custom_components.openpetfeed.const import DOMAIN

from .conftest import CAT, FILL, HOST, INFO, MEDS, SETTINGS, STATE


async def _setup(hass: HomeAssistant, options=None) -> MockConfigEntry:
    entry = MockConfigEntry(domain=DOMAIN, unique_id="5a420c", data={CONF_HOST: HOST}, options=options or {})
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    return entry


async def test_user_flow(hass: HomeAssistant, hub) -> None:
    r = await hass.config_entries.flow.async_init(DOMAIN, context={"source": config_entries.SOURCE_USER})
    assert r["type"] is FlowResultType.FORM
    r = await hass.config_entries.flow.async_configure(r["flow_id"], {CONF_HOST: HOST})
    assert r["type"] is FlowResultType.CREATE_ENTRY and r["title"] == "OpenCatFeed 5a420c"


async def test_token_needed(hass: HomeAssistant, aioclient_mock) -> None:
    aioclient_mock.get(f"{HOST}/api/info", json={**INFO, "token_on": True})
    r = await hass.config_entries.flow.async_init(DOMAIN, context={"source": config_entries.SOURCE_USER})
    r = await hass.config_entries.flow.async_configure(r["flow_id"], {CONF_HOST: HOST})
    assert r["type"] is FlowResultType.FORM and r["errors"] == {"base": "token_needed"}


async def test_entities(hass: HomeAssistant, hub) -> None:
    await _setup(hass)
    assert hass.states.get("sensor.opencatfeed_napf_1_bowl_left").state == "14.3"
    assert hass.states.get("sensor.opencatfeed_napf_1_fill_target_dry_now").state == "20"
    assert hass.states.get("sensor.milow_daily_goal").state == "235"
    assert hass.states.get("sensor.milow_weight").state == "7800"
    assert hass.states.get("binary_sensor.milow_medication_due").state == "on"
    assert hass.states.get("binary_sensor.opencatfeed_napf_1_feeder_connected").state == "on"


async def test_litter_forwarding(hass: HomeAssistant, hub) -> None:
    """A visit with a weighing of the same visit; a weighing that arrives later as weight only."""
    now = dt_util.utcnow().replace(microsecond=0)
    hass.states.async_set("sensor.klo_last", (now - timedelta(hours=3)).isoformat())
    hass.states.async_set("sensor.klo_weight", "8.2", {"end_time": (now - timedelta(hours=5)).isoformat()})
    hass.states.async_set("sensor.klo_stay", "47")
    await _setup(hass, {"litter_0_last_use": "sensor.klo_last", "litter_0_weight": "sensor.klo_weight",
                        "litter_0_stay": "sensor.klo_stay"})
    posts = lambda: [c for c in hub.mock_calls if c[0] == "POST" and str(c[1]).endswith("/api/litter")]
    # new visit: stay fresh (just set), weighing of this visit fresh too
    hass.states.async_set("sensor.klo_stay", "52")
    hass.states.async_set("sensor.klo_weight", "7.8", {"end_time": (now - timedelta(seconds=30)).isoformat()})
    await hass.async_block_till_done()
    n = len(posts())   # the weight change above is a weighing on its own (weight only)
    hass.states.async_set("sensor.klo_last", now.isoformat())
    await hass.async_block_till_done()
    body = posts()[-1][2]
    assert len(posts()) == n + 1
    assert body["pet"] == 0 and body["t"] == int(now.timestamp()) and body["secs"] == 52 and body["weight_kg"] == 7.8
    assert posts()[n - 1][2]["visit"] is False and posts()[n - 1][2]["weight_kg"] == 7.8
    # a weighing that arrives later on its own
    hass.states.async_set("sensor.klo_weight", "7.9", {"end_time": (now + timedelta(seconds=40)).isoformat()})
    await hass.async_block_till_done()
    late = posts()[-1][2]
    assert late == {"pet": 0, "t": int((now + timedelta(seconds=40)).timestamp()), "weight_kg": 7.9, "visit": False}
    # restart/outage: unavailable -> value is no visit
    hass.states.async_set("sensor.klo_last", "unavailable")
    hass.states.async_set("sensor.klo_last", (now + timedelta(minutes=5)).isoformat())
    await hass.async_block_till_done()
    assert posts()[-1][2] == late


async def test_tare_action(hass: HomeAssistant, hub) -> None:
    await _setup(hass)
    dev = dr.async_get(hass).async_get_device(identifiers={(DOMAIN, "5a420c_feeder0")})
    await hass.services.async_call(DOMAIN, "tare", {"device_id": dev.id}, blocking=True)
    assert any(c[0] == "POST" and str(c[1]).endswith("/api/tare") and c[2] == {"dev": 0} for c in hub.mock_calls)


# ---------------------------------------------------------------- robustness (review 2026-12)
async def test_not_json_is_no_hub(hass: HomeAssistant, aioclient_mock) -> None:
    """Another web server at the address (HTML instead of JSON): "cannot connect", no crash in the flow."""
    aioclient_mock.get(f"{HOST}/api/info", text="<html>router login</html>")
    r = await hass.config_entries.flow.async_init(DOMAIN, context={"source": config_entries.SOURCE_USER})
    r = await hass.config_entries.flow.async_configure(r["flow_id"], {CONF_HOST: HOST})
    assert r["type"] is FlowResultType.FORM and r["errors"] == {"base": "cannot_connect"}


async def test_json_without_id_is_no_hub(hass: HomeAssistant, aioclient_mock) -> None:
    for body in ([1, 2], {"api": 1, "fw": "1.12.1"}):
        aioclient_mock.clear_requests()
        aioclient_mock.get(f"{HOST}/api/info", json=body)
        api = OpenPetFeedApi(async_get_clientsession(hass), HOST)
        with pytest.raises(OpenPetFeedError, match="not an OpenCatFeed hub"):
            await api.info()


async def test_host_normalisation(hass: HomeAssistant) -> None:
    session = async_get_clientsession(hass)
    assert OpenPetFeedApi(session, "httpfeeder").host == "http://httpfeeder"
    assert OpenPetFeedApi(session, " 192.0.2.10/ ").host == "http://192.0.2.10"
    assert OpenPetFeedApi(session, "https://feeder.local/").host == "https://feeder.local"


def _token_changed(hub, path: str) -> None:
    """The fake hub reads as before but answers 401 to a write at path (token changed on the hub)."""
    hub.clear_requests()   # the first matching mock wins: register again without the POST answering 200
    for url, body in (("/api/info", INFO), ("/api/state?dev=0", STATE), ("/api/settings", SETTINGS),
                      ("/api/cat?pet=0", CAT), ("/api/fill?dev=0", FILL), ("/api/meds?pet=0", MEDS)):
        hub.get(f"{HOST}{url}", json=body)
    hub.post(f"{HOST}{path}", status=401)


def _reauth_flows(hass: HomeAssistant, entry: MockConfigEntry) -> list:
    return list(entry.async_get_active_flows(hass, {config_entries.SOURCE_REAUTH}))


async def test_litter_401_starts_reauth(hass: HomeAssistant, hub) -> None:
    """Token changed on the hub: a litter visit answered with 401 asks the user for the new token."""
    _token_changed(hub, "/api/litter")
    now = dt_util.utcnow().replace(microsecond=0)
    hass.states.async_set("sensor.klo_last", (now - timedelta(hours=3)).isoformat())
    entry = await _setup(hass, {"litter_0_last_use": "sensor.klo_last"})
    assert not _reauth_flows(hass, entry)
    hass.states.async_set("sensor.klo_last", now.isoformat())
    await hass.async_block_till_done()
    assert len(_reauth_flows(hass, entry)) == 1


async def test_action_401_starts_reauth(hass: HomeAssistant, hub) -> None:
    _token_changed(hub, "/api/tare")
    entry = await _setup(hass)
    dev = dr.async_get(hass).async_get_device(identifiers={(DOMAIN, "5a420c_feeder0")})
    with pytest.raises(HomeAssistantError):
        await hass.services.async_call(DOMAIN, "tare", {"device_id": dev.id}, blocking=True)
    await hass.async_block_till_done()
    assert len(_reauth_flows(hass, entry)) == 1


async def test_button_401_starts_reauth(hass: HomeAssistant, hub) -> None:
    _token_changed(hub, "/api/tare")
    entry = await _setup(hass)
    with pytest.raises(HomeAssistantError):
        await hass.services.async_call("button", "press", {"entity_id": "button.opencatfeed_napf_1_tare"}, blocking=True)
    await hass.async_block_till_done()
    assert len(_reauth_flows(hass, entry)) == 1

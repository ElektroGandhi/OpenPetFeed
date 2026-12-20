"""OpenPetFeed: local integration for the OpenCatFeed feeder hub (SurePet Feeder Connect without the cloud)."""

from __future__ import annotations

from datetime import datetime
import logging
from typing import Any

import voluptuous as vol

from homeassistant.config_entries import ConfigEntry
from homeassistant.const import CONF_HOST, Platform
from homeassistant.core import Event, EventStateChangedData, HomeAssistant, ServiceCall, callback
from homeassistant.exceptions import ConfigEntryNotReady, HomeAssistantError, ServiceValidationError
from homeassistant.helpers import config_validation as cv, device_registry as dr
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.helpers.event import async_track_state_change_event
from homeassistant.util import dt as dt_util

from .api import OpenPetFeedApi, OpenPetFeedAuthError, OpenPetFeedError
from .const import (
    CONF_TOKEN, DOMAIN, LITTER_FRESH_S, LITTER_WEIGH_WINDOW_S, MIN_API, PETS_MAX, SERVICE_FILL_TARGET,
    SERVICE_LITTER_VISIT, SERVICE_MED_GIVEN, SERVICE_SET_TARGET, SERVICE_TARE,
)
from .coordinator import OpenPetFeedCoordinator

_LOGGER = logging.getLogger(__name__)
PLATFORMS = [Platform.SENSOR, Platform.BINARY_SENSOR, Platform.BUTTON]
CONFIG_SCHEMA = cv.config_entry_only_config_schema(DOMAIN)

type OpenPetFeedConfigEntry = ConfigEntry[OpenPetFeedCoordinator]


async def async_setup(hass: HomeAssistant, config: dict) -> bool:
    _register_services(hass)
    return True


async def async_setup_entry(hass: HomeAssistant, entry: OpenPetFeedConfigEntry) -> bool:
    api = OpenPetFeedApi(async_get_clientsession(hass), entry.data[CONF_HOST], entry.data.get(CONF_TOKEN))
    try:
        info = await api.info()
    except OpenPetFeedError as err:
        raise ConfigEntryNotReady(str(err)) from err
    if int(info.get("api", 0)) < MIN_API:
        raise ConfigEntryNotReady("firmware too old: API v1 needed (OpenCatFeed 1.12.0 or newer)")
    coordinator = OpenPetFeedCoordinator(hass, entry, api, info)
    await coordinator.async_config_entry_first_refresh()
    entry.runtime_data = coordinator
    await hass.config_entries.async_forward_entry_setups(entry, PLATFORMS)
    _setup_litter_forwarding(hass, entry, coordinator)
    entry.async_on_unload(entry.add_update_listener(_options_changed))
    return True


async def async_unload_entry(hass: HomeAssistant, entry: OpenPetFeedConfigEntry) -> bool:
    return await hass.config_entries.async_unload_platforms(entry, PLATFORMS)


async def _options_changed(hass: HomeAssistant, entry: OpenPetFeedConfigEntry) -> None:
    await hass.config_entries.async_reload(entry.entry_id)


# ---------------------------------------------------------------- litter box -> feeder hub
def _ts(value: Any) -> float | None:
    if value in (None, "", "unknown", "unavailable"):
        return None
    if isinstance(value, datetime):
        return value.timestamp()
    parsed = dt_util.parse_datetime(str(value))
    return parsed.timestamp() if parsed else None


def _setup_litter_forwarding(hass: HomeAssistant, entry: OpenPetFeedConfigEntry, coordinator: OpenPetFeedCoordinator) -> None:
    """Options litter_<pet>_last_use / _weight / _stay: send each visit, and a weight that arrives later on its own.

    The same as the Home Assistant automation that ran for Milow until 3.7 (docs in the OpenCatFeed repo): a visit when
    "last use" moves forward; the weight with it only if its weighing ended within 10 min and was read in the same
    poll; a weighing that arrives later as {"visit": false} (counts no second visit).
    """
    for pet in range(PETS_MAX):
        last_use = entry.options.get(f"litter_{pet}_last_use")
        weight = entry.options.get(f"litter_{pet}_weight")
        stay = entry.options.get(f"litter_{pet}_stay")
        if not last_use and not weight:
            continue

        def fresh(entity_id: str | None) -> Any:
            st = hass.states.get(entity_id) if entity_id else None
            if st is None or st.state in ("unknown", "unavailable"):
                return None
            return st if (dt_util.utcnow() - st.last_updated).total_seconds() < LITTER_FRESH_S else None

        async def on_visit(event: Event[EventStateChangedData], pet: int = pet, weight: str | None = weight,
                           stay: str | None = stay) -> None:
            old, new = event.data["old_state"], event.data["new_state"]
            t_new, t_old = _ts(new.state if new else None), _ts(old.state if old else None)
            if t_new is None or t_old is None or t_new <= t_old:   # after a restart or an outage: no visit
                return
            body: dict[str, Any] = {}
            if (s := fresh(stay)) is not None and str(s.state).replace(".", "", 1).isdigit() and 0 < float(s.state) <= 3600:
                body["secs"] = int(float(s.state))
            if (w := fresh(weight)) is not None:
                end = _ts(w.attributes.get("end_time"))
                try:
                    kg = float(w.state)
                except ValueError:
                    kg = 0
                if end and abs(end - t_new) <= LITTER_WEIGH_WINDOW_S and 0 < kg <= 30:
                    body["weight_kg"] = kg
            try:
                await coordinator.api.litter(pet, t=int(t_new), **body)
            except OpenPetFeedAuthError as err:   # token changed on the hub: ask for the new one
                _LOGGER.warning("litter visit of animal %d not sent: %s", pet + 1, err)
                entry.async_start_reauth(hass)
            except OpenPetFeedError as err:
                _LOGGER.warning("litter visit of animal %d not sent: %s", pet + 1, err)

        async def on_weight(event: Event[EventStateChangedData], pet: int = pet) -> None:
            old, new = event.data["old_state"], event.data["new_state"]
            if new is None or old is None or new.state in ("unknown", "unavailable"):
                return
            end_new, end_old = _ts(new.attributes.get("end_time")), _ts(old.attributes.get("end_time"))
            if not end_new or end_new == end_old or end_new < dt_util.utcnow().timestamp() - 86400:
                return
            try:
                kg = float(new.state)
            except ValueError:
                return
            if 0 < kg <= 30:
                try:
                    await coordinator.api.litter(pet, t=int(end_new), weight_kg=kg, visit=False)
                except OpenPetFeedAuthError as err:
                    _LOGGER.warning("litter weight of animal %d not sent: %s", pet + 1, err)
                    entry.async_start_reauth(hass)
                except OpenPetFeedError as err:
                    _LOGGER.warning("litter weight of animal %d not sent: %s", pet + 1, err)

        if last_use:
            entry.async_on_unload(async_track_state_change_event(hass, [last_use], on_visit))
        if weight:
            entry.async_on_unload(async_track_state_change_event(hass, [weight], on_weight))


# ---------------------------------------------------------------- actions
def _target(hass: HomeAssistant, call: ServiceCall) -> tuple[OpenPetFeedCoordinator, str, int]:
    """device_id -> (coordinator, "feeder"|"pet", index)."""
    dev = dr.async_get(hass).async_get(call.data["device_id"])
    if dev is None:
        raise ServiceValidationError("unknown device")
    for domain, ident in dev.identifiers:
        if domain != DOMAIN:
            continue
        hub, _, rest = ident.partition("_")
        kind = "feeder" if rest.startswith("feeder") else "pet" if rest.startswith("pet") else ""
        if not kind:
            continue
        for entry in hass.config_entries.async_entries(DOMAIN):
            coord = getattr(entry, "runtime_data", None)
            if coord is not None and coord.hub_id == hub:
                return coord, kind, int(rest[len(kind):])
    raise ServiceValidationError("not an OpenPetFeed feeder or animal")


def _register_services(hass: HomeAssistant) -> None:
    dev_schema = {vol.Required("device_id"): cv.string}

    async def run(call: ServiceCall, want: str, fn) -> None:
        coord, kind, idx = _target(hass, call)
        if kind != want:
            raise ServiceValidationError(f"choose a {want} device")
        try:
            await fn(coord, idx)
        except OpenPetFeedAuthError as err:   # token changed on the hub: ask for the new one
            coord.config_entry.async_start_reauth(hass)
            raise HomeAssistantError(str(err)) from err
        except OpenPetFeedError as err:
            raise HomeAssistantError(str(err)) from err
        await coord.async_request_refresh()

    async def tare(call: ServiceCall) -> None:
        await run(call, "feeder", lambda c, i: c.api.tare(i))

    async def set_target(call: ServiceCall) -> None:
        await run(call, "feeder", lambda c, i: c.api.set_target(i, 1 if call.data["bowl"] == "right" else 0, call.data["grams"]))

    async def fill_target(call: ServiceCall) -> None:
        await run(call, "feeder", lambda c, i: c.api.set_fill(i, call.data.get("on"), call.data.get("can_g")))

    async def med_given(call: ServiceCall) -> None:
        await run(call, "pet", lambda c, i: c.api.med_given(i))

    async def litter_visit(call: ServiceCall) -> None:
        await run(call, "pet", lambda c, i: c.api.litter(i, weight_kg=call.data.get("weight_kg"), secs=call.data.get("secs")))

    hass.services.async_register(DOMAIN, SERVICE_TARE, tare, vol.Schema(dev_schema))
    hass.services.async_register(DOMAIN, SERVICE_SET_TARGET, set_target, vol.Schema({
        **dev_schema, vol.Required("bowl"): vol.In(["left", "right"]),
        vol.Required("grams"): vol.All(vol.Coerce(float), vol.Range(min=0, max=500))}))
    hass.services.async_register(DOMAIN, SERVICE_FILL_TARGET, fill_target, vol.Schema({
        **dev_schema, vol.Optional("on"): cv.boolean, vol.Optional("can_g"): vol.All(vol.Coerce(int), vol.Range(min=20, max=500))}))
    hass.services.async_register(DOMAIN, SERVICE_MED_GIVEN, med_given, vol.Schema(dev_schema))
    hass.services.async_register(DOMAIN, SERVICE_LITTER_VISIT, litter_visit, vol.Schema({
        **dev_schema, vol.Optional("weight_kg"): vol.All(vol.Coerce(float), vol.Range(min=0, max=30)),
        vol.Optional("secs"): vol.All(vol.Coerce(int), vol.Range(min=0, max=3600))}))

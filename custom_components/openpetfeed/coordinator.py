"""Polls the feeder hub: /api/state every SCAN_SECONDS for every feeder, the rest only when "v" changed."""

from __future__ import annotations

from dataclasses import dataclass, field
from datetime import timedelta
import logging
from typing import Any

from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import ConfigEntryAuthFailed
from homeassistant.helpers.update_coordinator import DataUpdateCoordinator, UpdateFailed

from .api import OpenPetFeedApi, OpenPetFeedAuthError, OpenPetFeedError
from .const import DOMAIN, SCAN_SECONDS

_LOGGER = logging.getLogger(__name__)


@dataclass
class HubData:
    """Everything the entities show."""

    info: dict[str, Any]
    feeders: dict[int, dict[str, Any]] = field(default_factory=dict)   # dev -> /api/state?dev=N
    pets: dict[int, dict[str, Any]] = field(default_factory=dict)      # pet -> /api/state pets[] + /api/cat
    fills: dict[int, dict[str, Any]] = field(default_factory=dict)     # dev -> /api/fill (only with kcal tracking)
    meds: dict[int, dict[str, Any]] = field(default_factory=dict)      # pet -> /api/meds (only with medication on)
    settings: dict[str, Any] = field(default_factory=dict)


class OpenPetFeedCoordinator(DataUpdateCoordinator[HubData]):
    """One coordinator per hub."""

    config_entry: ConfigEntry

    def __init__(self, hass: HomeAssistant, entry: ConfigEntry, api: OpenPetFeedApi, info: dict[str, Any]) -> None:
        super().__init__(hass, _LOGGER, config_entry=entry, name=DOMAIN, update_interval=timedelta(seconds=SCAN_SECONDS))
        self.api = api
        self.hub_id: str = info["id"]
        self._info = info
        self._v: Any = None
        self._cache = HubData(info=info)

    async def _async_update_data(self) -> HubData:
        try:
            first = await self.api.state(0)
            devs = [d["dev"] for d in first.get("devs", [])] or [0]
            feeders = {0: first} if 0 in devs else {}
            for dev in devs:
                if dev not in feeders:
                    feeders[dev] = await self.api.state(dev)
            v = first.get("v")
            data = self._cache
            data.feeders = feeders
            if v != self._v or not data.settings:   # names, profiles, food, plans... changed: read them again
                data.settings = await self.api.settings()
                pets: dict[int, dict[str, Any]] = {}
                for p in first.get("pets", []):
                    pets[p["pet"]] = {**p, **(await self.api.cat(p["pet"]))}
                data.pets = pets
                self._v = v
            else:   # today's figures come with every state
                for p in first.get("pets", []):
                    if p["pet"] in data.pets:
                        data.pets[p["pet"]].update(p)
            data.fills = {dev: await self.api.fill(dev) for dev in devs} if data.settings.get("kcal_on") else {}
            data.meds = {pet: await self.api.meds(pet) for pet in data.pets} if data.settings.get("med_on") else {}
            return data
        except OpenPetFeedAuthError as err:
            raise ConfigEntryAuthFailed(str(err)) from err
        except OpenPetFeedError as err:
            raise UpdateFailed(str(err)) from err

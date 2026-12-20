"""Buttons: tare per feeder, medication given per animal."""

from __future__ import annotations

from homeassistant.components.button import ButtonEntity
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .api import OpenPetFeedAuthError, OpenPetFeedError
from .coordinator import OpenPetFeedCoordinator
from .entity import OpenPetFeedEntity


async def async_setup_entry(hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback) -> None:
    coord: OpenPetFeedCoordinator = entry.runtime_data
    ents: list[ButtonEntity] = [Tare(coord, "feeder", dev, "tare") for dev in coord.data.feeders]
    ents += [MedGiven(coord, "pet", pet, "med_given") for pet in coord.data.pets]
    async_add_entities(ents)


async def _send(coord: OpenPetFeedCoordinator, call) -> None:
    """One write to the hub; a 401 (token changed on the hub) asks the user for the new token."""
    try:
        await call
    except OpenPetFeedAuthError as err:
        coord.config_entry.async_start_reauth(coord.hass)
        raise HomeAssistantError(str(err)) from err
    except OpenPetFeedError as err:
        raise HomeAssistantError(str(err)) from err


class Tare(OpenPetFeedEntity, ButtonEntity):
    async def async_press(self) -> None:
        await _send(self.coordinator, self.coordinator.api.tare(self.idx))


class MedGiven(OpenPetFeedEntity, ButtonEntity):
    @property
    def available(self) -> bool:
        return super().available and self.idx in self.coordinator.data.meds

    async def async_press(self) -> None:
        await _send(self.coordinator, self.coordinator.api.med_given(self.idx))
        await self.coordinator.async_request_refresh()

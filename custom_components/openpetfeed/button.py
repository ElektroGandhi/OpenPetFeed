"""Buttons: tare per feeder, medication given per animal."""

from __future__ import annotations

from homeassistant.components.button import ButtonEntity
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .api import OpenPetFeedError
from .coordinator import OpenPetFeedCoordinator
from .entity import OpenPetFeedEntity


async def async_setup_entry(hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback) -> None:
    coord: OpenPetFeedCoordinator = entry.runtime_data
    ents: list[ButtonEntity] = [Tare(coord, "feeder", dev, "tare") for dev in coord.data.feeders]
    ents += [MedGiven(coord, "pet", pet, "med_given") for pet in coord.data.pets]
    async_add_entities(ents)


class Tare(OpenPetFeedEntity, ButtonEntity):
    async def async_press(self) -> None:
        try:
            await self.coordinator.api.tare(self.idx)
        except OpenPetFeedError as err:
            raise HomeAssistantError(str(err)) from err


class MedGiven(OpenPetFeedEntity, ButtonEntity):
    @property
    def available(self) -> bool:
        return super().available and self.idx in self.coordinator.data.meds

    async def async_press(self) -> None:
        try:
            await self.coordinator.api.med_given(self.idx)
        except OpenPetFeedError as err:
            raise HomeAssistantError(str(err)) from err
        await self.coordinator.async_request_refresh()

"""Binary sensors: feeder online, lid open; medication due per animal."""

from __future__ import annotations

from homeassistant.components.binary_sensor import BinarySensorDeviceClass, BinarySensorEntity
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .coordinator import OpenPetFeedCoordinator
from .entity import OpenPetFeedEntity


async def async_setup_entry(hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback) -> None:
    coord: OpenPetFeedCoordinator = entry.runtime_data
    ents: list[BinarySensorEntity] = []
    for dev in coord.data.feeders:
        ents += [Online(coord, "feeder", dev, "online"), Lid(coord, "feeder", dev, "lid")]
    ents += [MedDue(coord, "pet", pet, "med_due") for pet in coord.data.pets]
    async_add_entities(ents)


class Online(OpenPetFeedEntity, BinarySensorEntity):
    _attr_device_class = BinarySensorDeviceClass.CONNECTIVITY

    @property
    def is_on(self) -> bool:
        return bool(self.feeder.get("online"))


class Lid(OpenPetFeedEntity, BinarySensorEntity):
    _attr_device_class = BinarySensorDeviceClass.OPENING

    @property
    def is_on(self) -> bool:
        return bool(self.feeder.get("lid_open"))


class MedDue(OpenPetFeedEntity, BinarySensorEntity):
    _attr_device_class = BinarySensorDeviceClass.PROBLEM

    @property
    def available(self) -> bool:   # only with medication tracking switched on at the hub
        return super().available and self.idx in self.coordinator.data.meds

    @property
    def is_on(self) -> bool:
        return bool((self.coordinator.data.meds.get(self.idx) or {}).get("due"))

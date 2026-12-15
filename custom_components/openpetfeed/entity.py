"""Base entity: one device per feeder and one per animal, both under the hub."""

from __future__ import annotations

from homeassistant.helpers.device_registry import DeviceInfo
from homeassistant.helpers.update_coordinator import CoordinatorEntity

from .const import DOMAIN
from .coordinator import OpenPetFeedCoordinator


class OpenPetFeedEntity(CoordinatorEntity[OpenPetFeedCoordinator]):
    _attr_has_entity_name = True

    def __init__(self, coordinator: OpenPetFeedCoordinator, kind: str, idx: int, key: str) -> None:
        super().__init__(coordinator)
        self.kind, self.idx = kind, idx
        hub = coordinator.hub_id
        self._attr_unique_id = f"{hub}_{kind}{idx}_{key}"
        self._attr_translation_key = key
        info = coordinator.data.info
        if kind == "feeder":
            self._attr_device_info = DeviceInfo(
                identifiers={(DOMAIN, f"{hub}_feeder{idx}")}, name=f"OpenCatFeed Napf {idx + 1}",
                manufacturer="OpenCatFeed", model=f"Feeder Connect ({info.get('variant', 'milow')})",
                sw_version=info.get("fw"))
        else:
            pet = coordinator.data.pets.get(idx, {})
            self._attr_device_info = DeviceInfo(
                identifiers={(DOMAIN, f"{hub}_pet{idx}")}, name=pet.get("name") or f"Tier {idx + 1}",
                manufacturer="OpenCatFeed", model="Katze" if pet.get("species", "cat") == "cat" else "Hund",
                via_device=(DOMAIN, f"{hub}_feeder0"))

    @property
    def feeder(self) -> dict:
        return self.coordinator.data.feeders.get(self.idx, {})

    @property
    def pet(self) -> dict:
        return self.coordinator.data.pets.get(self.idx, {})

    @property
    def available(self) -> bool:
        ok = super().available
        if self.kind == "feeder":
            return ok and self.idx in self.coordinator.data.feeders
        return ok and self.idx in self.coordinator.data.pets

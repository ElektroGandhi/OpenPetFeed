"""Sensors: bowls, targets and battery per feeder; weight, daily goal, today's food and medication per animal."""

from __future__ import annotations

from collections.abc import Callable
from dataclasses import dataclass
from datetime import UTC, datetime
from typing import Any

from homeassistant.components.sensor import SensorDeviceClass, SensorEntity, SensorEntityDescription, SensorStateClass
from homeassistant.const import UnitOfElectricPotential, UnitOfMass
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .coordinator import OpenPetFeedCoordinator
from .entity import OpenPetFeedEntity


@dataclass(frozen=True, kw_only=True)
class OpfSensor(SensorEntityDescription):
    value: Callable[[OpenPetFeedEntity], Any]


def _ts(t: Any) -> datetime | None:
    return datetime.fromtimestamp(t, UTC) if t else None


def _fill(e: OpenPetFeedEntity, key: str) -> Any:
    f = e.coordinator.data.fills.get(e.idx) or {}
    return f.get(key) if f.get("on") and f.get("ok") else None


G = {"native_unit_of_measurement": UnitOfMass.GRAMS, "device_class": SensorDeviceClass.WEIGHT,
     "state_class": SensorStateClass.MEASUREMENT}
FEEDER = (
    OpfSensor(key="bowl_left", **G, suggested_display_precision=0, value=lambda e: e.feeder.get("left_g")),
    OpfSensor(key="bowl_right", **G, suggested_display_precision=0, value=lambda e: e.feeder.get("right_g")),
    OpfSensor(key="target_left", **G, value=lambda e: e.feeder.get("target_l")),
    OpfSensor(key="target_right", **G, value=lambda e: e.feeder.get("target_r")),
    OpfSensor(key="fill_wet_now", **G, value=lambda e: _fill(e, "wet_now")),
    OpfSensor(key="fill_dry_now", **G, value=lambda e: _fill(e, "dry_now")),
    OpfSensor(key="battery", native_unit_of_measurement=UnitOfElectricPotential.VOLT,
              device_class=SensorDeviceClass.VOLTAGE, state_class=SensorStateClass.MEASUREMENT,
              suggested_display_precision=2, value=lambda e: e.feeder.get("battery_v") or None),
)
PET = (
    OpfSensor(key="weight", **G, value=lambda e: e.pet.get("weight_g") or None),
    OpfSensor(key="ideal_weight", **G, value=lambda e: e.pet.get("ideal_g") or None),
    OpfSensor(key="eaten_today", **G, suggested_display_precision=0, value=lambda e: e.pet.get("g_today")),
    OpfSensor(key="meals_today", state_class=SensorStateClass.TOTAL, value=lambda e: e.pet.get("meals_today")),
    OpfSensor(key="kcal_today", native_unit_of_measurement="kcal", state_class=SensorStateClass.TOTAL,
              suggested_display_precision=0, value=lambda e: e.pet.get("kcal_today")),
    OpfSensor(key="daily_goal", native_unit_of_measurement="kcal", value=lambda e: e.pet.get("goal") or None),
    OpfSensor(key="last_meal", device_class=SensorDeviceClass.TIMESTAMP, value=lambda e: _ts(e.pet.get("last_t"))),
    OpfSensor(key="next_dose", device_class=SensorDeviceClass.TIMESTAMP,
              value=lambda e: _ts((e.coordinator.data.meds.get(e.idx) or {}).get("next"))),
)


async def async_setup_entry(hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback) -> None:
    coord: OpenPetFeedCoordinator = entry.runtime_data
    ents: list[SensorEntity] = [OpfSensorEntity(coord, "feeder", dev, d) for dev in coord.data.feeders for d in FEEDER]
    ents += [OpfSensorEntity(coord, "pet", pet, d) for pet in coord.data.pets for d in PET]
    async_add_entities(ents)


class OpfSensorEntity(OpenPetFeedEntity, SensorEntity):
    entity_description: OpfSensor

    def __init__(self, coord: OpenPetFeedCoordinator, kind: str, idx: int, desc: OpfSensor) -> None:
        super().__init__(coord, kind, idx, desc.key)
        self.entity_description = desc

    @property
    def native_value(self) -> Any:
        return self.entity_description.value(self)

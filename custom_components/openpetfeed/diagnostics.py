"""Diagnostics without the access token and the host."""

from __future__ import annotations

from dataclasses import asdict
from typing import Any

from homeassistant.components.diagnostics import async_redact_data
from homeassistant.core import HomeAssistant

from .const import CONF_TOKEN

REDACT = {CONF_TOKEN, "host", "chips", "token"}


async def async_get_config_entry_diagnostics(hass: HomeAssistant, entry) -> dict[str, Any]:
    coord = entry.runtime_data
    return {"entry": async_redact_data(dict(entry.data), REDACT), "options": dict(entry.options),
            "data": async_redact_data(asdict(coord.data), REDACT)}

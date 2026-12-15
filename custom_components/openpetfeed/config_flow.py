"""Set up by hand (IP) or found by DHCP (hostname "opencatfeed"); token only if the hub's access protection is on."""

from __future__ import annotations

from collections.abc import Mapping
from typing import Any

import voluptuous as vol

from homeassistant.config_entries import ConfigEntry, ConfigFlow, ConfigFlowResult, OptionsFlow
from homeassistant.const import CONF_HOST
from homeassistant.core import callback
from homeassistant.helpers import selector
from homeassistant.helpers.aiohttp_client import async_get_clientsession
try:   # Home Assistant 2025.2+
    from homeassistant.helpers.service_info.dhcp import DhcpServiceInfo
except ImportError:   # older
    from homeassistant.components.dhcp import DhcpServiceInfo

from .api import OpenPetFeedApi, OpenPetFeedAuthError, OpenPetFeedError
from .const import CONF_TOKEN, DOMAIN, LITTER_KEYS, MIN_API


class OpenPetFeedConfigFlow(ConfigFlow, domain=DOMAIN):
    VERSION = 1

    def __init__(self) -> None:
        self._host: str | None = None
        self._info: dict[str, Any] = {}

    async def _check(self, host: str, token: str | None) -> tuple[dict[str, Any] | None, str | None]:
        """Reach /api/info; with a token also prove it with a harmless write (fill target unchanged)."""
        api = OpenPetFeedApi(async_get_clientsession(self.hass), host, token)
        try:
            info = await api.info()
        except OpenPetFeedError:
            return None, "cannot_connect"
        if int(info.get("api", 0)) < MIN_API:
            return None, "too_old"
        if info.get("token_on"):
            if not token:
                return info, "token_needed"
            try:
                await api.post("/api/token", {"on": True})   # keeps the token, answers 401 if it is wrong
            except OpenPetFeedAuthError:
                return info, "invalid_token"
            except OpenPetFeedError:
                return None, "cannot_connect"
        return info, None

    async def async_step_user(self, user_input: dict[str, Any] | None = None) -> ConfigFlowResult:
        errors: dict[str, str] = {}
        if user_input is not None:
            info, err = await self._check(user_input[CONF_HOST], user_input.get(CONF_TOKEN))
            if err:
                errors["base"] = err
            else:
                await self.async_set_unique_id(info["id"])
                self._abort_if_unique_id_configured(updates={CONF_HOST: user_input[CONF_HOST]})
                return self.async_create_entry(title=f"OpenCatFeed {info['id']}", data=user_input)
        schema = vol.Schema({vol.Required(CONF_HOST, default=self._host or ""): str, vol.Optional(CONF_TOKEN): str})
        return self.async_show_form(step_id="user", data_schema=schema, errors=errors)

    async def async_step_dhcp(self, discovery_info: DhcpServiceInfo) -> ConfigFlowResult:
        self._host = discovery_info.ip
        info, err = await self._check(self._host, None)
        if info is None:
            return self.async_abort(reason=err or "cannot_connect")
        await self.async_set_unique_id(info["id"])
        self._abort_if_unique_id_configured(updates={CONF_HOST: self._host})
        self._info = info
        self.context["title_placeholders"] = {"name": f"OpenCatFeed {info['id']}"}
        return await self.async_step_user()

    async def async_step_reauth(self, entry_data: Mapping[str, Any]) -> ConfigFlowResult:
        return await self.async_step_reauth_confirm()

    async def async_step_reauth_confirm(self, user_input: dict[str, Any] | None = None) -> ConfigFlowResult:
        entry = self._get_reauth_entry()
        errors: dict[str, str] = {}
        if user_input is not None:
            _, err = await self._check(entry.data[CONF_HOST], user_input.get(CONF_TOKEN))
            if err:
                errors["base"] = err
            else:
                return self.async_update_reload_and_abort(entry, data_updates={CONF_TOKEN: user_input.get(CONF_TOKEN)})
        return self.async_show_form(step_id="reauth_confirm", data_schema=vol.Schema({vol.Optional(CONF_TOKEN): str}),
                                    errors=errors)

    @staticmethod
    @callback
    def async_get_options_flow(config_entry: ConfigEntry) -> OptionsFlow:
        return OpenPetFeedOptionsFlow()


class OpenPetFeedOptionsFlow(OptionsFlow):
    """Litter box per animal: the entities of a litter box integration (e.g. Neakasa) whose visits go to the hub."""

    async def async_step_init(self, user_input: dict[str, Any] | None = None) -> ConfigFlowResult:
        if user_input is not None:
            return self.async_create_entry(data={k: v for k, v in user_input.items() if v})
        coord = getattr(self.config_entry, "runtime_data", None)
        pets = coord.data.pets if coord is not None else {}
        fields: dict[Any, Any] = {}
        for pet in sorted(pets):
            for key in LITTER_KEYS:
                name = f"litter_{pet}_{key}"
                cur = self.config_entry.options.get(name)
                fields[vol.Optional(name, description={"suggested_value": cur})] = selector.EntitySelector(
                    selector.EntitySelectorConfig(domain="sensor"))
        placeholders = {"pets": ", ".join(f"{p + 1} = {pets[p].get('name', '')}" for p in sorted(pets)) or "-"}
        return self.async_show_form(step_id="init", data_schema=vol.Schema(fields), description_placeholders=placeholders)

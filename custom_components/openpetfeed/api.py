"""Small async client for the OpenCatFeed feeder hub web API (firmware 1.12.0+, API v1, docs/API.md)."""

from __future__ import annotations

import asyncio
from typing import Any

import aiohttp

from .const import REQUEST_TIMEOUT


class OpenPetFeedError(Exception):
    """The hub could not be reached or answered with an error."""


class OpenPetFeedAuthError(OpenPetFeedError):
    """The hub has its access protection on and the token is missing or wrong (HTTP 401)."""


class OpenPetFeedApi:
    """One feeder hub, reached over HTTP on the local network."""

    def __init__(self, session: aiohttp.ClientSession, host: str, token: str | None = None) -> None:
        self._session = session
        self.host = host.strip().rstrip("/")
        if "://" not in self.host:   # "httpfeeder" is a host name, not a scheme
            self.host = "http://" + self.host
        self.token = token or None

    async def _request(self, method: str, path: str, body: dict[str, Any] | None = None) -> Any:
        headers = {"Authorization": f"Bearer {self.token}"} if self.token else {}
        try:
            async with asyncio.timeout(REQUEST_TIMEOUT):
                async with self._session.request(method, self.host + path, json=body, headers=headers) as resp:
                    if resp.status == 401:
                        raise OpenPetFeedAuthError("access token missing or wrong")
                    if resp.status >= 400:
                        text = (await resp.text())[:120]
                        raise OpenPetFeedError(f"{path}: HTTP {resp.status} {text}")
                    return await resp.json(content_type=None)
        except (aiohttp.ClientError, TimeoutError, ValueError) as err:   # ValueError: reply is not JSON
            raise OpenPetFeedError(f"{path}: {err!s}") from err

    async def get(self, path: str) -> Any:
        return await self._request("GET", path)

    async def post(self, path: str, body: dict[str, Any]) -> Any:
        return await self._request("POST", path, body)

    # ---- reading
    async def info(self) -> dict[str, Any]:
        info = await self.get("/api/info")
        if not isinstance(info, dict) or "id" not in info:   # another web server at this address
            raise OpenPetFeedError("not an OpenCatFeed hub")
        return info

    async def state(self, dev: int) -> dict[str, Any]:
        return await self.get(f"/api/state?dev={dev}")

    async def cat(self, pet: int) -> dict[str, Any]:
        return await self.get(f"/api/cat?pet={pet}")

    async def fill(self, dev: int) -> dict[str, Any]:
        return await self.get(f"/api/fill?dev={dev}")

    async def meds(self, pet: int) -> dict[str, Any]:
        return await self.get(f"/api/meds?pet={pet}")

    async def settings(self) -> dict[str, Any]:
        return await self.get("/api/settings")

    # ---- changing (need the token when the hub's access protection is on)
    async def tare(self, dev: int) -> Any:
        return await self.post("/api/tare", {"dev": dev})

    async def set_target(self, dev: int, bowl: int, grams: float) -> Any:
        return await self.post("/api/target", {"dev": dev, "bowl": bowl, "grams": grams})

    async def set_fill(self, dev: int, on: bool | None = None, can_g: int | None = None) -> Any:
        body: dict[str, Any] = {"dev": dev}
        if on is not None:
            body["on"] = on
        if can_g is not None:
            body["can_g"] = can_g
        return await self.post("/api/fill", body)

    async def med_given(self, pet: int, t: int | None = None) -> Any:
        body: dict[str, Any] = {"pet": pet}
        if t:
            body["t"] = t
        return await self.post("/api/meds/given", body)

    async def litter(self, pet: int, *, t: int | None = None, weight_kg: float | None = None,
                     secs: int | None = None, visit: bool = True) -> Any:
        """A litter box visit; visit=False: only a weight that arrived after its visit (firmware 1.10.3+)."""
        body: dict[str, Any] = {"pet": pet}
        if t:
            body["t"] = int(t)
        if weight_kg is not None:
            body["weight_kg"] = round(float(weight_kg), 3)
        if secs is not None:
            body["secs"] = int(secs)
        if not visit:
            body["visit"] = False
        return await self.post("/api/litter", body)

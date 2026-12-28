"""Spoolman REST client with a writes guard (dry run when writes are off)."""

from __future__ import annotations

import asyncio
import json
import logging
from collections.abc import Callable
from dataclasses import asdict, dataclass
from typing import Any

import aiohttp
from yarl import URL

from .state import SpoolInfo

log = logging.getLogger(__name__)

LOOPBACK_HOSTS = frozenset({"127.0.0.1", "localhost", "::1", "0.0.0.0", "::"})


class SpoolmanError(Exception):
    def __init__(self, message: str, status: int | None = None) -> None:
        super().__init__(message)
        self.status = status


class SpoolNotFound(SpoolmanError):
    pass


@dataclass(frozen=True)
class WriteResult:
    dry_run: bool
    spool: dict[str, Any] | None


def _error_message(data: Any) -> str:
    if isinstance(data, dict):
        if isinstance(data.get("message"), str):
            return data["message"]
        detail = data.get("detail")
        if isinstance(detail, str):
            return detail
        if isinstance(detail, list) and detail and isinstance(detail[0], dict):
            return str(detail[0].get("msg", detail[0]))
    return str(data)[:200]


class SpoolmanClient:
    def __init__(
        self,
        base_url: str,
        session: aiohttp.ClientSession,
        writes: bool,
        timeout: float = 5.0,
        on_health: Callable[[bool], None] | None = None,
    ) -> None:
        self.base_url = base_url.rstrip("/")
        self.session = session
        self.writes = writes
        self.timeout = aiohttp.ClientTimeout(total=timeout)
        self.on_health = on_health

    def _health(self, healthy: bool) -> None:
        if self.on_health is not None:
            self.on_health(healthy)

    async def _request(self, method: str, path: str, payload: dict[str, Any] | None = None) -> Any:
        if not self.writes and method != "GET":
            raise SpoolmanError(f"writes are off; refusing {method} {path}")
        url = f"{self.base_url}{path}"
        try:
            async with self.session.request(method, url, json=payload, timeout=self.timeout) as response:
                try:
                    data = await response.json(content_type=None)
                except ValueError:
                    data = await response.text()
                self._health(response.status < 500)
                if response.status == 404:
                    raise SpoolNotFound(_error_message(data), response.status)
                if response.status >= 400:
                    raise SpoolmanError(f"Spoolman error {response.status}: {_error_message(data)}", response.status)
                return data
        except (aiohttp.ClientError, asyncio.TimeoutError) as error:
            self._health(False)
            raise SpoolmanError(f"Spoolman unreachable: {error or type(error).__name__}") from error

    async def health(self) -> bool:
        try:
            await self._request("GET", "/health")
        except SpoolmanError:
            return False
        return True

    async def get_spool(self, spool_id: int) -> dict[str, Any]:
        try:
            data = await self._request("GET", f"/spool/{spool_id}")
        except SpoolNotFound as error:
            raise SpoolNotFound(f"Spool {spool_id} not found", error.status) from error
        if not isinstance(data, dict):
            raise SpoolmanError("Spoolman returned an unexpected response")
        return data

    async def measure(self, spool_id: int, weight: float) -> WriteResult:
        if not self.writes:
            log.info("Writes off: would PUT /spool/%d/measure weight=%.1f", spool_id, weight)
            return WriteResult(dry_run=True, spool=None)
        data = await self._request("PUT", f"/spool/{spool_id}/measure", {"weight": weight})
        return WriteResult(dry_run=False, spool=data if isinstance(data, dict) else None)

    async def patch(self, spool_id: int, fields: dict[str, Any]) -> WriteResult:
        if not self.writes:
            log.info("Writes off: would PATCH /spool/%d %s", spool_id, fields)
            return WriteResult(dry_run=True, spool=None)
        data = await self._request("PATCH", f"/spool/{spool_id}", fields)
        return WriteResult(dry_run=False, spool=data if isinstance(data, dict) else None)

    async def patch_filament(self, filament_id: int, fields: dict[str, Any]) -> WriteResult:
        """PATCH a filament; WriteResult.spool holds the returned filament."""
        if not self.writes:
            log.info("Writes off: would PATCH /filament/%d %s", filament_id, fields)
            return WriteResult(dry_run=True, spool=None)
        data = await self._request("PATCH", f"/filament/{filament_id}", fields)
        return WriteResult(dry_run=False, spool=data if isinstance(data, dict) else None)


def spool_color(filament: dict[str, Any]) -> str | None:
    colors = spool_colors(filament)
    return colors[0] if colors else None


def spool_colors(filament: dict[str, Any]) -> list[str]:
    """All filament colours as #RRGGBB (Spoolman multi_color_hexes, else color_hex)."""
    multi = filament.get("multi_color_hexes")
    raw = multi.split(",") if isinstance(multi, str) and multi.strip() else [filament.get("color_hex")]
    colors = []
    for item in raw:
        if isinstance(item, str) and item.strip().lstrip("#"):
            colors.append("#" + item.strip().lstrip("#")[:6].upper())
    return colors


def spool_tare(data: dict[str, Any]) -> tuple[float | None, str | None]:
    """Empty spool weight, resolved like Spoolman: spool, filament, then vendor."""
    filament = data.get("filament") or {}
    vendor = filament.get("vendor") or {}
    for value, source in (
        (data.get("spool_weight"), "spool"),
        (filament.get("spool_weight"), "filament"),
        (vendor.get("empty_spool_weight"), "vendor"),
    ):
        if isinstance(value, (int, float)) and not isinstance(value, bool):
            return float(value), source
    return None, None


def _number(value: Any) -> float | None:
    if isinstance(value, (int, float)) and not isinstance(value, bool):
        return round(float(value), 1)
    return None


def spool_info_from_api(data: dict[str, Any], low_stock_g: float) -> SpoolInfo:
    filament = data.get("filament") or {}
    vendor = filament.get("vendor") or {}
    remaining = _number(data.get("remaining_weight"))
    tare, tare_source = spool_tare(data)
    initial = _number(data.get("initial_weight")) or _number(filament.get("weight"))
    return SpoolInfo(
        id=int(data["id"]),
        found=True,
        vendor=vendor.get("name"),
        name=filament.get("name"),
        material=filament.get("material"),
        color=spool_color(filament),
        colors=spool_colors(filament),
        remaining_g=remaining,
        spool_weight_g=None if tare is None else round(tare, 1),
        expected_gross_g=None if tare is None or remaining is None else round(tare + remaining, 1),
        initial_weight_g=initial,
        used_weight_g=_number(data.get("used_weight")),
        tare_source=tare_source,
        location=data.get("location") or None,
        last_used=data.get("last_used"),
        archived=bool(data.get("archived", False)),
        low_stock=remaining is not None and remaining < low_stock_g,
    )


def spool_tag(data: dict[str, Any]) -> str | None:
    """Bambu RFID tray UUID linked to the spool. Spoolman keeps extra fields JSON-encoded, so it is a quoted
    string."""
    raw = (data.get("extra") or {}).get("tag")
    if not isinstance(raw, str) or not raw.strip():
        return None
    try:
        value = json.loads(raw)
    except ValueError:
        value = raw
    return value.strip().upper() or None if isinstance(value, str) else None


def _text(value: Any) -> str | None:
    return (value.strip() or None) if isinstance(value, str) else None


def _float(value: Any) -> float | None:
    return float(value) if isinstance(value, (int, float)) and not isinstance(value, bool) else None


def spool_details(data: dict[str, Any], low_stock_g: float) -> dict[str, Any]:
    """A spool for the popover and the spool card: the station's spool fields plus Spoolman fields the station
    doesn't keep."""
    filament = data.get("filament") or {}
    details = asdict(spool_info_from_api(data, low_stock_g))
    del details["message"]
    details.update(
        diameter_mm=_float(filament.get("diameter")),
        density=_float(filament.get("density")),
        extruder_temp=_float(filament.get("settings_extruder_temp")),
        bed_temp=_float(filament.get("settings_bed_temp")),
        remaining_length_mm=_float(data.get("remaining_length")),
        lot_nr=_text(data.get("lot_nr")),
        comment=_text(data.get("comment")),
        first_used=_text(data.get("first_used")),
        registered=_text(data.get("registered")),
        rfid=spool_tag(data) is not None,
    )
    return details


def spoolman_pages(api_url: str) -> str:
    """Spoolman serves its web pages where its API lives, without /api/v1."""
    url = api_url.rstrip("/")
    return url[: -len("/api/v1")] if url.endswith("/api/v1") else url


def spoolman_spool_url(pages: str, spool_id: int, host: str | None) -> str | None:
    """The spool's page in Spoolman. A Spoolman on the station itself (127.0.0.1) is linked through `host`: the
    name a browser opened the web view with, or the station's LAN address for the touch UI's QR code."""
    try:
        url = URL(pages)
        if url.host in LOOPBACK_HOSTS and host:
            url = url.with_host(host)
        return str(url / "spool" / "show" / str(spool_id))
    except (TypeError, ValueError):
        return None


def is_loopback_url(url: str) -> bool:
    try:
        return URL(url).host in LOOPBACK_HOSTS
    except (TypeError, ValueError):
        return False

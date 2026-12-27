#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = [
#   "playwright>=1.49",
# ]
# ///
"""Capture PNG screenshots of cpa-remote Web UI pages (offline or live)."""

from __future__ import annotations

import argparse
import functools
import json
import os
import re
import subprocess
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import NamedTuple
from urllib.parse import parse_qs, urlparse

REPO_ROOT = Path(__file__).resolve().parents[1]
TEMPLATE_RE = re.compile(
    r'const char (\w+)\[\]\s+PROGMEM\s*=\s*R"rawhtml\((.*?)\)rawhtml";',
    re.DOTALL,
)


class PageSpec(NamedTuple):
    offline_route: str
    live_sta_route: str | None
    live_ap_route: str | None
    filename: str
    default_viewport: tuple[int, int]
    template_name: str


PAGE_SPECS: dict[str, PageSpec] = {
    "portal": PageSpec("/portal", None, "/", "web_portal.png", (480, 900), "WIFI_PORTAL_HTML"),
    "dashboard": PageSpec("/", "/", None, "web_dashboard.png", (480, 900), "WIFI_DASHBOARD_HTML"),
    "remote": PageSpec("/remote", "/remote", None, "web_remote.png", (480, 900), "WIFI_REMOTE_HTML"),
    "integrations": PageSpec(
        "/integrations",
        "/integrations",
        None,
        "web_integrations.png",
        (480, 900),
        "WIFI_INTEGRATIONS_HTML",
    ),
    "wifi": PageSpec("/wifi", "/wifi", None, "web_wifi.png", (480, 900), "WIFI_SETTINGS_HTML"),
    "config": PageSpec("/config", "/config", None, "web_config.png", (760, 900), "WIFI_CONFIG_HTML"),
    "update": PageSpec("/update", "/update", "/update", "web_update.png", (480, 900), "WIFI_OTA_HTML"),
    "saved": PageSpec("/saved", None, None, "web_saved.png", (480, 900), "WIFI_SAVED_HTML"),
}

OFFLINE_DEFAULT_PAGES = [
    "portal",
    "dashboard",
    "remote",
    "integrations",
    "wifi",
    "config",
    "update",
    "saved",
]
LIVE_STA_DEFAULT_PAGES = ["dashboard", "remote", "integrations", "wifi", "config", "update"]
LIVE_AP_DEFAULT_PAGES = ["portal", "update"]

SAMPLE_NETWORK_LIST_HTML = (
    "<div class='net-item' data-ssid=\"HomeWiFi\" onclick='selectSSID(this)'>"
    "<span>HomeWiFi</span><span class='net-meta'>&#128274; -52 dBm</span></div>"
    "<div class='net-item' data-ssid=\"IoT-2G\" onclick='selectSSID(this)'>"
    "<span>IoT-2G</span><span class='net-meta'>&#128274; -64 dBm</span></div>"
    "<div class='net-item' data-ssid=\"GuestWiFi\" onclick='selectSSID(this)'>"
    "<span>GuestWiFi</span><span class='net-meta'>-73 dBm</span></div>"
)


def extract_progmem_templates(header_text: str) -> dict[str, str]:
    """Extract PROGMEM rawhtml template strings from wifi_portal_html.h."""
    return {match.group(1): match.group(2) for match in TEMPLATE_RE.finditer(header_text)}


def read_fw_version(repo_root: Path) -> str:
    version_file = repo_root / "version.txt"
    if version_file.is_file():
        return version_file.read_text(encoding="utf-8").strip() or "0.1.0"
    return "0.1.0"


def build_sample_replacements(fw_version: str) -> dict[str, str]:
    """Return realistic sample substitutions for every %TOKEN% in wifi_portal_html.h."""
    return {
        "%META_REFRESH%": "",
        "%FW_VERSION%": fw_version,
        "%NETWORK_LIST%": SAMPLE_NETWORK_LIST_HTML,
        "%SSID%": "HomeWiFi",
        "%IP%": "192.168.1.42",
        "%RSSI%": "-52",
        "%HOSTNAME%": "cpa-remote",
        "%WIFI_POWER%": "Always On",
        "%CONFIG_SOURCE%": "SD",
        "%AP_SSID%": "cpa-remote-A1B2",
        "%STT_URL%": "http://192.168.1.50:8080/inference",
        "%HA_URL%": "http://192.168.1.50:8123",
        "%HA_TOKEN%": "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.sample",
        "%ALWAYS_ON_CHECKED%": "checked",
        "%DEVICE_NAME%": "M5Stack Cardputer-Adv",
        "%HEADING_COLOR%": "#a6e3a1",
        "%HEADING%": "Action Complete",
        "%MESSAGE%": "Settings updated successfully.",
    }


def render_template(template: str, replacements: dict[str, str]) -> str:
    """Substitute placeholder tokens in an HTML template string."""
    rendered = template
    for token, value in replacements.items():
        rendered = rendered.replace(token, value)
    return rendered


def parse_viewport(raw: str) -> tuple[int, int]:
    """Parse a WxH viewport string into positive (width, height)."""
    parts = raw.lower().split("x")
    if len(parts) != 2:
        raise ValueError(f"Viewport must be WxH (e.g. 480x900), got {raw!r}")
    try:
        width = int(parts[0].strip())
        height = int(parts[1].strip())
    except ValueError as exc:
        raise ValueError(f"Viewport dimensions must be integers, got {raw!r}") from exc
    if width <= 0 or height <= 0:
        raise ValueError(f"Viewport dimensions must be > 0, got {raw!r}")
    return width, height


def normalize_base_url(raw: str) -> str:
    """Ensure base URL has an http(s) scheme and no trailing slash."""
    cleaned = raw.strip()
    if not cleaned:
        raise ValueError("URL cannot be empty")
    if not cleaned.startswith(("http://", "https://")):
        cleaned = f"http://{cleaned}"
    return cleaned.rstrip("/")


def _read_env_value(env_file: Path, key: str) -> str | None:
    if not env_file.is_file():
        return None
    prefix = f"{key}="
    for raw_line in env_file.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#") or not line.startswith(prefix):
            continue
        value = line[len(prefix) :].strip().strip('"').strip("'")
        return value or None
    return None


def resolve_live_url(
    url_arg: str | None,
    live: bool,
    ap: bool,
    env_file: Path | None = None,
) -> str | None:
    """Resolve target base URL, or None for offline mock-server mode."""
    if url_arg:
        return normalize_base_url(url_arg)
    if ap:
        return "http://192.168.4.1"
    if live:
        env_ip = os.environ.get("CPA_DEVICE_IP", "").strip()
        if env_ip:
            return normalize_base_url(env_ip)
        if env_file is not None:
            dotenv_ip = _read_env_value(env_file, "CPA_DEVICE_IP")
            if dotenv_ip:
                return normalize_base_url(dotenv_ip)
        return "http://cpa-remote.local"
    return None


def is_ap_url(live_url: str | None, ap_flag: bool) -> bool:
    if ap_flag:
        return True
    if not live_url:
        return False
    return urlparse(live_url).hostname == "192.168.4.1"


def resolve_pages(
    requested: list[str] | None,
    live_url: str | None,
    ap_mode: bool,
) -> list[str]:
    """Validate and resolve the list of page keys to capture."""
    if not requested:
        if live_url is None:
            return list(OFFLINE_DEFAULT_PAGES)
        return list(LIVE_AP_DEFAULT_PAGES if ap_mode else LIVE_STA_DEFAULT_PAGES)

    pages: list[str] = []
    for name in requested:
        key = name.strip().lower()
        if key not in PAGE_SPECS:
            valid = ", ".join(PAGE_SPECS.keys())
            raise ValueError(f"Unknown page {name!r}. Valid pages: {valid}")
        spec = PAGE_SPECS[key]
        if live_url is not None:
            route = spec.live_ap_route if ap_mode else spec.live_sta_route
            if route is None:
                mode_name = "AP" if ap_mode else "STA"
                raise ValueError(f"Page {key!r} is not available in live {mode_name} mode")
        pages.append(key)
    return pages


def _build_mock_files(repo_root: Path) -> dict[str, bytes]:
    files: dict[str, bytes] = {}
    sample_json = repo_root / "examples" / "cpa-remote.json"
    sample_ir = repo_root / "examples" / "remotes" / "lg_tv.ir"
    if sample_json.is_file():
        files["/cpa-remote.json"] = sample_json.read_bytes()
    else:
        files["/cpa-remote.json"] = b'{"default_device": "Apple TV", "devices": []}\n'
    if sample_ir.is_file():
        files["/remotes/lg_tv.ir"] = sample_ir.read_bytes()
    else:
        files["/remotes/lg_tv.ir"] = b"Filetype: IR signals file\nVersion: 1\n"
    return files


class _MockPortalHandler(BaseHTTPRequestHandler):
    def __init__(
        self,
        *args,
        html_routes: dict[str, bytes],
        mock_files: dict[str, bytes],
        fw_version: str,
        **kwargs,
    ) -> None:
        self._html_routes = html_routes
        self._mock_files = mock_files
        self._fw_version = fw_version
        super().__init__(*args, **kwargs)

    def _send_bytes(self, status: int, content_type: str, payload: bytes) -> None:
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    def do_GET(self) -> None:  # noqa: N802
        parsed = urlparse(self.path)
        path = parsed.path

        if path in self._html_routes:
            self._send_bytes(200, "text/html; charset=utf-8", self._html_routes[path])
            return

        if path == "/config/files":
            payload = {
                "storage": "SD",
                "config_source": "SD",
                "device_count": 3,
                "files": [
                    {"path": file_path, "size": len(data)}
                    for file_path, data in self._mock_files.items()
                ],
            }
            self._send_bytes(200, "application/json", json.dumps(payload).encode("utf-8"))
            return

        if path == "/config/file":
            qs = parse_qs(parsed.query)
            req_path = qs.get("path", [""])[0]
            if req_path in self._mock_files:
                self._send_bytes(200, "text/plain; charset=utf-8", self._mock_files[req_path])
                return
            self._send_bytes(404, "text/plain; charset=utf-8", b"File not found")
            return

        if path == "/api/status":
            payload = {
                "version": self._fw_version,
                "state": "connected",
                "ssid": "HomeWiFi",
                "ip": "192.168.1.42",
                "rssi": -52,
                "hostname": "cpa-remote",
                "ap_ssid": "cpa-remote-A1B2",
                "config_source": "SD",
                "idle_timeout_s": 0,
                "wifi_always_on": True,
                "last_error": "",
                "stt_enabled": False,
                "stt_configured": True,
                "stt_url": "http://192.168.1.50:8080/inference",
                "ha_configured": True,
                "ha_url": "http://192.168.1.50:8123",
                "ha_token_set": True,
            }
            self._send_bytes(200, "application/json", json.dumps(payload).encode("utf-8"))
            return

        self._send_bytes(404, "text/plain; charset=utf-8", b"Not found")

    def log_message(self, format: str, *args) -> None:  # noqa: A002
        return


def start_mock_server(repo_root: Path) -> tuple[ThreadingHTTPServer, threading.Thread, str]:
    """Start a local HTTP server rendering PROGMEM HTML templates with mock API routes."""
    header_text = (repo_root / "include" / "wifi_portal_html.h").read_text(encoding="utf-8")
    templates = extract_progmem_templates(header_text)
    fw_version = read_fw_version(repo_root)
    replacements = build_sample_replacements(fw_version)

    html_routes: dict[str, bytes] = {}
    for spec in PAGE_SPECS.values():
        raw_html = templates.get(spec.template_name)
        if raw_html is None:
            raise ValueError(f"Template {spec.template_name!r} not found in wifi_portal_html.h")
        html_routes[spec.offline_route] = render_template(raw_html, replacements).encode("utf-8")

    mock_files = _build_mock_files(repo_root)
    handler = functools.partial(
        _MockPortalHandler,
        html_routes=html_routes,
        mock_files=mock_files,
        fw_version=fw_version,
    )
    server = ThreadingHTTPServer(("127.0.0.1", 0), handler)
    host, port = server.server_address
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    return server, thread, f"http://{host}:{port}"


def _install_chromium() -> None:
    print("Installing Playwright Chromium browser...", flush=True)
    subprocess.run([sys.executable, "-m", "playwright", "install", "chromium"], check=True)


def capture_pages(
    base_url: str,
    pages: list[str],
    out_dir: Path,
    *,
    live_mode: bool,
    ap_mode: bool,
    viewport_override: tuple[int, int] | None = None,
    scale: int = 1,
    timeout_ms: int = 10000,
    install_browser: bool = False,
) -> list[Path]:
    """Capture screenshots for the selected pages via headless Chromium."""
    from playwright.sync_api import Error as PlaywrightError
    from playwright.sync_api import sync_playwright

    out_dir.mkdir(parents=True, exist_ok=True)
    saved: list[Path] = []

    with sync_playwright() as p:
        if install_browser:
            _install_chromium()
        try:
            browser = p.chromium.launch()
        except PlaywrightError as exc:
            msg = str(exc)
            if "Executable doesn't exist" in msg or "playwright install" in msg:
                raise RuntimeError(
                    "Playwright Chromium is not installed. Rerun with --install-browser."
                ) from exc
            if "error while loading shared libraries" in msg:
                raise RuntimeError(
                    "Chromium is missing system shared libraries. Install them with "
                    "`sudo apt-get install -y libnspr4 libnss3` "
                    "(or `uv run --with playwright playwright install-deps chromium`)."
                ) from exc
            raise

        try:
            for key in pages:
                spec = PAGE_SPECS[key]
                if not live_mode:
                    route = spec.offline_route
                elif ap_mode:
                    route = spec.live_ap_route
                else:
                    route = spec.live_sta_route
                if route is None:
                    continue

                width, height = viewport_override or spec.default_viewport
                context = browser.new_context(
                    viewport={"width": width, "height": height},
                    device_scale_factor=scale,
                )
                try:
                    page = context.new_page()
                    target_url = f"{base_url}{route}"
                    page.goto(target_url, wait_until="networkidle", timeout=timeout_ms)
                    if key == "config":
                        try:
                            page.wait_for_selector("#file-list", timeout=timeout_ms)
                        except PlaywrightError:
                            pass
                    page.wait_for_timeout(200)
                    out_path = out_dir / spec.filename
                    page.screenshot(path=str(out_path), full_page=True)
                    print(f"Saved {out_path} ({target_url})")
                    saved.append(out_path)
                finally:
                    context.close()
        finally:
            browser.close()

    return saved


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Capture PNG screenshots of cpa-remote Web UI pages."
    )
    parser.add_argument(
        "--url",
        help="Capture from an explicit live device base URL (e.g. http://192.168.1.42).",
    )
    parser.add_argument(
        "--live",
        action="store_true",
        help="Capture from live STA device (CPA_DEVICE_IP env/.env, else http://cpa-remote.local).",
    )
    parser.add_argument(
        "--ap",
        action="store_true",
        help="Capture from live AP setup portal (http://192.168.4.1).",
    )
    parser.add_argument(
        "--page",
        dest="pages",
        action="append",
        help=f"Page to capture (repeatable). Choices: {', '.join(PAGE_SPECS.keys())}.",
    )
    parser.add_argument(
        "--out-dir",
        type=Path,
        default=REPO_ROOT / "screenshots",
        help="Output directory for PNG screenshots (default: screenshots/).",
    )
    parser.add_argument(
        "--viewport",
        help="Override viewport size for all pages as WxH (e.g. 480x900).",
    )
    parser.add_argument(
        "--scale",
        type=int,
        default=1,
        help="Device scale factor (default: 1).",
    )
    parser.add_argument(
        "--timeout-ms",
        type=int,
        default=10000,
        help="Navigation timeout in milliseconds (default: 10000).",
    )
    parser.add_argument(
        "--install-browser",
        action="store_true",
        help="Install Playwright Chromium before capturing.",
    )
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)

    if args.scale < 1:
        parser.error("--scale must be >= 1")
    viewport_override = None
    if args.viewport:
        try:
            viewport_override = parse_viewport(args.viewport)
        except ValueError as exc:
            parser.error(str(exc))

    live_url = resolve_live_url(args.url, args.live, args.ap, env_file=REPO_ROOT / ".env")
    ap_mode = is_ap_url(live_url, args.ap)
    try:
        pages = resolve_pages(args.pages, live_url, ap_mode)
    except ValueError as exc:
        parser.error(str(exc))

    if live_url is not None:
        capture_pages(
            live_url,
            pages,
            args.out_dir,
            live_mode=True,
            ap_mode=ap_mode,
            viewport_override=viewport_override,
            scale=args.scale,
            timeout_ms=args.timeout_ms,
            install_browser=args.install_browser,
        )
        return 0

    server, thread, mock_url = start_mock_server(REPO_ROOT)
    try:
        capture_pages(
            mock_url,
            pages,
            args.out_dir,
            live_mode=False,
            ap_mode=False,
            viewport_override=viewport_override,
            scale=args.scale,
            timeout_ms=args.timeout_ms,
            install_browser=args.install_browser,
        )
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=2)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

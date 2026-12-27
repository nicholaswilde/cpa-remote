"""Unit tests for scripts/capture_web_screenshots.py."""

from __future__ import annotations

import json
import re
import sys
import urllib.error
import urllib.request
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "scripts"))

import capture_web_screenshots as web_shots  # noqa: E402

TOKEN_RE = re.compile(r"%[A-Z0-9_]+%")


def test_extract_and_render_all_progmem_templates() -> None:
    header_text = (REPO_ROOT / "include" / "wifi_portal_html.h").read_text(encoding="utf-8")
    templates = web_shots.extract_progmem_templates(header_text)

    expected = {
        "WIFI_PORTAL_HTML",
        "WIFI_DASHBOARD_HTML",
        "WIFI_REMOTE_HTML",
        "WIFI_INTEGRATIONS_HTML",
        "WIFI_SETTINGS_HTML",
        "WIFI_CONFIG_HTML",
        "WIFI_OTA_HTML",
        "WIFI_SAVED_HTML",
    }
    assert expected.issubset(templates.keys())

    replacements = web_shots.build_sample_replacements("1.2.3")
    for name, body in templates.items():
        rendered = web_shots.render_template(body, replacements)
        leftover = TOKEN_RE.findall(rendered)
        assert not leftover, f"Unresolved tokens in {name}: {leftover}"


def test_parse_viewport_and_normalize_url() -> None:
    assert web_shots.parse_viewport("480x900") == (480, 900)
    assert web_shots.parse_viewport("760X1024") == (760, 1024)
    for bad in ["480", "0x900", "-10x20", "axb"]:
        with pytest.raises(ValueError):
            web_shots.parse_viewport(bad)

    assert web_shots.normalize_base_url("192.168.1.42/") == "http://192.168.1.42"
    assert web_shots.normalize_base_url("http://cpa-remote.local/") == "http://cpa-remote.local"
    assert web_shots.normalize_base_url("https://example.test/") == "https://example.test"
    with pytest.raises(ValueError):
        web_shots.normalize_base_url("   ")


def test_resolve_live_url_precedence(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    env_file = tmp_path / ".env"
    env_file.write_text('CPA_DEVICE_IP="192.168.1.99"\n', encoding="utf-8")
    monkeypatch.delenv("CPA_DEVICE_IP", raising=False)

    assert web_shots.resolve_live_url(None, False, False, env_file) is None
    assert web_shots.resolve_live_url("10.0.0.5/", True, True, env_file) == "http://10.0.0.5"
    assert web_shots.resolve_live_url(None, True, True, env_file) == "http://192.168.4.1"
    assert web_shots.resolve_live_url(None, True, False, env_file) == "http://192.168.1.99"

    monkeypatch.setenv("CPA_DEVICE_IP", "192.168.1.77")
    assert web_shots.resolve_live_url(None, True, False, env_file) == "http://192.168.1.77"

    monkeypatch.delenv("CPA_DEVICE_IP", raising=False)
    assert web_shots.resolve_live_url(None, True, False, tmp_path / "missing.env") == (
        "http://cpa-remote.local"
    )


def test_resolve_pages_modes_and_validation() -> None:
    assert web_shots.resolve_pages(None, None, False) == [
        "portal",
        "dashboard",
        "remote",
        "integrations",
        "wifi",
        "config",
        "update",
        "saved",
    ]
    assert web_shots.resolve_pages(None, "http://192.168.1.42", False) == [
        "dashboard",
        "remote",
        "integrations",
        "wifi",
        "config",
        "update",
    ]
    assert web_shots.resolve_pages(None, "http://192.168.4.1", True) == ["portal", "update"]
    assert web_shots.resolve_pages(["portal", "wifi"], None, False) == ["portal", "wifi"]

    with pytest.raises(ValueError, match="Unknown page"):
        web_shots.resolve_pages(["nonexistent"], None, False)
    with pytest.raises(ValueError, match="not available in live STA mode"):
        web_shots.resolve_pages(["portal"], "http://192.168.1.42", False)
    with pytest.raises(ValueError, match="not available in live AP mode"):
        web_shots.resolve_pages(["dashboard"], "http://192.168.4.1", True)


def test_mock_server_routes_and_payloads() -> None:
    server, thread, base_url = web_shots.start_mock_server(REPO_ROOT)
    try:
        html_checks = {
            "/portal": ("Keep Wi-Fi always on",),
            "/": ("Cardputer Adv Remote", "Apple TV Text", "Integrations"),
            "/remote": ("Send Text to Apple TV",),
            "/integrations": (
                "Home Assistant",
                "Voice Search (STT)",
                "togglePwd('ha-token'",
                "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.sample",
            ),
            "/wifi": ("Wi-Fi &amp; Network", "Always On"),
            "/config": ("Config Manager",),
            "/update": ("Firmware Update",),
            "/saved": ("Configuration Saved",),
        }
        for route, markers in html_checks.items():
            with urllib.request.urlopen(f"{base_url}{route}", timeout=5) as resp:
                assert resp.status == 200
                body = resp.read().decode("utf-8")
                for marker in markers:
                    assert marker in body, f"Missing {marker!r} on {route}"
                assert not TOKEN_RE.findall(body), f"Unresolved token on {route}"

        with urllib.request.urlopen(f"{base_url}/config/files", timeout=5) as resp:
            assert resp.status == 200
            data = json.loads(resp.read().decode("utf-8"))
            assert data["storage"] == "SD"
            assert data["device_count"] == 3
            paths = {item["path"] for item in data["files"]}
            assert "/cpa-remote.json" in paths
            assert "/remotes/lg_tv.ir" in paths

        with urllib.request.urlopen(
            f"{base_url}/config/file?path=/cpa-remote.json", timeout=5
        ) as resp:
            assert resp.status == 200
            assert "devices" in resp.read().decode("utf-8")

        with pytest.raises(urllib.error.HTTPError) as exc_info:
            urllib.request.urlopen(f"{base_url}/config/file?path=/missing.json", timeout=5)
        assert exc_info.value.code == 404

        with urllib.request.urlopen(f"{base_url}/api/status", timeout=5) as resp:
            assert resp.status == 200
            status = json.loads(resp.read().decode("utf-8"))
            assert status["wifi_always_on"] is True
            assert status["idle_timeout_s"] == 0
            assert status["last_error"] == ""
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=2)

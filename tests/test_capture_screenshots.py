"""Unit tests for scripts/capture_screenshots.py."""

from __future__ import annotations

import io
import struct
import sys
import zlib
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "scripts"))

import capture_screenshots  # noqa: E402


def _parse_png_chunks(png: bytes) -> list[tuple[bytes, bytes]]:
    assert png.startswith(b"\x89PNG\r\n\x1a\n")
    pos = 8
    chunks: list[tuple[bytes, bytes]] = []
    while pos < len(png):
        length = struct.unpack(">I", png[pos : pos + 4])[0]
        chunk_type = png[pos + 4 : pos + 8]
        data = png[pos + 8 : pos + 8 + length]
        crc = struct.unpack(">I", png[pos + 8 + length : pos + 12 + length])[0]
        assert crc == (zlib.crc32(chunk_type + data) & 0xFFFFFFFF)
        chunks.append((chunk_type, data))
        pos += 12 + length
    return chunks


def test_encode_png_signature_ihdr_and_crc() -> None:
    # 2x2 image: red, green, blue, white
    rgb = bytes(
        [
            255, 0, 0, 0, 255, 0,
            0, 0, 255, 255, 255, 255,
        ]
    )

    png_1x = capture_screenshots.encode_png(2, 2, rgb, scale=1)
    chunks_1x = _parse_png_chunks(png_1x)
    assert [c[0] for c in chunks_1x] == [b"IHDR", b"IDAT", b"IEND"]
    w, h, bit_depth, color_type, comp, filt, interlace = struct.unpack(">IIBBBBB", chunks_1x[0][1])
    assert (w, h, bit_depth, color_type, comp, filt, interlace) == (2, 2, 8, 2, 0, 0, 0)
    raw_1x = zlib.decompress(chunks_1x[1][1])
    assert raw_1x == b"\x00" + rgb[:6] + b"\x00" + rgb[6:]

    png_2x = capture_screenshots.encode_png(2, 2, rgb, scale=2)
    chunks_2x = _parse_png_chunks(png_2x)
    w2, h2 = struct.unpack(">II", chunks_2x[0][1][:8])
    assert (w2, h2) == (4, 4)
    raw_2x = zlib.decompress(chunks_2x[1][1])
    row0 = b"\x00" + bytes([255, 0, 0, 255, 0, 0, 0, 255, 0, 0, 255, 0])
    row1 = b"\x00" + bytes([0, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255, 255])
    assert raw_2x == row0 + row0 + row1 + row1


def test_read_screenshot_frame_skips_logs_and_verifies_crc() -> None:
    payload = bytes([10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120])
    crc = zlib.crc32(payload) & 0xFFFFFFFF
    stream = io.BytesIO(
        b"[WiFi] Connecting...\n"
        b"\n"
        + f"CPA_SCR_BEGIN 2 2 RGB888 {len(payload)}\n".encode("ascii")
        + payload
        + f"CPA_SCR_END {crc:08X}\n".encode("ascii")
    )

    width, height, got = capture_screenshots.read_screenshot_frame(stream, timeout_s=2.0)
    assert (width, height) == (2, 2)
    assert got == payload


def test_read_screenshot_frame_detects_crc_mismatch() -> None:
    payload = bytes([1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12])
    bad_crc = (zlib.crc32(payload) ^ 0xFF) & 0xFFFFFFFF
    stream = io.BytesIO(
        f"CPA_SCR_BEGIN 2 2 RGB888 {len(payload)}\n".encode("ascii")
        + payload
        + f"CPA_SCR_END {bad_crc:08X}\n".encode("ascii")
    )

    with pytest.raises(RuntimeError, match="CRC32 mismatch"):
        capture_screenshots.read_screenshot_frame(stream, timeout_s=2.0)


def test_wait_for_ok_handles_logs_and_errors() -> None:
    ok_stream = io.BytesIO(b"[mDNS] ready\n\nCPA_OK SCREEN settings\n")
    assert capture_screenshots.wait_for_ok(ok_stream, "CPA_OK SCREEN", timeout_s=2.0) == (
        "CPA_OK SCREEN settings"
    )

    err_stream = io.BytesIO(b"[WiFi] idle\nCPA_ERR no_ble_device\n")
    with pytest.raises(RuntimeError, match="no_ble_device"):
        capture_screenshots.wait_for_ok(err_stream, "CPA_OK", timeout_s=2.0)

    with pytest.raises(RuntimeError, match="Timed out waiting for CPA_OK"):
        capture_screenshots.wait_for_ok(io.BytesIO(b""), "CPA_OK", timeout_s=0.0)


def test_encode_png_and_read_frame_error_paths() -> None:
    with pytest.raises(ValueError, match="Invalid dimensions"):
        capture_screenshots.encode_png(0, 2, b"")
    with pytest.raises(ValueError, match="Scale must be >= 1"):
        capture_screenshots.encode_png(1, 1, b"\x00\x00\x00", scale=0)
    with pytest.raises(ValueError, match="Expected 3 RGB bytes"):
        capture_screenshots.encode_png(1, 1, b"\x00")

    with pytest.raises(RuntimeError, match="Timed out waiting for CPA_SCR_BEGIN"):
        capture_screenshots.read_screenshot_frame(io.BytesIO(b""), timeout_s=0.0)

    with pytest.raises(RuntimeError, match="Invalid frame header"):
        capture_screenshots.read_screenshot_frame(
            io.BytesIO(b"CPA_SCR_BEGIN 2 2 RGB888 5\n"), timeout_s=2.0
        )

    with pytest.raises(RuntimeError, match="Device error"):
        capture_screenshots.read_screenshot_frame(io.BytesIO(b"CPA_ERR fail\n"), timeout_s=2.0)

    payload = bytes(range(12))
    with pytest.raises(RuntimeError, match="Timed out reading payload"):
        capture_screenshots.read_screenshot_frame(
            io.BytesIO(b"CPA_SCR_BEGIN 2 2 RGB888 12\n\x01\x02"), timeout_s=0.05
        )

    with pytest.raises(RuntimeError, match="Timed out waiting for CPA_SCR_END"):
        capture_screenshots.read_screenshot_frame(
            io.BytesIO(b"CPA_SCR_BEGIN 2 2 RGB888 12\n" + payload), timeout_s=0.05
        )

    with pytest.raises(RuntimeError, match="Unexpected trailer line"):
        capture_screenshots.read_screenshot_frame(
            io.BytesIO(b"CPA_SCR_BEGIN 2 2 RGB888 12\n" + payload + b"GARBAGE\n"),
            timeout_s=2.0,
        )


def test_detect_port_and_serial_helpers(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    import types

    def fake_port(device: str, vid: int | None = None):
        return types.SimpleNamespace(device=device, vid=vid)

    fake_ports: list = [fake_port("/dev/ttyACM0", capture_screenshots.ESP32_USB_VID)]
    fake_list_ports = types.SimpleNamespace(comports=lambda: fake_ports)
    fake_serial_tools = types.ModuleType("serial.tools")
    fake_serial_tools.list_ports = fake_list_ports  # type: ignore[attr-defined]

    class FakeSerial:
        def __init__(self) -> None:
            self.port = ""
            self.baudrate = 0
            self.timeout = 0.0
            self.dtr = True
            self.rts = True
            self.opened = False
            self.written: list[bytes] = []
            self.in_buf = io.BytesIO()

        def open(self) -> None:
            self.opened = True

        def __enter__(self):
            return self

        def __exit__(self, *_args):
            return False

        def reset_input_buffer(self) -> None:
            pass

        def write(self, data: bytes) -> None:
            self.written.append(data)

        def flush(self) -> None:
            pass

        def readline(self) -> bytes:
            return self.in_buf.readline()

        def read(self, n: int) -> bytes:
            return self.in_buf.read(n)

    fake_serial_mod = types.ModuleType("serial")
    fake_serial_mod.Serial = FakeSerial  # type: ignore[attr-defined]
    fake_serial_mod.tools = fake_serial_tools  # type: ignore[attr-defined]

    monkeypatch.setitem(sys.modules, "serial", fake_serial_mod)
    monkeypatch.setitem(sys.modules, "serial.tools", fake_serial_tools)
    monkeypatch.setitem(sys.modules, "serial.tools.list_ports", fake_list_ports)

    # Single ESP32 port
    assert capture_screenshots.detect_port() == "/dev/ttyACM0"

    # Multiple ESP32 ports
    fake_ports[:] = [
        fake_port("/dev/ttyACM0", capture_screenshots.ESP32_USB_VID),
        fake_port("/dev/ttyACM1", capture_screenshots.ESP32_USB_VID),
    ]
    with pytest.raises(RuntimeError, match="Multiple ESP32-S3 ports"):
        capture_screenshots.detect_port()

    # Single fallback candidate
    fake_ports[:] = [fake_port("/dev/ttyUSB0", 0x1234)]
    assert capture_screenshots.detect_port() == "/dev/ttyUSB0"

    # No candidate
    fake_ports[:] = [fake_port("/dev/ttyS0", 0x1234)]
    with pytest.raises(RuntimeError, match="No USB serial port found"):
        capture_screenshots.detect_port()

    # Multiple fallback candidates
    fake_ports[:] = [fake_port("/dev/ttyUSB0", 0x1234), fake_port("/dev/ttyACM0", 0x1234)]
    with pytest.raises(RuntimeError, match="Multiple serial ports found"):
        capture_screenshots.detect_port()

    ser = capture_screenshots.open_serial("/dev/ttyACM0", baud=115200, timeout=0.2)
    assert ser.opened and not ser.dtr and not ser.rts

    # ping_device success & retry failure
    ser.in_buf = io.BytesIO(b"CPA_OK PONG\n")
    capture_screenshots.ping_device(ser, attempts=2)
    assert ser.written[-1] == b"CPA:PING\n"

    monkeypatch.setattr(capture_screenshots.time, "sleep", lambda _s: None)
    ser.in_buf = io.BytesIO(b"CPA_ERR nope\nCPA_ERR nope\n")
    with pytest.raises(RuntimeError, match="did not respond"):
        capture_screenshots.ping_device(ser, attempts=2)

    # main() --current flow
    payload = bytes([255, 0, 0] * 4)
    crc = zlib.crc32(payload) & 0xFFFFFFFF
    frame = (
        b"CPA_OK PONG\n"
        + f"CPA_SCR_BEGIN 2 2 RGB888 {len(payload)}\n".encode("ascii")
        + payload
        + f"CPA_SCR_END {crc:08X}\n".encode("ascii")
    )
    out_png = tmp_path / "shot.png"

    def fake_open_current(_port: str):
        s = FakeSerial()
        s.in_buf = io.BytesIO(frame)
        return s

    monkeypatch.setattr(capture_screenshots, "open_serial", fake_open_current)
    assert capture_screenshots.main(["-p", "/dev/ttyACM0", "-o", str(out_png), "--scale", "2"]) == 0
    assert out_png.read_bytes().startswith(b"\x89PNG\r\n\x1a\n")

    # main() multi-screen flow with --screen and restore
    multi_stream = (
        b"CPA_OK PONG\n"
        b"CPA_OK SCREEN settings\n"
        + f"CPA_SCR_BEGIN 2 2 RGB888 {len(payload)}\n".encode("ascii")
        + payload
        + f"CPA_SCR_END {crc:08X}\n".encode("ascii")
        + b"CPA_OK SCREEN launcher\n"
    )
    out_dir = tmp_path / "shots"

    def fake_open_multi(_port: str):
        s = FakeSerial()
        s.in_buf = io.BytesIO(multi_stream)
        return s

    monkeypatch.setattr(capture_screenshots, "open_serial", fake_open_multi)
    assert (
        capture_screenshots.main(
            ["-p", "/dev/ttyACM0", "--out-dir", str(out_dir), "--screen", "settings", "--settle-ms", "0"]
        )
        == 0
    )
    assert (out_dir / "settings.png").is_file()

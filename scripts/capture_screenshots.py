#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = [
#   "pyserial>=3.5",
# ]
# ///
"""Capture PNG screenshots from cpa-remote over USB-C serial."""

from __future__ import annotations

import argparse
import re
import struct
import sys
import time
import zlib
from pathlib import Path
from typing import BinaryIO

DEFAULT_SCREENS: list[tuple[str, str]] = [
    ("launcher", "launcher.png"),
    ("remote", "remote.png"),
    ("ble", "ble_remote.png"),
    ("ble_type", "ble_type.png"),
    ("settings", "settings.png"),
    ("wifi", "wifi.png"),
    ("wifi_manual", "wifi_manual.png"),
    ("ir_learn", "ir_learn.png"),
]

BEGIN_RE = re.compile(r"^CPA_SCR_BEGIN\s+(\d+)\s+(\d+)\s+RGB888\s+(\d+)$")
END_RE = re.compile(r"^CPA_SCR_END\s+([0-9A-Fa-f]{8})$")
ESP32_USB_VID = 0x303A


def _png_chunk(chunk_type: bytes, data: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + data) & 0xFFFFFFFF
    return struct.pack(">I", len(data)) + chunk_type + data + struct.pack(">I", crc)


def encode_png(width: int, height: int, rgb_bytes: bytes, scale: int = 1) -> bytes:
    """Encode raw RGB888 bytes into a PNG image with optional nearest-neighbor scaling."""
    if width <= 0 or height <= 0:
        raise ValueError(f"Invalid dimensions: {width}x{height}")
    if scale < 1:
        raise ValueError(f"Scale must be >= 1, got {scale}")
    expected_len = width * height * 3
    if len(rgb_bytes) != expected_len:
        raise ValueError(f"Expected {expected_len} RGB bytes, got {len(rgb_bytes)}")

    out_w = width * scale
    out_h = height * scale
    stride = width * 3

    raw = bytearray()
    for y in range(height):
        row = rgb_bytes[y * stride : (y + 1) * stride]
        if scale == 1:
            scaled_row = row
        else:
            buf = bytearray(out_w * 3)
            for x in range(width):
                px = row[x * 3 : x * 3 + 3]
                base = x * scale * 3
                for s in range(scale):
                    buf[base + s * 3 : base + s * 3 + 3] = px
            scaled_row = bytes(buf)
        for _ in range(scale):
            raw.append(0)  # PNG filter type 0 (None)
            raw.extend(scaled_row)

    ihdr = struct.pack(">IIBBBBB", out_w, out_h, 8, 2, 0, 0, 0)
    compressed = zlib.compress(bytes(raw), level=6)
    return (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", compressed)
        + _png_chunk(b"IEND", b"")
    )


def _read_exact(stream: BinaryIO, count: int, deadline: float) -> bytes:
    buf = bytearray()
    while len(buf) < count:
        if time.monotonic() >= deadline:
            raise RuntimeError(f"Timed out reading payload ({len(buf)}/{count} bytes)")
        chunk = stream.read(count - len(buf))
        if chunk:
            buf.extend(chunk)
    return bytes(buf)


def read_screenshot_frame(stream: BinaryIO, timeout_s: float = 5.0) -> tuple[int, int, bytes]:
    """Read and CRC-verify a framed RGB888 screenshot from a serial stream."""
    deadline = time.monotonic() + timeout_s
    width = 0
    height = 0
    nbytes = 0

    while True:
        if time.monotonic() >= deadline:
            raise RuntimeError("Timed out waiting for CPA_SCR_BEGIN")
        raw_line = stream.readline()
        if not raw_line:
            continue
        line = raw_line.decode("utf-8", errors="ignore").strip()
        if not line:
            continue
        match = BEGIN_RE.match(line)
        if match:
            width = int(match.group(1))
            height = int(match.group(2))
            nbytes = int(match.group(3))
            expected = width * height * 3
            if width <= 0 or height <= 0 or nbytes != expected:
                raise RuntimeError(f"Invalid frame header: {line}")
            break
        if line.startswith("CPA_ERR"):
            raise RuntimeError(f"Device error: {line}")

    payload = _read_exact(stream, nbytes, deadline)

    while True:
        if time.monotonic() >= deadline:
            raise RuntimeError("Timed out waiting for CPA_SCR_END")
        raw_line = stream.readline()
        if not raw_line:
            continue
        line = raw_line.decode("utf-8", errors="ignore").strip()
        if not line:
            continue
        match = END_RE.match(line)
        if match:
            expected_crc = int(match.group(1), 16)
            actual_crc = zlib.crc32(payload) & 0xFFFFFFFF
            if actual_crc != expected_crc:
                raise RuntimeError(
                    f"CRC32 mismatch: expected {expected_crc:08X}, got {actual_crc:08X}"
                )
            return width, height, payload
        raise RuntimeError(f"Unexpected trailer line: {line}")


def wait_for_ok(
    stream: BinaryIO, expected_prefix: str = "CPA_OK", timeout_s: float = 3.0
) -> str:
    """Read lines until expected_prefix matches, ignoring unrelated device logs."""
    deadline = time.monotonic() + timeout_s
    while True:
        if time.monotonic() >= deadline:
            raise RuntimeError(f"Timed out waiting for {expected_prefix}")
        raw_line = stream.readline()
        if not raw_line:
            continue
        line = raw_line.decode("utf-8", errors="ignore").strip()
        if not line:
            continue
        if line.startswith(expected_prefix):
            return line
        if line.startswith("CPA_ERR"):
            raise RuntimeError(f"Device error: {line}")


def detect_port() -> str:
    """Auto-detect the ESP32-S3 USB serial port."""
    from serial.tools import list_ports  # type: ignore[import-untyped]

    ports = list(list_ports.comports())
    esp_ports = [p.device for p in ports if p.vid == ESP32_USB_VID]
    if len(esp_ports) == 1:
        return esp_ports[0]
    if len(esp_ports) > 1:
        raise RuntimeError(
            f"Multiple ESP32-S3 ports found ({', '.join(esp_ports)}); pass --port explicitly."
        )

    candidates = [
        p.device
        for p in ports
        if "ttyACM" in p.device or "ttyUSB" in p.device or "cu.usbmodem" in p.device
    ]
    if len(candidates) == 1:
        return candidates[0]
    if not candidates:
        raise RuntimeError(
            "No USB serial port found. Connect Cardputer-Adv and close any open serial monitor."
        )
    raise RuntimeError(
        f"Multiple serial ports found ({', '.join(candidates)}); pass --port explicitly."
    )


def open_serial(port: str, baud: int = 115200, timeout: float = 0.5):
    """Open serial port without asserting DTR/RTS so the ESP32-S3 does not reset."""
    import serial  # type: ignore[import-untyped]

    ser = serial.Serial()
    ser.port = port
    ser.baudrate = baud
    ser.timeout = timeout
    ser.dtr = False
    ser.rts = False
    ser.open()
    return ser


def send_line(ser, line: str) -> None:
    ser.write(f"{line}\n".encode("ascii"))
    ser.flush()


def ping_device(ser, attempts: int = 3) -> None:
    ser.reset_input_buffer()
    last_err: Exception | None = None
    for _ in range(attempts):
        send_line(ser, "CPA:PING")
        try:
            wait_for_ok(ser, "CPA_OK PONG", timeout_s=1.5)
            return
        except RuntimeError as exc:
            last_err = exc
            time.sleep(0.2)
    raise RuntimeError(f"Device did not respond to CPA:PING: {last_err}")


def capture_one(ser, output_path: Path, scale: int, timeout_s: float) -> tuple[int, int]:
    send_line(ser, "CPA:SCREENSHOT")
    width, height, rgb_bytes = read_screenshot_frame(ser, timeout_s=timeout_s)
    png_bytes = encode_png(width, height, rgb_bytes, scale=scale)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_bytes(png_bytes)
    return width * scale, height * scale


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Capture PNG screenshots from cpa-remote over USB-C serial."
    )
    parser.add_argument("-p", "--port", help="Serial port (auto-detected if omitted).")
    parser.add_argument(
        "-o",
        "--output",
        type=Path,
        help="Output PNG path (implies --current if --screen is not given).",
    )
    parser.add_argument(
        "--out-dir",
        type=Path,
        default=Path("screenshots"),
        help="Output directory for multi-screen capture (default: screenshots).",
    )
    parser.add_argument(
        "--current",
        action="store_true",
        help="Capture only the currently displayed screen without switching.",
    )
    parser.add_argument(
        "--screen",
        action="append",
        dest="screens",
        help="Screen target to capture (repeatable, e.g. --screen launcher --screen settings).",
    )
    parser.add_argument(
        "--scale",
        type=int,
        default=1,
        choices=range(1, 9),
        metavar="1..8",
        help="Integer nearest-neighbor pixel scale factor (default: 1).",
    )
    parser.add_argument(
        "--settle-ms",
        type=int,
        default=150,
        help="Delay in milliseconds after switching screens (default: 150).",
    )
    parser.add_argument(
        "--timeout",
        type=float,
        default=5.0,
        help="Per-frame serial read timeout in seconds (default: 5.0).",
    )
    parser.add_argument(
        "--no-restore",
        action="store_true",
        help="Do not return device to launcher after multi-screen capture.",
    )
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    if args.output and not args.screens:
        args.current = True

    port = args.port or detect_port()
    print(f"Using serial port: {port}")

    with open_serial(port) as ser:
        ping_device(ser)

        if args.current:
            out_path = args.output or (args.out_dir / "current.png")
            out_w, out_h = capture_one(ser, out_path, args.scale, args.timeout)
            print(f"Saved {out_path} ({out_w}x{out_h})")
            return 0

        if args.screens:
            targets = [
                (name, f"{re.sub(r'[^a-zA-Z0-9_-]+', '_', name.strip().lower())}.png")
                for name in args.screens
            ]
        else:
            targets = list(DEFAULT_SCREENS)

        for target, filename in targets:
            send_line(ser, f"CPA:SCREEN {target}")
            wait_for_ok(ser, "CPA_OK SCREEN", timeout_s=3.0)
            if args.settle_ms > 0:
                time.sleep(args.settle_ms / 1000.0)
            out_path = args.output if (args.output and len(targets) == 1) else (args.out_dir / filename)
            out_w, out_h = capture_one(ser, out_path, args.scale, args.timeout)
            print(f"Saved {out_path} ({out_w}x{out_h})")

        if not args.no_restore:
            send_line(ser, "CPA:SCREEN launcher")
            wait_for_ok(ser, "CPA_OK SCREEN", timeout_s=3.0)
            print("Restored launcher screen.")

    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except RuntimeError as exc:
        print(f"Error: {exc}", file=sys.stderr)
        raise SystemExit(1)

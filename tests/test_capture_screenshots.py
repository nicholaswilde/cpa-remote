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

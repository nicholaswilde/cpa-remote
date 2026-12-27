#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = []
# ///
"""Convert Flipper-IRDB .ir files into cpa-remote JSON configuration."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

MAX_RAW_TIMINGS = 512
DEFAULT_MAX_COMMANDS = 32
ACCENT_CYCLE = ("mauve", "blue", "peach", "green", "sapphire", "pink")
FALLBACK_KEYS = "1234567890qwertyuoasdfgjklzxcvbn"


def rev_byte(value: int) -> int:
    """Reverse the 8 bits of a single byte."""
    out = 0
    for _ in range(8):
        out = (out << 1) | (value & 1)
        value >>= 1
    return out


def rev_bits(value: int, nbits: int) -> int:
    """Reverse the lowest nbits bits of an integer."""
    out = 0
    for _ in range(nbits):
        out = (out << 1) | (value & 1)
        value >>= 1
    return out


def parse_flipper_bytes(text: str) -> list[int] | None:
    """Parse 4 space-separated hex bytes (LSB-first Flipper format)."""
    parts = text.strip().split()
    if len(parts) < 4:
        return None
    out: list[int] = []
    for part in parts[:4]:
        try:
            val = int(part, 16)
        except ValueError:
            return None
        if not 0 <= val <= 0xFF:
            return None
        out.append(val)
    return out


def convert_parsed(
    protocol_name: str, addr: list[int], cmd: list[int]
) -> tuple[str, int, int] | None:
    """Convert Flipper parsed address/command bytes to (protocol, code, bits)."""
    lower = protocol_name.strip().lower()
    if lower == "nec":
        ra = rev_byte(addr[0])
        rc = rev_byte(cmd[0])
        code = (ra << 24) | ((~ra & 0xFF) << 16) | (rc << 8) | (~rc & 0xFF)
        return ("NEC", code, 32)
    if lower == "necext":
        ra0 = rev_byte(addr[0])
        ra1 = rev_byte(addr[1])
        rc0 = rev_byte(cmd[0])
        rc1 = rev_byte(cmd[1]) if cmd[1] != 0 else (~rc0 & 0xFF)
        code = (ra0 << 24) | (ra1 << 16) | (rc0 << 8) | rc1
        return ("NEC", code, 32)
    if lower == "samsung32":
        rc = rev_byte(addr[0])
        rk = rev_byte(cmd[0])
        code = (rc << 24) | (rc << 16) | (rk << 8) | (~rk & 0xFF)
        return ("SAMSUNG", code, 32)
    if lower == "sirc":
        raw = ((addr[0] & 0x1F) << 7) | (cmd[0] & 0x7F)
        return ("SONY", rev_bits(raw, 12), 12)
    if lower == "sirc15":
        raw = ((addr[0] & 0xFF) << 7) | (cmd[0] & 0x7F)
        return ("SONY", rev_bits(raw, 15), 15)
    if lower == "sirc20":
        addr20 = addr[0] | (addr[1] << 8)
        ext = (addr20 >> 5) & 0xFF
        raw = (((ext << 5) | (addr20 & 0x1F)) << 7) | (cmd[0] & 0x7F)
        return ("SONY", rev_bits(raw, 20), 20)
    if lower == "rc5":
        return ("RC5", ((addr[0] & 0x1F) << 6) | (cmd[0] & 0x3F), 12)
    if lower == "rc5x":
        s2 = (cmd[0] >> 6) & 1
        return ("RC5", (s2 << 12) | ((addr[0] & 0x1F) << 6) | (cmd[0] & 0x3F), 13)
    if lower == "rc6":
        return ("RC6", ((addr[0] & 0xFF) << 8) | cmd[0], 20)
    if lower in {"kaseikyo", "panasonic"}:
        address = addr[0] | (addr[1] << 8) | (addr[2] << 16) | (addr[3] << 24)
        command = cmd[0] | (cmd[1] << 8)
        kid = (address >> 24) & 0x03
        vendor_id = (address >> 8) & 0xFFFF
        genre1 = (address >> 4) & 0x0F
        genre2 = address & 0x0F
        d = [0] * 6
        d[0] = vendor_id & 0xFF
        d[1] = (vendor_id >> 8) & 0xFF
        vp = d[0] ^ d[1]
        vp = (vp & 0x0F) ^ (vp >> 4)
        d[2] = (vp & 0x0F) | (genre1 << 4)
        d[3] = (genre2 & 0x0F) | ((command & 0x0F) << 4)
        d[4] = (kid << 6) | ((command >> 4) & 0x3F)
        d[5] = d[2] ^ d[3] ^ d[4]
        code = 0
        for byte_val in d:
            code = (code << 8) | rev_byte(byte_val)
        return ("PANASONIC", code, 48)
    if lower == "lg":
        cmd16 = cmd[0] | (cmd[1] << 8)
        checksum = (
            ((cmd16 >> 12) & 0xF)
            + ((cmd16 >> 8) & 0xF)
            + ((cmd16 >> 4) & 0xF)
            + (cmd16 & 0xF)
        ) & 0xF
        return ("LG", (addr[0] << 20) | (cmd16 << 4) | checksum, 28)
    if lower == "jvc":
        return ("JVC", (rev_byte(addr[0]) << 8) | rev_byte(cmd[0]), 16)
    if lower == "denon":
        code = (rev_bits(addr[0] & 0x1F, 5) << 10) | (rev_byte(cmd[0]) << 2)
        return ("DENON", code, 15)
    if lower == "sharp":
        code = (rev_bits(addr[0] & 0x1F, 5) << 10) | (rev_byte(cmd[0]) << 2) | 0x02
        return ("SHARP", code, 15)
    return None


def parse_key_spec(text: str) -> str:
    """Normalize explicit key: value to internal single-char token."""
    trimmed = text.strip()
    if not trimmed:
        return ""
    if len(trimmed) == 1:
        ch = trimmed[0]
        if 0x20 <= ord(ch) <= 0x7E and ch != "`":
            return ch
        return ""
    lower = trimmed.lower()
    if lower in {"enter", "ok", "return", "ent"}:
        return "\n"
    if lower in {"space", "spc"}:
        return " "
    if lower in {"del", "backspace", "bs"}:
        return "\b"
    return ""


def format_json_key(key: str) -> str:
    """Serialize internal key token into cpa-remote JSON key string."""
    if key == "\n":
        return "enter"
    if key == " ":
        return "space"
    if key == "\b":
        return "del"
    return key


def normalize_name(name: str) -> str:
    return "".join(
        ch.lower() for ch in name if not ch.isspace() and ch != "_"
    )


def preferred_auto_key(name: str) -> str:
    """Mirror firmware auto-key assignment from src/config_loader.cpp."""
    raw = name.strip().lower()
    clean = normalize_name(name)
    if clean in {"power", "pwr", "onoff"}:
        return "p"
    if raw == "vol+" or clean in {"volup", "volumeup", "volume+", "vol+"}:
        return "="
    if raw == "vol-" or clean in {
        "voldn",
        "voldown",
        "volumedown",
        "volumedn",
        "volume-",
        "vol-",
    }:
        return "-"
    if clean == "mute":
        return "m"
    if clean in {"up", "navup"}:
        return ";"
    if clean in {"down", "dn", "navdown"}:
        return "."
    if clean in {"left", "navleft"}:
        return ","
    if clean in {"right", "navright"}:
        return "/"
    if clean in {"ok", "enter", "select"}:
        return "\n"
    if clean in {"play", "pause", "playpause"}:
        return " "
    if clean in {"menu", "back", "return", "exit"}:
        return "\b"
    if clean == "home":
        return "h"
    if clean in {"input", "source", "hdmi", "av"}:
        return "i"
    if raw == "ch+" or clean in {"chup", "chnext", "channelup", "ch+"}:
        return "]"
    if raw == "ch-" or clean in {"chdown", "chdn", "chprev", "channeldown", "ch-"}:
        return "["
    if len(clean) == 1 and clean.isdigit():
        return clean
    return ""


def assign_key(name: str, used: set[str]) -> str:
    preferred = preferred_auto_key(name)
    if preferred and preferred not in used:
        used.add(preferred)
        return preferred
    for candidate in FALLBACK_KEYS:
        if candidate not in used:
            used.add(candidate)
            return candidate
    return ""


def device_name_from_path(path: Path) -> str:
    stem = path.stem.replace("_", " ").replace("-", " ").strip()
    return stem or "IR Remote"


def parse_ir_file(
    path: Path, accent: str, max_commands: int
) -> dict[str, Any] | None:
    """Parse one Flipper .ir file into a cpa-remote JSON device dict."""
    try:
        raw_text = path.read_text(encoding="utf-8-sig")
    except OSError as exc:
        print(f"warning: cannot read {path}: {exc}", file=sys.stderr)
        return None

    lines = raw_text.splitlines()
    header_step = 0
    header_end = 0
    valid_header = False
    for idx, line in enumerate(lines):
        stripped = line.strip()
        if not stripped or stripped.startswith("#"):
            continue
        if header_step == 0:
            if stripped not in {
                "Filetype: IR signals file",
                "Filetype: IR library file",
            }:
                print(f"warning: skipping {path}: invalid Filetype header", file=sys.stderr)
                return None
            header_step = 1
        elif header_step == 1:
            valid_header = stripped == "Version: 1"
            header_end = idx + 1
            break

    if not valid_header:
        print(f"warning: skipping {path}: missing Version: 1", file=sys.stderr)
        return None

    parsed_entries: list[dict[str, Any]] = []
    current: dict[str, str] = {}

    def flush() -> None:
        name = current.get("name", "").strip()
        if not name or len(parsed_entries) >= max_commands:
            current.clear()
            return
        cmd_type = current.get("type", "").strip().lower()
        explicit_key = parse_key_spec(current.get("key", ""))
        label = name[:14]

        if cmd_type == "parsed":
            addr = parse_flipper_bytes(current.get("address", ""))
            code_bytes = parse_flipper_bytes(current.get("command", ""))
            proto_name = current.get("protocol", "")
            converted = (
                convert_parsed(proto_name, addr, code_bytes)
                if addr is not None and code_bytes is not None
                else None
            )
            if converted is None:
                print(
                    f"warning: {path}: skipping unsupported command '{name}' ({proto_name})",
                    file=sys.stderr,
                )
            else:
                proto, code, bits = converted
                if bits == 48:
                    code_str = f"0x{code:012X}"
                elif bits == 32:
                    code_str = f"0x{code:08X}"
                elif bits == 16:
                    code_str = f"0x{code:04X}"
                else:
                    code_str = f"0x{code:X}"
                parsed_entries.append(
                    {
                        "_key": explicit_key,
                        "label": label,
                        "protocol": proto,
                        "code": code_str,
                        "bits": bits,
                    }
                )
        elif cmd_type == "raw":
            try:
                freq = int(current.get("frequency", "38000"))
            except ValueError:
                freq = 38000
            if not 10000 <= freq <= 100000:
                freq = 38000
            timings: list[int] = []
            for token in current.get("data", "").split():
                if len(timings) >= MAX_RAW_TIMINGS:
                    break
                try:
                    val = int(token, 10)
                except ValueError:
                    break
                if 0 < val <= 65535:
                    timings.append(val)
            if timings:
                parsed_entries.append(
                    {
                        "_key": explicit_key,
                        "label": label,
                        "protocol": "RAW",
                        "freq": freq,
                        "raw": timings,
                    }
                )
            else:
                print(
                    f"warning: {path}: skipping empty raw command '{name}'",
                    file=sys.stderr,
                )
        else:
            print(
                f"warning: {path}: skipping unknown type '{cmd_type}' for '{name}'",
                file=sys.stderr,
            )
        current.clear()

    for line in lines[header_end:]:
        stripped = line.strip()
        if not stripped or stripped.startswith("#") or ":" not in stripped:
            continue
        field, value = stripped.split(":", 1)
        key_name = field.strip().lower()
        val = value.strip()
        if key_name == "name":
            flush()
        current[key_name] = val
    flush()

    if not parsed_entries:
        print(f"warning: skipping {path}: no valid commands", file=sys.stderr)
        return None

    # Reserve explicit key: overrides first, then auto-assign remaining commands.
    used_keys: set[str] = {e["_key"] for e in parsed_entries if e["_key"]}
    commands: list[dict[str, Any]] = []
    for entry in parsed_entries:
        key_tok = entry.pop("_key") or assign_key(entry["label"], used_keys)
        if not key_tok:
            print(
                f"warning: {path}: no free key left for '{entry['label']}'",
                file=sys.stderr,
            )
            continue
        cmd_obj: dict[str, Any] = {"key": format_json_key(key_tok)}
        cmd_obj.update(entry)
        commands.append(cmd_obj)

    return {
        "name": device_name_from_path(path),
        "subtitle": "IR · Converted",
        "mode": "ir",
        "accent": accent,
        "commands": commands,
    }


def collect_ir_files(inputs: list[str]) -> list[Path]:
    """Expand file/directory arguments into a sorted list of .ir files."""
    files: list[Path] = []
    for raw in inputs:
        path = Path(raw)
        if path.is_dir():
            found = sorted(
                p
                for p in path.iterdir()
                if p.is_file() and not p.name.startswith(".") and p.suffix.lower() == ".ir"
            )
            files.extend(found)
        elif path.is_file():
            files.append(path)
        else:
            print(f"warning: path not found: {raw}", file=sys.stderr)
    return files


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Convert Flipper-IRDB .ir files into cpa-remote JSON config."
    )
    parser.add_argument(
        "inputs",
        nargs="+",
        help="One or more .ir files or directories containing .ir files.",
    )
    parser.add_argument(
        "-o", "--output", help="Write JSON output to file (defaults to stdout)."
    )
    parser.add_argument(
        "--accent",
        help="Catppuccin Mocha accent color for all converted devices.",
    )
    parser.add_argument(
        "--include-defaults",
        action="store_true",
        help="Set include_defaults=true in generated JSON.",
    )
    parser.add_argument(
        "--ble-name",
        help="Optional ble_name override for generated JSON.",
    )
    parser.add_argument(
        "--max-commands",
        type=int,
        default=DEFAULT_MAX_COMMANDS,
        help=f"Maximum commands per device (default: {DEFAULT_MAX_COMMANDS}).",
    )
    args = parser.parse_args()

    ir_files = collect_ir_files(args.inputs)
    devices: list[dict[str, Any]] = []
    for idx, ir_path in enumerate(ir_files):
        accent = args.accent or ACCENT_CYCLE[idx % len(ACCENT_CYCLE)]
        device = parse_ir_file(ir_path, accent, args.max_commands)
        if device is not None:
            devices.append(device)

    if not devices:
        print("error: no valid .ir devices converted", file=sys.stderr)
        return 1

    payload: dict[str, Any] = {}
    if args.ble_name:
        payload["ble_name"] = args.ble_name
    payload["include_defaults"] = bool(args.include_defaults)
    payload["devices"] = devices

    rendered = json.dumps(payload, indent=2) + "\n"
    if args.output:
        Path(args.output).write_text(rendered, encoding="utf-8")
    else:
        sys.stdout.write(rendered)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

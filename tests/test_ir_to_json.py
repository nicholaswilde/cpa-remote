"""Unit tests for scripts/ir_to_json.py."""

from __future__ import annotations

import json
import sys
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "scripts"))

import ir_to_json  # noqa: E402


def test_rev_byte_and_rev_bits() -> None:
    assert ir_to_json.rev_byte(0x04) == 0x20
    assert ir_to_json.rev_byte(0x08) == 0x10
    assert ir_to_json.rev_byte(0x00) == 0x00
    assert ir_to_json.rev_byte(0xFF) == 0xFF
    assert ir_to_json.rev_bits(0x01, 12) == 0x800
    assert ir_to_json.rev_bits(0x0095, 12) == 0xA90


def test_parse_flipper_bytes() -> None:
    assert ir_to_json.parse_flipper_bytes("04 00 00 00") == [0x04, 0x00, 0x00, 0x00]
    assert ir_to_json.parse_flipper_bytes(" 0a ff 1B 00 ") == [0x0A, 0xFF, 0x1B, 0x00]
    assert ir_to_json.parse_flipper_bytes("04 00 00") is None
    assert ir_to_json.parse_flipper_bytes("ZZ 00 00 00") is None
    assert ir_to_json.parse_flipper_bytes("100 00 00 00") is None


@pytest.mark.parametrize(
    ("protocol", "addr", "cmd", "expected"),
    [
        ("NEC", [0x04, 0, 0, 0], [0x08, 0, 0, 0], ("NEC", 0x20DF10EF, 32)),
        ("NECext", [0x04, 0x01, 0, 0], [0x08, 0x00, 0, 0], ("NEC", 0x208010EF, 32)),
        ("NECext", [0x04, 0x01, 0, 0], [0x08, 0x02, 0, 0], ("NEC", 0x20801040, 32)),
        ("Samsung32", [0x07, 0, 0, 0], [0x02, 0, 0, 0], ("SAMSUNG", 0xE0E040BF, 32)),
        ("SIRC", [0x01, 0, 0, 0], [0x15, 0, 0, 0], ("SONY", 0xA90, 12)),
        ("SIRC15", [0x90, 0, 0, 0], [0x15, 0, 0, 0], ("SONY", 0x5409, 15)),
        ("SIRC20", [0x3A, 0x01, 0, 0], [0x15, 0, 0, 0], ("SONY", 0xA8B90, 20)),
        ("RC5", [0x00, 0, 0, 0], [0x0C, 0, 0, 0], ("RC5", 0x00C, 12)),
        ("RC5X", [0x01, 0, 0, 0], [0x05, 0, 0, 0], ("RC5", 0x0045, 13)),
        ("RC5X", [0x01, 0, 0, 0], [0x45, 0, 0, 0], ("RC5", 0x1045, 13)),
        ("RC6", [0x04, 0, 0, 0], [0x0C, 0, 0, 0], ("RC6", 0x040C, 20)),
        ("Kaseikyo", [0xAC, 0x02, 0x20, 0x00], [0xD1, 0x03, 0, 0], ("PANASONIC", 0x40040538BC81, 48)),
        ("Panasonic", [0xAC, 0x02, 0x20, 0x00], [0x3D, 0, 0, 0], ("PANASONIC", 0x4004053BC0FE, 48)),
        ("LG", [0x04, 0, 0, 0], [0x08, 0, 0, 0], ("LG", 0x0400088, 28)),
        ("JVC", [0x03, 0, 0, 0], [0x17, 0, 0, 0], ("JVC", 0xC0E8, 16)),
        ("Denon", [0x04, 0, 0, 0], [0x21, 0, 0, 0], ("DENON", 0x1210, 15)),
        ("Sharp", [0x01, 0, 0, 0], [0x16, 0, 0, 0], ("SHARP", 0x41A2, 15)),
        ("Unknown", [0, 0, 0, 0], [0, 0, 0, 0], None),
    ],
)
def test_convert_parsed(
    protocol: str,
    addr: list[int],
    cmd: list[int],
    expected: tuple[str, int, int] | None,
) -> None:
    assert ir_to_json.convert_parsed(protocol, addr, cmd) == expected


def test_key_helpers() -> None:
    assert ir_to_json.parse_key_spec("p") == "p"
    assert ir_to_json.parse_key_spec("`") == ""
    assert ir_to_json.parse_key_spec("Enter") == "\n"
    assert ir_to_json.parse_key_spec("SPACE") == " "
    assert ir_to_json.parse_key_spec("bs") == "\b"
    assert ir_to_json.parse_key_spec("invalid") == ""

    assert ir_to_json.format_json_key("\n") == "enter"
    assert ir_to_json.format_json_key(" ") == "space"
    assert ir_to_json.format_json_key("\b") == "del"
    assert ir_to_json.format_json_key("m") == "m"

    assert ir_to_json.preferred_auto_key("Vol+") == "="
    assert ir_to_json.preferred_auto_key("Vol_dn") == "-"
    assert ir_to_json.preferred_auto_key("Play_Pause") == " "
    used: set[str] = {"p"}
    assert ir_to_json.assign_key("Power", used) == "1"


def test_parse_example_lg_tv_ir() -> None:
    lg_path = REPO_ROOT / "examples" / "remotes" / "lg_tv.ir"
    device = ir_to_json.parse_ir_file(lg_path, "mauve", 32)
    assert device is not None
    assert device["name"] == "lg tv"
    assert device["accent"] == "mauve"
    assert device["mode"] == "ir"

    by_key = {cmd["key"]: cmd for cmd in device["commands"]}
    assert by_key["p"]["code"] == "0x20DF10EF"
    assert by_key["="]["code"] == "0x20DF40BF"
    assert by_key["-"]["code"] == "0x20DFC03F"
    assert by_key["m"]["code"] == "0x20DF906F"
    assert by_key["i"]["code"] == "0x20DFD02F"


def test_parse_example_apple_tv_learned_ir() -> None:
    path = REPO_ROOT / "examples" / "remotes" / "apple_tv_learned.ir"
    device = ir_to_json.parse_ir_file(path, "blue", 32)
    assert device is not None
    commands = device["commands"]
    assert len(commands) == 17

    keys = [cmd["key"] for cmd in commands]
    assert len(set(keys)) == 17
    assert set(keys) == {
        ";", ".", ",", "/", "enter", "del", "space",
        "p", "x", "b", "f", "[", "]", "1", "2", "c", "i",
    }
    codes = [cmd["code"] for cmd in commands]
    assert len(set(codes)) == 17
    for cmd in commands:
        assert cmd["protocol"] == "NEC"
        assert cmd["bits"] == 32
        assert cmd["code"].startswith("0x5AA5")

    by_key = {cmd["key"]: cmd for cmd in commands}
    assert by_key[";"]["code"] == "0x5AA5807F"


def test_parse_ir_file_key_override_raw_and_limits(tmp_path: Path) -> None:
    ir_file = tmp_path / "mixed_device.ir"
    timings = " ".join(["500"] * 600)
    ir_file.write_text(
        "\n".join(
            [
                "Filetype: IR library file",
                "Version: 1",
                "name: Power",
                "type: parsed",
                "protocol: NEC",
                "address: 04 00 00 00",
                "command: 08 00 00 00",
                "name: VeryLongCommandNameHere",
                "key: p",
                "type: parsed",
                "protocol: NEC",
                "address: 04 00 00 00",
                "command: 09 00 00 00",
                "name: RawBurst",
                "type: raw",
                "frequency: 999999",
                f"data: {timings}",
                "name: RawEmpty",
                "type: raw",
                "frequency: 38000",
                "data: ",
                "name: WeirdType",
                "type: bogus",
            ]
        ),
        encoding="utf-8",
    )

    device = ir_to_json.parse_ir_file(ir_file, "blue", 32)
    assert device is not None
    assert len(device["commands"]) == 3
    by_label = {cmd["label"]: cmd for cmd in device["commands"]}
    assert "VeryLongComman" in by_label
    assert by_label["VeryLongComman"]["key"] == "p"
    assert by_label["Power"]["key"] != "p"
    assert by_label["RawBurst"]["protocol"] == "RAW"
    assert by_label["RawBurst"]["freq"] == 38000
    assert len(by_label["RawBurst"]["raw"]) == ir_to_json.MAX_RAW_TIMINGS

    limited = ir_to_json.parse_ir_file(ir_file, "blue", 1)
    assert limited is not None
    assert len(limited["commands"]) == 1


def test_parse_ir_file_errors(tmp_path: Path) -> None:
    missing = tmp_path / "does_not_exist.ir"
    assert ir_to_json.parse_ir_file(missing, "mauve", 32) is None

    bad_type = tmp_path / "bad_type.ir"
    bad_type.write_text("Filetype: Something Else\nVersion: 1\n", encoding="utf-8")
    assert ir_to_json.parse_ir_file(bad_type, "mauve", 32) is None

    bad_ver = tmp_path / "bad_ver.ir"
    bad_ver.write_text("Filetype: IR signals file\nVersion: 9\n", encoding="utf-8")
    assert ir_to_json.parse_ir_file(bad_ver, "mauve", 32) is None


def test_cli_main_directory_and_failure(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    in_dir = tmp_path / "remotes"
    in_dir.mkdir()
    src_ir = REPO_ROOT / "examples" / "remotes" / "lg_tv.ir"
    (in_dir / "lg_tv.ir").write_text(src_ir.read_text(encoding="utf-8"), encoding="utf-8")
    out_file = tmp_path / "out.json"

    monkeypatch.setattr(
        sys,
        "argv",
        [
            "ir_to_json.py",
            str(in_dir),
            "-o",
            str(out_file),
            "--include-defaults",
            "--ble-name",
            "test-ble",
            "--accent",
            "teal",
        ],
    )
    assert ir_to_json.main() == 0
    data = json.loads(out_file.read_text(encoding="utf-8"))
    assert data["ble_name"] == "test-ble"
    assert data["include_defaults"] is True
    assert len(data["devices"]) == 1
    assert data["devices"][0]["accent"] == "teal"

    bad_file = tmp_path / "bad.ir"
    bad_file.write_text("not an ir file\n", encoding="utf-8")
    monkeypatch.setattr(sys, "argv", ["ir_to_json.py", str(bad_file)])
    assert ir_to_json.main() == 1


def test_parse_ir_file_hex_formatting_wave4(tmp_path: Path) -> None:
    ir_file = tmp_path / "wave4_protos.ir"
    ir_file.write_text(
        "\n".join(
            [
                "Filetype: IR signals file",
                "Version: 1",
                "name: PanaPwr",
                "type: parsed",
                "protocol: Kaseikyo",
                "address: AC 02 20 00",
                "command: D1 03 00 00",
                "name: JvcPwr",
                "type: parsed",
                "protocol: JVC",
                "address: 03 00 00 00",
                "command: 17 00 00 00",
                "name: LgPwr",
                "type: parsed",
                "protocol: LG",
                "address: 04 00 00 00",
                "command: 08 00 00 00",
                "name: DenonPwr",
                "type: parsed",
                "protocol: Denon",
                "address: 04 00 00 00",
                "command: 21 00 00 00",
                "name: SharpPwr",
                "type: parsed",
                "protocol: Sharp",
                "address: 01 00 00 00",
                "command: 16 00 00 00",
            ]
        ),
        encoding="utf-8",
    )
    device = ir_to_json.parse_ir_file(ir_file, "green", 32)
    assert device is not None
    by_label = {cmd["label"]: cmd for cmd in device["commands"]}
    assert by_label["PanaPwr"]["protocol"] == "PANASONIC"
    assert by_label["PanaPwr"]["code"] == "0x40040538BC81"
    assert by_label["PanaPwr"]["bits"] == 48
    assert by_label["JvcPwr"]["protocol"] == "JVC"
    assert by_label["JvcPwr"]["code"] == "0xC0E8"
    assert by_label["JvcPwr"]["bits"] == 16
    assert by_label["LgPwr"]["protocol"] == "LG"
    assert by_label["LgPwr"]["code"] == "0x400088"
    assert by_label["LgPwr"]["bits"] == 28
    assert by_label["DenonPwr"]["protocol"] == "DENON"
    assert by_label["DenonPwr"]["bits"] == 15
    assert by_label["SharpPwr"]["protocol"] == "SHARP"
    assert by_label["SharpPwr"]["bits"] == 15


def test_auto_keys_exhaustion_and_edge_cases(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    expected = {
        "Vol-": "-",
        "Mute": "m",
        "Up": ";",
        "Down": ".",
        "Left": ",",
        "Right": "/",
        "OK": "\n",
        "Play": " ",
        "Menu": "\b",
        "Home": "h",
        "Input": "i",
        "Ch+": "]",
        "Ch-": "[",
        "5": "5",
    }
    for name, key in expected.items():
        assert ir_to_json.preferred_auto_key(name) == key

    # Exhaust fallback pool
    all_used = set(ir_to_json.FALLBACK_KEYS) | {"p"}
    assert ir_to_json.assign_key("UnmappedBtn", all_used) == ""

    # Missing file warning in parse_ir_file & collect_ir_files
    assert ir_to_json.parse_ir_file(tmp_path / "does_not_exist.ir", "mauve", 32) is None
    assert ir_to_json.collect_ir_files([str(tmp_path / "missing.ir")]) == []

    # Invalid parsed command, bad raw frequency, non-numeric raw token, empty raw, unknown type
    edge_ir = tmp_path / "edge.ir"
    edge_ir.write_text(
        "\n".join(
            [
                "Filetype: IR signals file",
                "Version: 1",
                "name: BadRawFreq",
                "type: raw",
                "frequency: notanumber",
                "data: 9000 abc 500",
                "name: LowRawFreq",
                "type: raw",
                "frequency: 500",
                "data: 9000 4500",
                "name: EmptyRaw",
                "type: raw",
                "frequency: 38000",
                "data: 0 999999",
                "name: WeirdType",
                "type: mystery",
                "name: ParsedOk",
                "type: parsed",
                "protocol: NEC",
                "address: 04 00 00 00",
                "command: 08 00 00 00",
                "line_without_colon",
            ]
        ),
        encoding="utf-8",
    )
    dev = ir_to_json.parse_ir_file(edge_ir, "blue", 32)
    assert dev is not None
    by_label = {c["label"]: c for c in dev["commands"]}
    assert by_label["BadRawFreq"]["freq"] == 38000
    assert by_label["BadRawFreq"]["raw"] == [9000]
    assert by_label["LowRawFreq"]["freq"] == 38000
    assert "EmptyRaw" not in by_label
    assert "WeirdType" not in by_label

    # Exhaust keys inside parse_ir_file (> len(FALLBACK_KEYS))
    many_lines = ["Filetype: IR signals file", "Version: 1"]
    for i in range(70):
        many_lines.extend(
            [
                f"name: Btn{i}",
                "type: parsed",
                "protocol: NEC",
                "address: 04 00 00 00",
                f"command: {i:02X} 00 00 00",
            ]
        )
    many_ir = tmp_path / "many.ir"
    many_ir.write_text("\n".join(many_lines), encoding="utf-8")
    many_dev = ir_to_json.parse_ir_file(many_ir, "red", 100)
    assert many_dev is not None
    assert 0 < len(many_dev["commands"]) < 70

    # CLI stdout path
    monkeypatch.setattr(sys, "argv", ["ir_to_json.py", str(edge_ir)])
    assert ir_to_json.main() == 0
    stdout_text = capsys.readouterr().out
    parsed_out = json.loads(stdout_text)
    assert len(parsed_out["devices"]) == 1

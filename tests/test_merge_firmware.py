"""Unit tests for scripts/merge_firmware.py."""

from __future__ import annotations

import subprocess
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parents[1]
SCRIPT_PATH = REPO_ROOT / "scripts" / "merge_firmware.py"


class _FakeBoard:
    def __init__(self, data: dict[str, str]) -> None:
        self._data = data

    def get(self, key: str, default: str = "") -> str:
        return self._data.get(key, default)


class _FakePlatform:
    def __init__(self, esptool_dir: Path) -> None:
        self._esptool_dir = esptool_dir

    def get_package_dir(self, _name: str) -> str:
        return str(self._esptool_dir)


class _FakeEnv:
    def __init__(self, project_dir: Path, build_dir: Path, esptool_dir: Path) -> None:
        self.project_dir = project_dir
        self.build_dir = build_dir
        self.esptool_dir = esptool_dir
        self.appended: dict = {}
        self.post_actions: list = []
        self.values: dict = {
            "FLASH_EXTRA_IMAGES": [],
            "ESP32_APP_OFFSET": "0x10000",
        }
        self._board = _FakeBoard(
            {
                "build.flash_mode": "dio",
                "upload.flash_size": "8MB",
                "build.f_flash": "80000000L",
            }
        )

    def subst(self, expr: str) -> str:
        return (
            expr.replace("$PROJECT_DIR", str(self.project_dir))
            .replace("$BUILD_DIR", str(self.build_dir))
            .replace("${PROGNAME}", "firmware")
            .replace("$PYTHONEXE", "python3")
        )

    def Append(self, **kwargs) -> None:
        self.appended.update(kwargs)

    def StringifyMacro(self, val: str) -> str:
        return f'\\"{val}\\"'

    def AddPostAction(self, target: str, fn) -> None:
        self.post_actions.append((target, fn))

    def PioPlatform(self) -> _FakePlatform:
        return _FakePlatform(self.esptool_dir)

    def BoardConfig(self) -> _FakeBoard:
        return self._board

    def get(self, key: str, default=None):
        return self.values.get(key, default)


def _load_script(env: _FakeEnv) -> dict:
    ns: dict = {"Import": lambda _name: None, "env": env}
    code = compile(SCRIPT_PATH.read_text(encoding="utf-8"), str(SCRIPT_PATH), "exec")
    exec(code, ns)
    return ns


def test_read_fw_version_and_flash_freq_arg(tmp_path: Path) -> None:
    proj = tmp_path / "proj"
    proj.mkdir()
    (proj / "version.txt").write_text("1.2.3\n", encoding="utf-8")
    env = _FakeEnv(proj, tmp_path / "build", tmp_path / "esptool")
    ns = _load_script(env)

    assert ns["fw_version"] == "1.2.3"
    assert ns["read_fw_version"](str(proj)) == "1.2.3"

    (proj / "version.txt").write_text("   \n", encoding="utf-8")
    assert ns["read_fw_version"](str(proj)) == "0.1.0"
    assert ns["read_fw_version"](str(tmp_path / "missing")) == "0.1.0"

    assert ns["_flash_freq_arg"]("80000000L") == "80m"
    assert ns["_flash_freq_arg"]("40M") == "40m"
    assert ns["_flash_freq_arg"]("invalid") == "80m"


def test_merge_bin_happy_path_and_missing_esptool(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    proj = tmp_path / "proj"
    build = tmp_path / "build"
    esptool_dir = tmp_path / "esptool"
    proj.mkdir()
    build.mkdir()
    esptool_dir.mkdir()

    env = _FakeEnv(proj, build, esptool_dir)
    ns = _load_script(env)

    # Missing esptool.py raises FileNotFoundError
    with pytest.raises(FileNotFoundError):
        ns["merge_bin"](None, None, env)

    # Create fake esptool.py, one present extra image, one missing extra image, and app bin
    (esptool_dir / "esptool.py").write_text("", encoding="utf-8")
    boot_img = build / "bootloader.bin"
    boot_img.write_bytes(b"\x00" * 16)
    missing_img = build / "missing.bin"
    app_img = build / "firmware.bin"
    app_img.write_bytes(b"\x01" * 32)
    env.values["FLASH_EXTRA_IMAGES"] = [
        ("0x0000", str(boot_img)),
        ("0x8000", str(missing_img)),
    ]

    recorded: list[list[str]] = []

    def fake_run(cmd: list[str], check: bool = False) -> None:
        assert check is True
        recorded.append(cmd)
        out_idx = cmd.index("-o") + 1
        Path(cmd[out_idx]).write_bytes(b"\xFF" * 64)

    monkeypatch.setattr(subprocess, "run", fake_run)
    ns["merge_bin"](None, None, env)

    assert len(recorded) == 1
    cmd = recorded[0]
    assert "--chip" in cmd and "esp32s3" in cmd
    assert "0x0000" in cmd and str(boot_img) in cmd
    assert "0x8000" not in cmd
    assert "0x10000" in cmd and str(app_img) in cmd
    assert "Warning: skipping missing flash image" in capsys.readouterr().out
    assert (build / "cpa-remote-merged.bin").stat().st_size == 64

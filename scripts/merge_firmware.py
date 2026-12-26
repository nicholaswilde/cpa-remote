"""PlatformIO script to inject FW_VERSION and build a merged ESP32-S3 binary."""

import os
import subprocess

Import("env")  # noqa: F821


def read_fw_version(project_dir: str) -> str:
    """Read semantic version from version.txt, falling back to 0.1.0."""
    version_path = os.path.join(project_dir, "version.txt")
    try:
        with open(version_path, "r", encoding="utf-8") as fh:
            value = fh.read().strip()
            if value:
                return value
    except OSError:
        pass
    return "0.1.0"


fw_version = read_fw_version(env.subst("$PROJECT_DIR"))  # noqa: F821
env.Append(  # noqa: F821
    CPPDEFINES=[("FW_VERSION", env.StringifyMacro(fw_version))]  # noqa: F821
)
print(f"cpa-remote FW_VERSION={fw_version}")


def _flash_freq_arg(raw_freq: str) -> str:
    """Convert board build.f_flash (e.g. '80000000L') to esptool arg ('80m')."""
    cleaned = str(raw_freq).upper().rstrip("LUL").strip()
    try:
        hz = int(cleaned)
        mhz = hz // 1_000_000
        if mhz > 0:
            return f"{mhz}m"
    except ValueError:
        pass
    if cleaned.endswith("M"):
        return cleaned.lower()
    return "80m"


def merge_bin(source, target, env):  # noqa: ARG001
    """Merge bootloader, partitions, boot_app0, and app into one .bin at 0x0."""
    esptool_dir = env.PioPlatform().get_package_dir("tool-esptoolpy")
    esptool_py = os.path.join(esptool_dir, "esptool.py")
    if not os.path.isfile(esptool_py):
        raise FileNotFoundError(f"esptool.py not found at {esptool_py}")

    board = env.BoardConfig()
    flash_mode = board.get("build.flash_mode", "dio")
    flash_size = board.get("upload.flash_size", "8MB")
    flash_freq = _flash_freq_arg(board.get("build.f_flash", "80000000L"))

    image_args = []
    for offset, img_path in env.get("FLASH_EXTRA_IMAGES", []):
        resolved = env.subst(img_path)
        if os.path.isfile(resolved):
            image_args.extend([str(offset), resolved])
        else:
            print(f"Warning: skipping missing flash image {resolved}")

    app_offset = str(env.get("ESP32_APP_OFFSET", "0x10000"))
    app_bin = env.subst("$BUILD_DIR/${PROGNAME}.bin")
    image_args.extend([app_offset, app_bin])

    merged_path = os.path.join(env.subst("$BUILD_DIR"), "cpa-remote-merged.bin")
    cmd = [
        env.subst("$PYTHONEXE"),
        esptool_py,
        "--chip",
        "esp32s3",
        "merge_bin",
        "-o",
        merged_path,
        "--flash_mode",
        flash_mode,
        "--flash_freq",
        flash_freq,
        "--flash_size",
        flash_size,
        *image_args,
    ]
    print(f"Merging firmware -> {merged_path}")
    subprocess.run(cmd, check=True)
    size = os.path.getsize(merged_path)
    print(f"Created {merged_path} ({size:,} bytes)")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_bin)  # noqa: F821

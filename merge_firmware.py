"""PlatformIO post-build step for Velxio's ESP32-S3 flash image."""

from pathlib import Path
import subprocess

Import("env")  # Defined by PlatformIO/SCons.


def merge_firmware(target, source, env):
    platform = env.PioPlatform()
    tool = Path(platform.get_package_dir("tool-esptoolpy")) / "esptool.py"
    framework = Path(platform.get_package_dir("framework-arduinoespressif32"))
    app = Path(str(target[0])).resolve()
    result = Path(env.subst("$PROJECT_DIR")) / "InkAnime.merged.bin"
    parts = (
        ("0x0", app.with_name("bootloader.bin")),
        ("0x8000", app.with_name("partitions.bin")),
        ("0xe000", framework / "tools" / "partitions" / "boot_app0.bin"),
        ("0x10000", app),
    )
    cmd = [
        env.subst("$PYTHONEXE"), str(tool), "--chip", "esp32s3",
        "merge_bin", "-o", str(result), "--flash_mode", "dio", "--flash_size", "8MB",
    ]
    for offset, name in parts:
        cmd.extend((offset, str(name)))
    return subprocess.run(cmd, check=False).returncode


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_firmware)

# PlatformIO post-build step: combine bootloader, partition table, boot_app0
# and the app into one image that is flashed at offset 0x0. That single file
# can be flashed from a web browser (see README.md).
import os

Import("env")  # noqa: F821  (provided by PlatformIO)


def merge_bin(source, target, env):
    build = env.subst("$BUILD_DIR")
    framework = env.PioPlatform().get_package_dir("framework-arduinoespressif32")
    boot_app0 = os.path.join(framework, "tools", "partitions", "boot_app0.bin")
    out = os.path.join(build, "page-turner-xiao-esp32c3-merged.bin")
    cmd = " ".join([
        '"$PYTHONEXE"', '"$OBJCOPY"', "--chip", "esp32c3", "merge_bin",
        "-o", f'"{out}"',
        "--flash_mode", "dio", "--flash_size", "4MB",
        "0x0", f'"{os.path.join(build, "bootloader.bin")}"',
        "0x8000", f'"{os.path.join(build, "partitions.bin")}"',
        "0xe000", f'"{boot_app0}"',
        "0x10000", f'"{os.path.join(build, "firmware.bin")}"',
    ])
    env.Execute(env.subst(cmd))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_bin)  # noqa: F821

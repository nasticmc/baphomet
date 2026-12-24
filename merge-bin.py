#!/usr/bin/python3

# Adds PlatformIO post-processing to merge all the ESP flash images into a single image.

import os

Import("env", "projenv")

# Use the release filename's exact board variant, including display and memory suffixes.
projenv.Append(CPPDEFINES=[("SERENITY_BUILD", '\\"' + env["PIOENV"] + '\\"')])

board_config = env.BoardConfig()
firmware_bin = "${BUILD_DIR}/${PROGNAME}.bin"
merged_bin = os.environ.get("MERGED_BIN_PATH", "${BUILD_DIR}/${PROGNAME}-merged.bin")


def merge_bin_action(source, target, env):
    flash_images = [
        *env.Flatten(env.get("FLASH_EXTRA_IMAGES", [])),
        "$ESP32_APP_OFFSET",
        source[0].get_abspath(),
    ]
    merge_cmd = " ".join(
        [
            '"$PYTHONEXE"',
            '"$OBJCOPY"',
            "--chip",
            board_config.get("build.mcu", "esp32"),
            "merge_bin",
            "-o",
            merged_bin,
            "--flash_mode",
            board_config.get("build.flash_mode", "dio"),
            "--flash_freq",
            "${__get_board_f_flash(__env__)}",
            "--flash_size",
            board_config.get("upload.flash_size", "4MB"),
            *flash_images,
        ]
    )
    env.Execute(merge_cmd)


env.AddCustomTarget(
    name="mergebin",
    dependencies=firmware_bin,
    actions=merge_bin_action,
    title="Merge binary",
    description="Build combined image",
    always_build=True,
)
# Keep deployed partition tables. The compact profile omits only the optional
# time-of-flight ranging and gas sensors, retaining GPS and battery telemetry.
profile = os.getenv("SERENITY_PROFILE", env.GetProjectOption("custom_serenity_profile", "standard"))
if profile not in ("standard", "compact"):
    raise ValueError("SERENITY_PROFILE must be standard or compact")
if profile == "compact":
    projenv.ProcessUnFlags("-D ENV_INCLUDE_VL53L0X=1 -D ENV_INCLUDE_BME680=1")
    projenv.Append(CPPDEFINES=["SERENITY_COMPACT"])

# Select a pet catalogue without changing the board identifier or flash layout.
# These numeric values correspond to Animals.h. Only project sources use them.
pet_sets = ("max", "water", "air", "land", "dx")
pet_set = os.getenv("BAPHOMET_PETS", "max").lower()
if pet_set not in pet_sets:
    raise ValueError("BAPHOMET_PETS must be one of " + ", ".join(pet_sets))
if pet_set != "max":
    projenv.Append(CPPDEFINES=[("BAPHOMET_PET_SET", pet_sets.index(pet_set))])

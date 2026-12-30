#!/usr/bin/env python3
"""只同步已审阅的鱼缸通用源码。单机入口、通信、打包、资源和板级配置在本仓库独立维护。"""
import argparse
from pathlib import Path
import re

REPO_ROOT = Path(__file__).resolve().parents[1]

# 新文件须先人工审阅，再加入清单。禁止从上游递归复制目录。
SOURCES = (
    "apps/tank/bootloader_components/tank_hold/CMakeLists.txt",
    "apps/tank/main/display_check.h",
    "apps/tank/main/reef_scan.c",
    "apps/tank/main/reef_scan.h",
    "apps/tank/main/duo/aqd5_lz4.h",
    "apps/tank/main/duo/reef.h",
    "apps/tank/main/duo/reef_clips.h",
    "apps/tank/main/duo/reef_pet.h",
    "apps/tank/main/duo/reef_world.h",
    "apps/tank/main/duo/bgm_qoa.h",
    "components/aquarium/world.c",
    "components/aquarium_power/boot_hold.c",
    "components/aquarium_power/include/aquarium_power.h",
    "components/aquarium_power/key.h",
    "components/aquarium_power/power.c",
    "components/aquarium_power/test/key_test.c",
    "components/device/assets.c",
    "components/device/battery.h",
    "components/device/include/tank_settings.h",
    "tests/host/assets_test.c",
    "tests/host/duo_test.c",
)
BLOCKED = re.compile(
    r"bai[t]|bmi[-_ ]?\d{3}|饵|esp_now|radio_[rt]x|pour_|angle_sample|"
    r"-----BEGIN [^-]*PRIVATE KEY-----|/home/|/Users/|/data/workplace/|"
    r"\b(?:signing\.pem|access\.txt|public\.der)\b|\x00",
    re.IGNORECASE,
)
PRIVATE_IP = re.compile(r"(?<![\d.])(?:10\.\d{1,3}|172\.(?:1[6-9]|2\d|3[01])|192\.168)\."
                        r"\d{1,3}\.\d{1,3}(?![\d.])")


def plan(dev_root):
    src = dev_root.resolve() / "firmware"
    dst = REPO_ROOT / "firmware"
    if not (src / "apps/tank/main").is_dir() or src == dst:
        raise ValueError("请指定独立的鱼缸开发目录")
    changes = []
    for rel in SOURCES:
        source, target = src / rel, dst / rel
        if source.resolve() != source or target.resolve() != target:
            raise ValueError(f"同步路径不允许符号链接 {rel}")
        if not source.is_file():
            continue
        if not target.is_file() or target.stat().st_nlink != 1:
            raise ValueError(f"目标文件缺失或存在硬链接 {rel}")
        data = source.read_bytes()
        body = data.decode("utf-8")
        if BLOCKED.search(body) or any(ip != "192.168.4.1" for ip in PRIVATE_IP.findall(body)):
            raise ValueError(f"文件未通过单机与隐私检查 {rel}")
        if data != target.read_bytes():
            changes.append((target, data))
    return changes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dev-root", type=Path, default=REPO_ROOT.with_name("cyber-aquarium"))
    parser.add_argument("--dry-run", action="store_true", help="仅列出检查通过的变更")
    args = parser.parse_args()
    try:
        changes = plan(args.dev_root)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    for target, data in changes:
        print(target.relative_to(REPO_ROOT))
        if not args.dry_run:
            target.write_bytes(data)
    print(f"{'待同步' if args.dry_run else '已同步'} {len(changes)} 个鱼缸源码文件。")


if __name__ == "__main__":
    main()

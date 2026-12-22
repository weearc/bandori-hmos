#!/usr/bin/env python3
"""从你自己的游戏 APK 中提取构建所需的 guest 素材（不修改 APK，不上传任何内容）。

用法:
    python tools/prepare_from_apk.py --apk D:\\path\\to\\your.apk

产物:
    app/entry/src/main/resources/rawfile/sdkdex/base.apk   （APK 原样复制）
    app/entry/src/main/resources/rawfile/sdkdex/classes*.dex
    app/entry/libs/arm64-v8a/<游戏自带的 so>
    app/AppScope/resources/base/media/app_icon.png        （桌面图标）
    app/entry/src/main/resources/base/media/app_icon.png   （启动窗口图标）

默认从 APK 解析图标。两个输出路径均由 Git 忽略。
"""
import argparse
import pathlib
import shutil
import sys
import zipfile

import apk_icon

GAME_LIBS = [
    "libil2cpp.so",
    "libunity.so",
    "libmain.so",
    "libcri_ware_unity.so",
    "libcrypto_1_1.so",
    "libssl_1_1.so",
    "libblkv.so",
    "libcustom_rules.so",
]

# Both resources are merged into a single $media:app_icon during packaging.
ICON_TARGETS = [
    "app/AppScope/resources/base/media/app_icon.png",
    "app/entry/src/main/resources/base/media/app_icon.png",
]


def prepare_icons(repo: pathlib.Path, apk: pathlib.Path, placeholder: bool) -> None:
    if placeholder:
        data = (pathlib.Path(__file__).parent / "resources/placeholder.png").read_bytes()
        print("使用占位图标（--no-icon）")
    else:
        entry, width, height, data = apk_icon.read_icon(apk)
        print("APK 图标 %s (%dx%d)" % (entry, width, height))
    for rel in ICON_TARGETS:
        target = repo / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        print("  图标 -> %s" % rel)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--apk", type=pathlib.Path, required=True, help="你自己的游戏 APK 路径"
    )
    parser.add_argument(
        "--repo", type=pathlib.Path, default=None, help="仓库根目录（默认自动推断）"
    )
    parser.add_argument("--abi", default="arm64-v8a", help="目标 ABI，默认 arm64-v8a")
    icons = parser.add_mutually_exclusive_group()
    icons.add_argument(
        "--no-icon", action="store_true", help="改用仓库占位图标，覆盖上次生成的图标"
    )
    icons.add_argument(
        "--icon-only", action="store_true", help="仅从 APK 更新应用与启动窗口图标"
    )
    args = parser.parse_args()

    repo = args.repo or pathlib.Path(__file__).resolve().parent.parent
    apk = args.apk.resolve()
    if not apk.is_file():
        print("APK 不存在: %s" % apk, file=sys.stderr)
        return 2

    try:
        prepare_icons(repo, apk, args.no_icon)
    except (OSError, ValueError, zipfile.BadZipFile) as exc:
        print("图标准备失败: %s" % exc, file=sys.stderr)
        return 4
    if args.icon_only:
        return 0

    sdkdex = repo / "app/entry/src/main/resources/rawfile/sdkdex"
    libs = repo / "app/entry/libs" / args.abi
    sdkdex.mkdir(parents=True, exist_ok=True)
    libs.mkdir(parents=True, exist_ok=True)

    copied = []
    with zipfile.ZipFile(apk) as archive:
        names = archive.namelist()
        dexes = [n for n in names if n.startswith("classes") and n.endswith(".dex")]
        if not dexes:
            print("APK 内没有 classes*.dex，可能不是标准 APK", file=sys.stderr)
            return 3
        for name in sorted(dexes):
            target = sdkdex / pathlib.Path(name).name
            with archive.open(name) as src, open(target, "wb") as dst:
                shutil.copyfileobj(src, dst)
            copied.append((name, target))

        for lib in GAME_LIBS:
            member = "lib/%s/%s" % (args.abi, lib)
            if member not in names:
                print("警告: APK 内缺少 %s（若游戏不使用可忽略）" % member, file=sys.stderr)
                continue
            target = libs / lib
            with archive.open(member) as src, open(target, "wb") as dst:
                shutil.copyfileobj(src, dst)
            copied.append((member, target))

    shutil.copy2(apk, sdkdex / "base.apk")
    copied.append((str(apk), sdkdex / "base.apk"))

    print("已准备 %d 个文件（这些文件已被 .gitignore 排除，不要提交）:" % len(copied))
    for source, target in copied:
        print("  %s -> %s" % (source, target.relative_to(repo)))

    return 0


if __name__ == "__main__":
    raise SystemExit(main())

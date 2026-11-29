#!/usr/bin/env python3
"""Generate the LVGL bitmap fonts used by the round UI.

The panel is small and the device is read from across a desk, so every face is
a bold instance: Montserrat (variable) instanced at weight 650 for numbers and
Latin labels, Noto Sans SC instanced at weight 700 for Chinese text. Only the
characters the UI can show are baked in (GB2312 level 1 + punctuation).

Usage: python tools/gen_fonts.py
Output: firmware/main/assets/fonts/*.c
"""

from __future__ import annotations

import os
import subprocess
import sys

from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOLS = os.path.join(ROOT, "tools")
OUT = os.path.join(ROOT, "firmware", "main", "assets", "fonts")

LFC = os.path.join(TOOLS, "node_modules", "lv_font_conv", "lv_font_conv.js")
MONTSERRAT_VAR = os.path.join(TOOLS, "Montserrat.ttf")
NOTO_VAR = os.path.join(TOOLS, "NotoSansSC.ttf")
MONTSERRAT_BOLD = os.path.join(TOOLS, "Montserrat-Bold650.ttf")
NOTO_BOLD = os.path.join(TOOLS, "NotoSansSC-Bold700.ttf")

EXTRA_PUNCT = "°¥￥·—…±×÷%‰‘’“”「」『』《》（）【】、，。；：？！→↑↓←"
UI_TEXT = (
    "大肥鱼余额会话运行中等待回答空闲暂无异常错误已连接断开未连接网络配置"
    "扫描保存密码令牌主机端口协议屏幕亮度自动旋转陀螺仪重置重启状态正常"
    "今日消费最近天小时分秒星期月日周一二三四五六"
    "正在播放暂停音乐暂无歌词歌手温度体感湿度风速空气质优良好轻度污染"
    "最高最低日出日落东南西北设备热点地址设置保存成功失败"
    "个当前未播放空室温未配置配网扫码头像"
    "手机浏览器打开临时热点已开换一未联网立即切换忘记确定取消"
    "输入密码连接重试失败超时靠近路由请确认或错误号"
)


def instance_fonts() -> None:
    if not os.path.exists(MONTSERRAT_BOLD):
        font = TTFont(MONTSERRAT_VAR)
        instantiateVariableFont(font, {"wght": 650}, inplace=True)
        font.save(MONTSERRAT_BOLD)
        print("instanced Montserrat 650")
    if not os.path.exists(NOTO_BOLD):
        font = TTFont(NOTO_VAR)
        instantiateVariableFont(font, {"wght": 700}, inplace=True)
        font.save(NOTO_BOLD)
        print("instanced Noto Sans SC 700")


def gb2312() -> str:
    """Both levels: 6763 hanzi, which is every Chinese character in common use
    (level 1) plus the rarer half (level 2). The full CJK block would be 20992
    and does not fit next to the Latin faces in the 6 MB app partition."""
    chars = []
    for hi in range(0xB0, 0xF8):
        for lo in range(0xA1, 0xFF):
            try:
                ch = bytes([hi, lo]).decode("gb2312")
            except UnicodeDecodeError:
                continue
            chars.append(ch)
    return "".join(chars)


def block(first: int, last: int) -> str:
    return "".join(chr(cp) for cp in range(first, last + 1))


def run(args: list[str]) -> None:
    subprocess.run(args, check=True)


def main() -> int:
    if not os.path.exists(MONTSERRAT_VAR) or not os.path.exists(NOTO_VAR):
        print("missing fonts: tools/Montserrat.ttf / tools/NotoSansSC.ttf", file=sys.stderr)
        return 1
    instance_fonts()
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        if f.endswith(".c"):
            os.remove(os.path.join(OUT, f))

    latin_symbols = "".join(sorted(set(EXTRA_PUNCT + "·")))
    for size in (12, 16, 20, 28, 40, 56):
        run([
            "node", LFC,
            "--font", MONTSERRAT_BOLD,
            "--size", str(size),
            "--bpp", "4",
            "--format", "lvgl",
            "--lv-include", "lvgl.h",
            "-r", "32-126",
            "--symbols", latin_symbols,
            "-o", os.path.join(OUT, f"font_display_{size}.c"),
        ])

    # Song and city names come from the host, so the CJK faces carry kana and
    # the CJK/fullwidth punctuation too -- "信仰と存在" needs と even though it
    # is not a hanzi.
    hosted = (
        block(0x3000, 0x303F)    # CJK symbols and punctuation
        + block(0x3040, 0x30FF)  # hiragana and katakana
        + block(0x4E00, 0x9FFF)  # the whole CJK unified block
        + block(0xFF01, 0xFF60)  # fullwidth forms
        + block(0xFFE0, 0xFFE6)  # fullwidth signs
    )
    charset = ""
    for ch in hosted + gb2312() + EXTRA_PUNCT + UI_TEXT:
        if ch not in charset:
            charset += ch
    print(f"cjk charset: {len(charset)} characters")
    # One CJK face only: the whole block at 15 px would not fit beside the 13 px
    # face in the 6 MB app partition, and full coverage on one size beats two
    # sizes that both drop characters from host-supplied text (song titles).
    for size in (13,):
        run([
            "node", LFC,
            "--font", NOTO_BOLD,
            "--size", str(size),
            "--bpp", "4",
            "--format", "lvgl",
            "--lv-include", "lvgl.h",
            "-r", "32-126",
            "--symbols", charset,
            "-o", os.path.join(OUT, f"font_cjk_{size}.c"),
        ])

    # Strip the generator command line from the C headers: it embeds absolute
    # local paths and would leak the build machine's layout into the repo.
    for f in sorted(os.listdir(OUT)):
        if not f.endswith(".c"):
            continue
        path = os.path.join(OUT, f)
        with open(path, encoding="utf-8") as fh:
            lines = fh.readlines()
        kept = [ln for ln in lines if "Opts:" not in ln and "\\" not in ln]
        with open(path, "w", encoding="utf-8", newline="\n") as fh:
            fh.writelines(kept)

    total = 0
    for f in sorted(os.listdir(OUT)):
        if f.endswith(".c"):
            path = os.path.join(OUT, f)
            size = os.path.getsize(path)
            total += size
            print(f"  {f:22s} {size/1024:8.1f} KiB source")
    print(f"total {total/1024/1024:.2f} MiB source")
    return 0


if __name__ == "__main__":
    sys.exit(main())

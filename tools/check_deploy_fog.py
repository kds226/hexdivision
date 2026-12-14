#!/usr/bin/env python3
"""部署态迷雾视觉回归。

复现路径：--deployfogtest 进入单机部署，选中并放下重型反坦克；
对照路径：同样的部署加 --god（关闭迷雾）。
若部署幽灵单位把整张图点亮，远景区域亮度会接近甚至超过 --god；本脚本要求
迷雾态在远离基地的采样区明显暗于上帝视角。
"""
import subprocess
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT / "build" / "hdapp3d" / "release" / "hddivision3d.exe"
OUT = ROOT / "_work" / "fog_regression"
CAMERA = "1000,1000,200"

# 远离红方基地的采样区（避开右侧信息面板和底部战报）
REGIONS = {
    "right": (1000, 180, 1250, 330),
    "lowright": (1050, 520, 1250, 680),
    "topright": (1050, 140, 1260, 260),
}
MIN_DELTA = 8.0


def capture(tag, extra):
    OUT.mkdir(parents=True, exist_ok=True)
    png = OUT / f"{tag}.png"
    if png.exists():
        png.unlink()
    cmd = [str(EXE), *extra, "--camera", CAMERA, "--hud", str(png)]
    subprocess.run(cmd, cwd=str(ROOT), stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL, timeout=40, check=False)
    if not png.exists():
        raise SystemExit(f"截图失败：{' '.join(cmd)}")
    return png


def mean_luma(png, box):
    im = Image.open(png).convert("L").crop(box)
    vals = list(im.getdata())
    return sum(vals) / len(vals)


def main():
    if not EXE.is_file():
        raise SystemExit(f"找不到 exe：{EXE}")
    modes = [
        ("heavy-atgm", ["--deployfogtest"]),
        ("deployauto", ["--deployauto"]),
    ]
    failures = []
    for name, args in modes:
        fog = capture(f"{name}_fog", args)
        god = capture(f"{name}_god", [*args, "--god"])
        for region, box in REGIONS.items():
            f = mean_luma(fog, box)
            g = mean_luma(god, box)
            ok = f < g - MIN_DELTA
            print(f"{name:12s} {region:8s} fog={f:6.1f} god={g:6.1f} delta={g - f:6.1f} {'PASS' if ok else 'FAIL'}")
            if not ok:
                failures.append(f"{name}/{region}: fog={f:.1f} god={g:.1f}")
    if failures:
        print("FAIL: 部署态迷雾异常，疑似幽灵单位点亮全图：")
        for item in failures:
            print("  " + item)
        return 1
    print("PASS: 部署态迷雾正常（重型反坦克与示例部署的远景均明显暗于上帝视角）")
    return 0


if __name__ == "__main__":
    sys.exit(main())

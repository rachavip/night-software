# -*- coding: utf-8 -*-
"""ModelNamer 构建脚本（仓库版）

用法:
    python src/build.py <MinGW解压目录> [版本号]
例:
    python src/build.py E:/GreenSoft/mingw64 0.3

产物输出到 dist/ 目录。
资源(图标/背景视频/动画帧)全部来自 assets/，无本机绝对路径依赖。
"""
import glob, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))        # src/
ROOT = os.path.dirname(HERE)                              # ModelNamer/
ASSETS = os.path.join(ROOT, "assets")
FRAMES = os.path.join(ASSETS, "frames")
ICO_APP = os.path.join(ASSETS, "app.ico")
ICO_WIN = os.path.join(ASSETS, "window.ico")
BG_VIDEO = os.path.join(ASSETS, "bg.mp4")
DIST = os.path.join(ROOT, "dist")

FRAME_ID_BASE = 1001
VIDEO_RES_ID = 1000

TARGETS = {
    "0.1": ("-DLAYOUT=0 -DVER_TAG=L\"v0.1\"", "frames"),
    "0.2": ("-DLAYOUT=1 -DVER_TAG=L\"v0.2\"", "frames"),
    "0.3": ("-DLAYOUT=1 -DMFPLAY_VER=1 -DVER_TAG=L\"v0.3\"", "video"),
}

FFMPEG_CANDIDATES = [r"D:\Program Files (x86)\VideoGo 6\ffmpeg.exe", "ffmpeg"]


def find_gcc():
    if len(sys.argv) > 1:
        cand = os.path.join(sys.argv[1], "bin", "gcc.exe")
        if os.path.isfile(cand):
            return cand
    for pat in (os.path.join(ROOT, "toolchain", "**", "bin", "gcc.exe"),):
        hits = sorted(glob.glob(pat, recursive=True))
        if hits:
            return hits[0]
    print("找不到 gcc，用法: python src/build.py <MinGW解压目录>")
    sys.exit(1)


def probe_video_wh():
    """探测背景视频尺寸，失败用已知默认值"""
    import re
    for ff in FFMPEG_CANDIDATES:
        try:
            r = subprocess.run([ff, "-hide_banner", "-i", BG_VIDEO],
                               capture_output=True, text=True, errors="ignore", timeout=20)
            m = re.search(r"(\d{3,5})x(\d{3,5})", r.stderr)
            if m:
                return int(m.group(1)), int(m.group(2))
        except Exception:
            pass
    return 1470, 630


def make_rc(kind, path):
    lines = ['%d ICON "%s"' % (1, ICO_APP.replace("\\", "/")),
             '%d ICON "%s"' % (2, ICO_WIN.replace("\\", "/")),
             '%d RCDATA "%s"' % (1100, os.path.join(ASSETS, "gh-mark.png").replace("\\", "/"))]
    if kind == "video":
        lines.append('%d RCDATA "%s"' % (VIDEO_RES_ID, BG_VIDEO.replace("\\", "/")))
    elif kind == "frames":
        for f in sorted(os.listdir(FRAMES)):
            if f.lower().endswith(".jpg"):
                rid = FRAME_ID_BASE - 1 + int(f[1:4])   # f001 -> 1001
                lines.append('%d RCDATA "%s"' % (rid, os.path.join(FRAMES, f).replace("\\", "/")))
    with open(path, "w", encoding="ascii") as fh:
        fh.write("\n".join(lines) + "\n")


def build(ver, gcc):
    defs, kind = TARGETS[ver]
    toolbin = os.path.dirname(gcc)
    windres = os.path.join(toolbin, "windres.exe")
    os.makedirs(DIST, exist_ok=True)
    rc = os.path.join(HERE, "res_%s.rc" % ver)
    res_o = os.path.join(HERE, "res_%s.o" % ver)
    exe = os.path.join(DIST, "ModelNamer-%s.exe" % ver)
    tmp_exe = os.path.join(HERE, "out_%s.exe" % ver)     # ASCII 名，gcc 输出中文不乱码
    make_rc(kind, rc)
    extra = defs
    if kind == "video":
        vw, vh = probe_video_wh()
        print("video: %dx%d" % (vw, vh))
        extra += " -DVIDEO_W=%d -DVIDEO_H=%d" % (vw, vh)
    subprocess.run([windres, rc, "-O", "coff", "-o", res_o], check=True)
    subprocess.run([gcc, "-O2", "-s", "-municode", "-mwindows", *extra.split(),
                    os.path.join(HERE, "main.c"), os.path.join(HERE, "cJSON.c"), res_o,
                    "-o", tmp_exe,
                    "-lgdiplus", "-lcomdlg32", "-lole32", "-lgdi32", "-luser32", "-lkernel32",
                    "-lshell32", "-lmfuuid"],
                   check=True, cwd=toolbin)
    os.replace(tmp_exe, exe)          # 重命名走 Windows API，中文名不乱码
    print("%-20s %8.2f KB" % ("ModelNamer-" + ver, os.path.getsize(exe) / 1024))


if __name__ == "__main__":
    ver = sys.argv[2] if len(sys.argv) > 2 else "0.3"
    if ver not in TARGETS:
        print("可用版本:", " ".join(TARGETS))
        sys.exit(1)
    build(ver, find_gcc())
    print("done")

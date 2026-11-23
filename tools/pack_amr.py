#!/usr/bin/env python3
"""把构建产物打成标准第三方 .amr 安装包。

manifest 与 cert 的 schema 以**设备上可正常运行的第三方包实测**为准（D-10）：
    {"appName": "...", "version": "...", "appid": "800...", "icon": "app_icon.png",
     "quickjs": {"version": "20200705", "bigNum": false},
     "cert": {"<pkg 内路径>": {"size": N, "md5": "..."}, ...}}
其中 cert 覆盖除 manifest.json 与 icon 之外的全部文件（C-20）；实测样例见 8001791389478283.1_1_3-rv1106.amr。

打包顺序固定：manifest.json 第 1 条目、所有条目时间戳 1980-01-01（C-19，比宿主实测包更严格但宿主容忍）。
支持 --root / --out，便于 tools/tests 用临时目录做真隔离。

退出码：0 成功、2 缺产物、3 打包失败、5 参数错误。
"""
import argparse
import glob
import hashlib
import json
import os
import sys
import zipfile

DOS_1980 = (1980, 1, 1, 0, 0, 0)


def md5_of(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def pick_icon(root, out):
    for p in (os.path.join(out, "app_icon.png"), os.path.join(root, "app_icon.png")):
        if os.path.exists(p):
            return p
    return None


def collect_js_bundles(out):
    """app.js.bin 优先，其余 *.js.bin 按名排序（宿主真实包即多 bundle 布局）。"""
    files = [p for p in glob.glob(os.path.join(out, "*.js.bin")) if os.path.isfile(p)]
    files.sort(key=lambda p: (os.path.basename(p) != "app.js.bin", os.path.basename(p)))
    return files


def collect_libs(out):
    """libs/*.so 为主；兼容 T0.3 早期把 .so 直接放 out/ 根的情况。"""
    files = [p for p in glob.glob(os.path.join(out, "libs", "*.so")) if os.path.isfile(p)]
    if not files:
        files = [p for p in glob.glob(os.path.join(out, "*.so")) if os.path.isfile(p)]
    return sorted(files)


def zinfo(name):
    zi = zipfile.ZipInfo(name, date_time=DOS_1980)
    zi.compress_type = zipfile.ZIP_DEFLATED
    zi.external_attr = 0o644 << 16
    return zi


def main():
    ap = argparse.ArgumentParser(description="打包 bilipen_universal.amr")
    ap.add_argument("--root", default=os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))
    ap.add_argument("--out", default=None)
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    out = os.path.abspath(a.out) if a.out else os.path.join(root, "out")

    icon = pick_icon(root, out)
    js = collect_js_bundles(out)
    libs = collect_libs(out)
    if libs and not glob.glob(os.path.join(out, "libs", "*.so")):
        libs = libs  # 已在根目录，打包时归位到 libs/ 前缀

    missing = []
    if not icon:
        missing.append("app_icon.png")
    if not js:
        missing.append("app.js.bin")
    if not libs:
        missing.append("libs/libjsapi_bili_1001.so")
    if missing:
        print("缺少产物:", ", ".join(missing), file=sys.stderr)
        print("提示: 先跑 tools/build_so.sh（.so）与 tools/build_ui.ps1（app.js.bin）", file=sys.stderr)
        return 2

    tmpl = os.path.join(root, "manifest.template.json")
    if not os.path.exists(tmpl):
        print("缺少 manifest.template.json:", tmpl, file=sys.stderr)
        return 2
    with open(tmpl, encoding="utf-8") as f:
        manifest = json.load(f)

    icon_name = os.path.basename(icon)
    manifest.setdefault("icon", icon_name)
    icon_name = manifest["icon"]

    # 条目清单：(包内路径, 磁盘路径)，manifest.json 单独写
    # 注意：包内路径必须用 POSIX 分隔符，Windows 上 os.path.join 会产生反斜杠（D-11）。
    entries = [(icon_name, icon)]
    entries += [(os.path.basename(p), p) for p in js]
    entries += [("libs/" + os.path.basename(p), p) for p in libs]

    manifest["cert"] = {
        rel: {"size": os.path.getsize(path), "md5": md5_of(path)}
        for rel, path in entries
        if rel not in ("manifest.json", icon_name)
    }
    payload = json.dumps(manifest, ensure_ascii=False, separators=(",", ":")).encode("utf-8")

    amr = os.path.join(out, "bilipen_universal.amr")
    try:
        with zipfile.ZipFile(amr, "w") as z:
            z.writestr(zinfo("manifest.json"), payload)
            for rel, path in entries:
                with open(path, "rb") as f:
                    z.writestr(zinfo(rel), f.read())
    except OSError as e:
        print("打包失败:", e, file=sys.stderr)
        return 3

    print("PACK OK", amr, os.path.getsize(amr), "bytes", "（%d 条目）" % (len(entries) + 1))
    print("    manifest.json（cert 覆盖 %d 项，schema=appName+object cert）" % len(manifest["cert"]))
    for rel, path in entries:
        print("   ", rel, "<-", path)
    return 0


if __name__ == "__main__":
    sys.exit(main())

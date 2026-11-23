#!/usr/bin/env python3
"""两级防呆自检：--mode probe（每次构建）/ --mode release（发版）。

schema 以设备实测可运行的第三方包为准（D-10）：`appName` + `cert` 为对象
`{路径: {size, md5}}`，覆盖除 manifest.json 与 icon 外全部文件。

probe（T0 门禁）  ：ZIP 首条目、1980 时间戳、必需条目（app.js.bin / icon / libs/*.so）、
                    cert 双向全覆盖与 size/md5、appName 非空、appid 格式、quickjs 字段、路径穿越。
release（M4 门禁）：probe 全部 + .so 体积预算（C-18）+ expect_atoms.txt 全量命中。

退出码：0 通过、2 缺包、4 检查失败、5 参数错误。
"""
import argparse
import hashlib
import json
import os
import re
import sys
import zipfile

DOS_1980 = (1980, 1, 1, 0, 0, 0)
SO_REL = "libs/libjsapi_bili_1001.so"
SIZE_MIN, SIZE_MAX = 2 * 1024 * 1024, 4 * 1024 * 1024   # C-18 预算，仅 release 判定


def main():
    ap = argparse.ArgumentParser(description="校验 bilipen_universal.amr")
    ap.add_argument("amr", nargs="?")
    ap.add_argument("--root", default=os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))
    ap.add_argument("--mode", choices=["probe", "release"], default="probe")
    ap.add_argument("--atoms", default=None)
    a = ap.parse_args()
    amr = a.amr or os.path.join(a.root, "out", "bilipen_universal.amr")

    if not os.path.exists(amr):
        print("缺少安装包:", amr, file=sys.stderr)
        return 2

    fails = []

    def check(cond, msg):
        if not cond:
            fails.append(msg)

    with zipfile.ZipFile(amr) as z:
        names = z.namelist()
        check(names and names[0] == "manifest.json", "第 1 条目必须是 manifest.json（C-19）")
        check(all(i.date_time == DOS_1980 for i in z.infolist()), "所有条目时间戳必须为 1980-01-01（C-19）")

        used = [n for n in names if not n.endswith("/")]
        manifest = json.loads(z.read("manifest.json").decode("utf-8"))

        check(bool(str(manifest.get("appName", "")).strip()), "manifest.appName 不能为空（宿主按此显示应用名）")
        check(re.fullmatch(r"800\d{13}", str(manifest.get("appid", ""))) is not None,
              "appid 必须是 800 开头的 16 位十进制（C-20）")
        check(manifest.get("quickjs") == {"version": "20200705", "bigNum": False},
              "quickjs 必须为 {version:20200705, bigNum:false}（C-20）")

        icon = manifest.get("icon", "")
        check(icon in used, "manifest.icon 指向的文件不在包内: %r" % icon)
        check("app.js.bin" in used, "缺少条目: app.js.bin")
        libs = [n for n in used if n.startswith("libs/") and n.endswith(".so")]
        check(bool(libs), "缺少 jsapi 原生库（libs/*.so）")

        cert = manifest.get("cert", {})
        check(isinstance(cert, dict), "cert 必须是对象 {路径: {size, md5}}（D-10 宿主实测 schema）")
        if isinstance(cert, dict):
            expect = sorted(n for n in used if n not in ("manifest.json", icon))
            check(sorted(cert.keys()) == expect,
                  "cert 必须双向全覆盖除 manifest.json 与 icon 外全部文件（C-20）")
            for path in expect:
                data = z.read(path)
                c = cert.get(path, {}) or {}
                check(c.get("size") == len(data), "cert.size 不符: " + path)
                check(c.get("md5") == hashlib.md5(data).hexdigest(), "cert.md5 不符: " + path)

        check(all(not n.startswith("/") and ".." not in n.split("/") for n in names),
              "存在绝对路径或路径穿越条目")

        if a.mode == "release":
            if SO_REL in used:
                so_size = len(z.read(SO_REL))
                check(SIZE_MIN <= so_size <= SIZE_MAX,
                      "so 体积越界 %d（C-18 预算 %d~%d）" % (so_size, SIZE_MIN, SIZE_MAX))
            else:
                check(False, "缺少 %s（C-21 模块名一致）" % SO_REL)
            atom_file = a.atoms or os.path.join(a.root, "tools", "expect_atoms.txt")
            if os.path.exists(atom_file):
                wants = [l.strip() for l in open(atom_file, encoding="utf-8")
                         if l.strip() and not l.startswith("#")]
                js = z.read("app.js.bin")
                miss = [w for w in wants if w.encode() not in js]
                check(not miss, "app.js.bin 缺少 atom: %s" % miss)
            else:
                check(False, "release 模式缺少 atom 清单: " + atom_file)

    if fails:
        for f in fails:
            print("FAIL", f, file=sys.stderr)
        print("CHECK FAILED [%s] %d 项" % (a.mode, len(fails)), file=sys.stderr)
        return 4
    print("CHECK OK [%s] %s" % (a.mode, amr))
    return 0


if __name__ == "__main__":
    sys.exit(main())

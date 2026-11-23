"""tools/pack_amr.py 与 tools/check_pkg.py 的回归测试。

隔离要求（审计缺陷 2）：所有用例都用显式 --root/--out 指向 tmp_path，
绝不读写真实工程根，避免"测试通过但产物被污染"。
schema 对齐设备实测的第三方包（D-10）：appName + cert 对象。
"""
import json
import os
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)


def _seed(tmp, so_in_libs=True, icon_in_out=True):
    """在临时目录造一套最小产物。so_in_libs/icon_in_out 用于覆盖不同的产物落点。"""
    out = os.path.join(tmp, "out")
    os.makedirs(os.path.join(out, "libs"), exist_ok=True)
    open(os.path.join(out, "app.js.bin"), "wb").write(
        b"\x01" + b"probeDisplay lifecycle pull feedTouch handleBack pollAction notifySys")
    icon_path = os.path.join(out, "app_icon.png") if icon_in_out else os.path.join(tmp, "app_icon.png")
    open(icon_path, "wb").write(b"\x89PNG\r\n\x1a\n")
    so_rel = os.path.join("libs", "libjsapi_bili_1001.so") if so_in_libs else "libjsapi_bili_1001.so"
    open(os.path.join(out, so_rel), "wb").write(b"\x7fELF" + b"\x00" * 1024)
    json.dump({"appName": "t", "version": "1.0.0", "appid": "8000000000000020",
               "icon": "app_icon.png",
               "quickjs": {"version": "20200705", "bigNum": False}, "cert": {}},
              open(os.path.join(tmp, "manifest.template.json"), "w"))
    return out


def _pack(tmp, out):
    subprocess.run([sys.executable, os.path.join(TOOLS, "pack_amr.py"),
                    "--root", tmp, "--out", out], check=True)


def _check(tmp, amr, mode):
    return subprocess.run([sys.executable, os.path.join(TOOLS, "check_pkg.py"), amr,
                           "--root", tmp, "--mode", mode])


def test_pack_and_probe_check(tmp_path):
    tmp = str(tmp_path)
    out = _seed(tmp)
    _pack(tmp, out)
    amr = os.path.join(out, "bilipen_universal.amr")
    with zipfile.ZipFile(amr) as z:
        assert z.namelist()[0] == "manifest.json"
        assert z.namelist() == ["manifest.json", "app_icon.png", "app.js.bin",
                               "libs/libjsapi_bili_1001.so"]
        manifest = json.loads(z.read("manifest.json"))
    assert manifest["appName"] == "t"
    assert sorted(manifest["cert"]) == ["app.js.bin", "libs/libjsapi_bili_1001.so"]
    assert manifest["cert"]["app.js.bin"]["size"] > 0
    r = _check(tmp, amr, "probe")
    assert r.returncode == 0, "probe 模式必须通过"


def test_release_mode_rejects_small_so(tmp_path):
    tmp = str(tmp_path)
    out = _seed(tmp)
    _pack(tmp, out)
    amr = os.path.join(out, "bilipen_universal.amr")
    r = _check(tmp, amr, "release")
    assert r.returncode == 4, "空壳 .so 在 release 模式必须被体积预算判失败（C-18）"


def test_pack_resolves_canonical_build_layout(tmp_path):
    """真实构建布局（D-10）：.so 在 out/ 根、图标在工程根，打包时须自动归位到包内路径。"""
    tmp = str(tmp_path)
    out = _seed(tmp, so_in_libs=False, icon_in_out=False)
    _pack(tmp, out)
    amr = os.path.join(out, "bilipen_universal.amr")
    with zipfile.ZipFile(amr) as z:
        names = z.namelist()
        assert "libs/libjsapi_bili_1001.so" in names
        assert "app_icon.png" in names
    r = _check(tmp, amr, "probe")
    assert r.returncode == 0


def test_check_rejects_cert_mismatch(tmp_path):
    """cert 与文件内容不一致（模拟改过 .so 未重算 cert）必须判失败（C-20）。"""
    tmp = str(tmp_path)
    out = _seed(tmp)
    _pack(tmp, out)
    amr = os.path.join(out, "bilipen_universal.amr")
    # 重写包：篡改 app.js.bin 内容但保留旧 cert
    with zipfile.ZipFile(amr) as z:
        items = [(i, z.read(i.filename)) for i in z.infolist()]
    with zipfile.ZipFile(amr, "w") as z:
        for info, data in items:
            if info.filename == "app.js.bin":
                data = data + b" tampered"
            z.writestr(info, data)
    r = _check(tmp, amr, "probe")
    assert r.returncode == 4, "cert 与内容不符必须失败"

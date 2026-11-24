#!/usr/bin/env python3
"""校准帧逐像素核对（T1.2 / T1.7 复核工具）。

用途：对 `miniapp_cli capture` 得到的 PNG 做机器可判读的检查，避免"A 看起来是红的"这种主观结论。

检查项：
  1. 尺寸；
  2. 四边 1px 红框是否整条贴边（任何拉伸/裁切都会破坏其中一条）；
  3. 中心十字是否居中（±2px）；
  4. 两条对角线是否为直线（沿理想线取样命中率）。

只用标准库（与打包脚本同约束：禁第三方依赖）。

用法：
    python tools/check_edges.py evidence/<ts>/shot.png [--expect 640x172] [--quiet]
退出码：0 全通过；1 有失败项；2 参数/文件错误。
"""
import argparse
import struct
import sys
import zlib

RED = ("r",)  # 仅用于可读性提示


def load_png(path):
    """解码 8bit RGB/RGBA 非隔行 PNG（支持 filter 0-4）。返回 (w, h, px)。"""
    with open(path, "rb") as f:
        d = f.read()
    if d[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("不是 PNG: %s" % path)

    w, h = struct.unpack(">II", d[16:24])
    bitdepth, color = d[24], d[25]
    if d[28] != 0:
        raise ValueError("不支持隔行 PNG")
    if bitdepth != 8 or color not in (2, 6):
        raise ValueError("仅支持 8bit RGB/RGBA（当前 bitdepth=%d color=%d）" % (bitdepth, color))

    i, idat = 8, b""
    while i < len(d):
        ln = struct.unpack(">I", d[i:i+4])[0]
        typ = d[i+4:i+8]
        if typ == b"IDAT":
            idat += d[i+8:i+8+ln]
        i += 12 + ln
    raw = zlib.decompress(idat)

    ch = 4 if color == 6 else 3
    stride = w * ch
    rows, prev, pos = [], bytearray(stride), 0
    for _y in range(h):
        ftype = raw[pos]
        pos += 1
        line = bytearray(raw[pos:pos+stride])
        pos += stride
        if ftype == 1:
            for x in range(ch, stride):
                line[x] = (line[x] + line[x - ch]) & 0xFF
        elif ftype == 2:
            for x in range(stride):
                line[x] = (line[x] + prev[x]) & 0xFF
        elif ftype == 3:
            for x in range(stride):
                a = line[x - ch] if x >= ch else 0
                line[x] = (line[x] + ((a + prev[x]) >> 1)) & 0xFF
        elif ftype == 4:
            for x in range(stride):
                a = line[x - ch] if x >= ch else 0
                b = prev[x]
                c = prev[x - ch] if x >= ch else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[x] = (line[x] + pr) & 0xFF
        elif ftype != 0:
            raise ValueError("未知 filter 类型 %d" % ftype)
        rows.append(bytes(line))
        prev = line

    def px(x, y):
        r = rows[y][x * ch:(x + 1) * ch]
        return (r[0], r[1], r[2])

    return w, h, px


def is_red(p):
    return p[0] > 180 and p[1] < 90 and p[2] < 90


def main():
    ap = argparse.ArgumentParser(description="校准帧逐像素核对")
    ap.add_argument("png")
    ap.add_argument("--expect", default=None, help="期望尺寸，如 640x172")
    ap.add_argument("--quiet", action="store_true")
    ap.add_argument("--cross", action="store_true", help="额外定位绿色落点十字中心并打印")
    a = ap.parse_args()

    try:
        w, h, px = load_png(a.png)
    except Exception as e:  # noqa: BLE001 - 统一转成退出码 2
        print("ERROR", e, file=sys.stderr)
        return 2

    fails = []

    def check(cond, msg):
        if not cond:
            fails.append(msg)

    if a.expect:
        ew, eh = [int(v) for v in a.expect.lower().split("x")]
        check((w, h) == (ew, eh), "尺寸不符：%dx%d != %dx%d" % (w, h, ew, eh))

    edges = {
        "top": [px(x, 0) for x in range(w)],
        "bottom": [px(x, h - 1) for x in range(w)],
        "left": [px(0, y) for y in range(h)],
        "right": [px(w - 1, y) for y in range(h)],
    }
    for name, seq in edges.items():
        bad = sum(0 if is_red(p) else 1 for p in seq)
        check(bad == 0, "%s 边有 %d 个非红像素" % (name, bad))

    # 中心十字：中心行/列各取距中心 ±5 处应为亮色（白）
    cx, cy = w // 2, h // 2

    def marked(p):
        # "明显亮于背景"即可：原生帧的十字是白色(255,255,255)，JS 兜底帧是黄色(255,204,0)，
        # 背景是 #0D0E12（三通道和 45）。用三通道和判据兼容两种实现。
        return sum(p) > 240

    check(marked(px(cx - 5, cy)) or marked(px(cx + 5, cy)), "中心横线未命中")
    check(marked(px(cx, cy - 5)) or marked(px(cx, cy + 5)), "中心竖线未命中")

    # 对角线：沿理想线取样，允许 ±2px 抗锯齿偏移
    def greenish(p):
        return p[1] > 120 and p[0] < 140 and p[2] < 140

    # 对角线是 1px 无抗锯齿的"点状"线：只看是否出现长缺口（断线/折线才会出现），
    # 不用"每个采样点都必须命中"，否则会误判。
    for tag, sample_y in (
        ("主对角线", lambda x: round(x * (h - 1) / (w - 1))),
        ("副对角线", lambda x: round((w - 1 - x) * (h - 1) / (w - 1))),
    ):
        hit = total = 0
        gap = max_gap = 0
        for x in range(6, w - 6, 4):
            y0 = sample_y(x)
            total += 1
            if any(greenish(px(x, y)) for y in range(max(0, y0 - 2), min(h, y0 + 3))):
                hit += 1
                gap = 0
            else:
                gap += 1
                if gap > max_gap:
                    max_gap = gap
        check(hit > 0, "%s 完全未命中" % tag)
        check(max_gap <= 12, "%s 出现 %d 个连续采样缺口（疑断线/折线）" % (tag, max_gap))

    if not a.quiet:
        print("size %dx%d" % (w, h))
        for name, seq in edges.items():
            print("  %-7s %s" % (name, all(is_red(p) for p in seq)))
        print("  center  %s" % (px(cx, cy),))

    if a.cross:
        # 绿色落点十字：靠"长直臂"识别（对角线是斜的，不会产生 >=9px 的水平/垂直连续段）
        def gpx(x, y):
            p = px(x, y)
            return p[1] > 180 and p[0] < 120 and p[2] < 120

        hy = hx = None
        for y in range(h):
            x = 0
            while x < w:
                if gpx(x, y):
                    x0 = x
                    while x < w and gpx(x, y):
                        x += 1
                    if x - x0 >= 9 and hy is None:
                        hy, hseg = y, (x0, x - 1)
                else:
                    x += 1
        for x in range(w):
            y = 0
            while y < h:
                if gpx(x, y):
                    y0 = y
                    while y < h and gpx(x, y):
                        y += 1
                    if y - y0 >= 9 and hx is None:
                        hx, vseg = x, (y0, y - 1)
                else:
                    y += 1
        if hy is None or hx is None:
            print("CROSS NONE（画面上没有落点十字）")
        else:
            print("CROSS (%d,%d)" % ((hseg[0] + hseg[1]) // 2, (vseg[0] + vseg[1]) // 2))

    if fails:
        for f in fails:
            print("FAIL", f, file=sys.stderr)
        return 1
    print("EDGE CHECK PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""刷新离线装配页的内嵌数据。使用仓库内的板图快照、物料表和模型，不依赖开发目录。"""
import argparse
import base64
import csv
import gzip
import hashlib
import io
import json
from pathlib import Path
import re
import struct
import sys
import tempfile
from zipfile import ZipFile, ZipInfo

HW = Path(__file__).resolve().parents[1] / "hardware"
PAGE = HW / "visuals/index.html"
CAD = HW / "enclosure-v3"
BOARD = HW / "pcb/kicad/tank.kicad_pcb"
GERBER = HW / "pcb/gerber/tank-R1.0-2L-Gerber.zip"
PRINT = {
    "base": "base_82x93",
    "tray": "tray_75p3x80p5",
    "guide": "tank_power_guide_B3",
    "rod": "tank_power_plunger",
    "walltest": "01_M2_wall",
    "hooktest": "02_M2_lid_tab",
    "captest": "345_cap_fit_test",
    **{f"lid{n}": f"lid_{n}_M2_V3" for n in (50, 60, 70)},
}


def packed(data):
    # Python 3.11/3.12 的 gzip.compress(mtime=0) 会写入平台相关的 OS 字节。
    # GzipFile 固定写入 0xff，保留 --check 对完整压缩数据的逐字节比较。
    buf = io.BytesIO()
    with gzip.GzipFile(fileobj=buf, mode="wb", compresslevel=9, mtime=0) as stream:
        stream.write(data)
    return base64.b64encode(buf.getvalue()).decode()


def compact_stl(data):
    """Intern each 12-byte vector without rounding. Normals and vertices share one table."""
    count = struct.unpack_from("<I", data, 80)[0]
    if len(data) != 84 + 50 * count:
        raise ValueError("Invalid binary STL")
    table, indices = {}, bytearray()
    for *vectors, attr in struct.iter_unpack("<12s12s12s12sH", data[84:]):
        if attr:
            raise ValueError("STL with per-triangle attributes is unsupported")
        indices += struct.pack("<4H", *(table.setdefault(v, len(table)) for v in vectors))
    return data[:84] + b"".join(table) + indices


def hardware_models():
    """Build auxiliary geometry only. Printable meshes are loaded directly from their STLs."""
    import cadquery as cq
    sys.path.insert(0, str(CAD / "cad"))
    import lock_v3 as v

    def read(name):
        return cq.importers.importStep(str(CAD / "step" / (PRINT[name] + ".step"))).val()

    pieces = dict(pcb=v.pcb_envelope("tank"), lcd=v.block(74.76, 76.64, 2.25, z=v.screen_back),
                  cap=v.rubber_345("tank"), usb=v.usb_assembly("tank")["usb_sleeve"],
                  cell=v.block(34, 50, 5.2, z=v.tank_pack_z), speaker=v.speaker(),
                  upper=cq.Compound.makeCompound([v.cyl(2.88, 11, x, y, v.board_top) for x, y in v.frame_posts]),
                  lower=cq.Compound.makeCompound(v.lower_posts()))
    for n in (50, 60, 70):
        pieces[f"pad{n}"] = cq.Compound.makeCompound([
            v.block(5, 5, .8, dx*(n/2-2.5), v.optical_y+dy*(n/2-2.5), v.lid_top)
            for dx in (-1, 1) for dy in (-1, 1)])
    for i, anchor in enumerate(v.anchors):
        screw, nut = v.hardware(anchor)
        pieces[f"screw{i}"], pieces[f"nut{i}"] = screw, nut
    cut = v.block(12, 16, 26, 29, 38, 12)
    for name, part in (("cutb", read("walltest")), ("cutl", read("hooktest")), ("cuts", screw), ("cutn", nut)):
        pieces[name] = part.intersect(cut)

    # Use the mounted B3 STEP for the cutaway. The print STL sits large opening down.
    x, y, z, tip, _ = v.key_data("tank")
    half = v.block(11, 25, 20, x-5.5, y+7, z-10)
    switch = v.block(4.5, 2.56, 3.3, x, y+tip+.84+1.28, v.board_top).fuse(v.shaft("tank", 1, tip, tip+.84))
    pieces.update(keywall=read("base").intersect(half), keyguide=read("guide").intersect(half),
                  keyrod=v.power_parts("tank")["tank_power_plunger"].intersect(half),
                  keycap=pieces["cap"].intersect(half), switch=switch)
    result = {}
    with tempfile.TemporaryDirectory() as tmp:
        for key, part in pieces.items():
            path = Path(tmp) / f"{key}.stl"
            cq.exporters.export(part, str(path), tolerance=.03, angularTolerance=.18)
            result[key] = packed(compact_stl(path.read_bytes()))
    return result


def plot_snapshot(folder):
    """Store just one isolated KiCad plot per side. Copper mode reuses the same paths."""
    layers = {}
    for face in "FB":
        svg = (folder / f"tank-{face}-0.svg").read_text(encoding="utf-8")
        if 'viewBox="30 30 70 79.4"' not in svg or re.search(
            r"<(?!/?(?:g|svg|path|text|desc|polygon|circle)\b)|\bon\w+\s*=|href\s*=|url\s*\(", svg, re.I
        ):
            raise ValueError("Unexpected SVG layout")
        layers[face] = packed(svg.encode())
    return dict(sha=hashlib.sha256(BOARD.read_bytes()).hexdigest(), layers=layers)


def catalog():
    board = json.loads((CAD / "cad/boards.js").read_text().split("=", 1)[1].strip().rstrip(";"))["tank"]
    refs = {p["ref"]: p for p in board["parts"]}
    with (HW / "bom/tank-pcb-bom-detailed.csv").open(encoding="utf-8-sig") as f:
        rows = list(csv.reader(f))[1:]
    for code, qty, ids, title, model, spec, package, _, note in rows:
        if len(ids.split(",")) != int(qty):
            raise ValueError(ids)
        for ref in ids.split(","):
            if "code" in refs[ref]:
                raise ValueError(ref)
            refs[ref].update(code=code, title=title, model=model, spec=spec, pkg=package, note=note)
    if any("code" not in p and not p["ref"].startswith(("H", "TP")) for p in board["parts"]):
        raise ValueError("PCB / BOM mismatch")
    # X2 flashes share the KiCad drawing origin (30, 30 mm). Back-view mirroring happens in the viewer.
    with ZipFile(GERBER) as gerber:
        for face, name in (("F", "tank-F_Cu.gtl"), ("B", "tank-B_Cu.gbl")):
            pad = None
            for line in gerber.read(name).decode().splitlines():
                if line.startswith("%TO.P,"):
                    pad = line[6:-2].split(",")[:2]
                elif line == "%TD*%":
                    pad = None
                elif pad and (xy := re.fullmatch(r"X(-?\d+)Y(-?\d+)D03\*", line)):
                    ref, pin = pad
                    if ref in refs and refs[ref]["layer"] == face:
                        point = [round(int(xy[1])/1e6-30, 4), round(-int(xy[2])/1e6-30, 4)]
                        if ref in ("J2", "J4") and pin.isdigit():
                            if point != refs[ref]["padXY"][int(pin)-1]:
                                raise ValueError(f"Gerber / CAD mismatch {ref}.{pin}")
                        elif pin == "1" and (ref[0] in "UDQ" or ref in ("J5", "J6")):
                            refs[ref]["pinOne"] = point
    return board


def zip_layout(files):
    # Keep only ZIP headers and directory records. JS inserts the shared, original file bytes.
    buf = io.BytesIO()
    layout = []
    with ZipFile(buf, "w") as z:
        for name, (key, data) in files.items():
            start = buf.tell()
            z.writestr(ZipInfo(name), data)
            header = buf.getvalue()[start:buf.tell()-len(data)]
            layout.append([base64.b64encode(header).decode(), key])
        end = buf.tell()
    layout.append([base64.b64encode(buf.getvalue()[end:]).decode(), None])
    return layout


def assets():
    files, blobs, kits = {}, {}, {}

    def add(key, data, stl=False):
        files[key] = (key, data)
        blobs[key] = packed(compact_stl(data) if stl else data)

    for key, name in PRINT.items():
        add(key, (CAD / "stl" / (name + ".stl")).read_bytes(), True)
        if (CAD / "step" / (name + ".step")).exists():
            add(key + "Step", (CAD / "step" / (name + ".step")).read_bytes())
    for key, source in (("bom", "bom/tank-lcsc-oneclick.csv"), ("detail", "bom/tank-pcb-bom-detailed.csv"),
                        ("extra", "bom/tank-offboard-and-screws.csv"), ("pins", "pcb/kicad/D395-J4.csv")):
        add(key, (HW / source).read_bytes())
    add("gerber", GERBER.read_bytes())
    add("license", (HW.parent / "LICENSE").read_bytes())
    add("fixChart", (HW / "visuals/fixing-points.webp").read_bytes())
    add("guideText", """赛博鱼缸 · 外壳打印与装配
按棱镜实际边长选择上盖，单位 mm，100% 打印。STL 为打印方向，STEP 为装配坐标。
先用试片检查锁点。上盖使用 4 套 M2×6 沉头机螺丝和 M2 六角螺母。禁止使用自攻或加长螺钉。
屏托挡住后排槽口，先在空底壳装螺母。对边 4、厚 1.6，尖角朝下、孔朝侧壁，从顶面内侧窄槽放到 V 形底。
翻转前用 M2×6 从外侧各带上 1–2 圈防掉。合盖前开口朝上退出临时螺丝，盖舌落入外侧宽槽，再从外侧对角轻锁。

固定材料与顺序（参见随包的《固定位置图.webp》）
断开 USB 和电池，把电池移出点胶区域。先试装，502 完全固化、热熔胶冷却定形后再装回。
1. 电池用 26×10 mm 背胶魔术贴 2 组。以电芯预定中心为基准，前后各约 13 mm 贴一组，长边平行 USB-C 所在前壁。底壳内底面和电芯背面分别贴配对的勾面、毛面，避开 SW2 复位孔、螺丝孔和线束。先试合，再取出电池。
2. 电源键用 B3 直管导套。无字大口朝下贴床、直管与凸字朝上，建议层高 0.10 mm。清理挡肩腔内的支撑和拉丝。
345 硅胶帽从外侧卡入。顶杆平头朝帽、细端朝 SW1。导套无字大口朝前壁，凸字和直管朝主板。
断电试装，确认 SW1 无预压、轻按触发、松手复位。取出板组，保持通风，仅在导套外缘与圆台的侧缝点 2–3 处微量凝胶型 502。避开贴合端面、顶杆、导孔和胶帽。固化后复测回弹。
3. 上铜柱 M3×11+6，下铜柱 M3×16，托盘与底壳各用 4 颗 M3×8 沉头螺丝。托盘左右非显示边缘各放两条约 1.2×12×0.4 mm 绝缘定位软条。
4. D395 先在壳外居中试装。排线经托盘前侧 49 mm 开口折回主板背面，金手指朝 PCB，屏 1 接座 40。锁紧 J4，确认排线无拉力、无死折。
屏幕用热熔胶棒和配套热熔胶枪固定，建议用低温型。保持断电，沿屏幕左右两侧边缘与托盘交界处少量分点施胶。枪嘴不要碰屏幕，避开显示面、背光、排线出口、J4 和螺丝孔。冷却后确认屏幕平整、不滑动、胶点不顶盖。
5. 贴合两组魔术贴，让 NTC 紧贴电芯。J5 接扬声器，J6 接温感，J2 电池 1 负 2 正，最后接入，插板前务必实测。托住屏托，将总成向后错开 3 mm 放入，再向 USB-C 平移归位。
空壳先用等重替代物检查承重。四角使用 5×5×0.8 等厚防滑垫。最后放玻璃，开盖或搬运前先取下。
""".encode("utf-8-sig"))
    instructions = {
        "LICENSE": files["license"],
        "装配说明.txt": files["guideText"],
        "板外配件与五金.csv": files["extra"],
        "固定位置图.webp": files["fixChart"],
    }
    for n in (50, 60, 70):
        kit = instructions.copy()
        for key in ("base", "tray", f"lid{n}", "guide", "rod"):
            name = PRINT[key].removesuffix("_V3")
            kit["STL/" + name + ".stl"] = files[key]
            if key + "Step" in files:
                kit["STEP/" + name + ".step"] = files[key + "Step"]
        kits[str(n)] = zip_layout(kit)
    trial = {PRINT[k] + ".stl": files[k] for k in ("walltest", "hooktest", "captest", "guide", "rod")}
    kits["trial"] = zip_layout({**instructions, **trial})
    return dict(files=blobs, kits=kits, board=catalog())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--plots", type=Path, help="刷新正反面 SVG 快照，目录需含 tank-F-0.svg、tank-B-0.svg")
    parser.add_argument("--cad", action="store_true", help="用 CadQuery 重新生成五金和剖面")
    parser.add_argument("--check", action="store_true", help="只检查页面数据是否与当前源文件一致")
    args = parser.parse_args()
    page = PAGE.read_text(encoding="utf-8")
    marker = '<script type="application/json" id="data">'
    before, after = page.split(marker)
    old, after = after.split("</script>", 1)
    previous = json.loads(old)
    plots = plot_snapshot(args.plots) if args.plots else previous["plots"]
    if plots["sha"] != hashlib.sha256(BOARD.read_bytes()).hexdigest():
        raise SystemExit("PCB 已变动，请先用 --plots 更新板图")
    data = dict(plots=plots, models=hardware_models() if args.cad else previous["models"], **assets())
    if args.check:
        if data != previous:
            raise SystemExit("硬件页面数据待刷新")
        print("PASS hardware view matches source files")
        return
    body = json.dumps(data, ensure_ascii=False, separators=(",", ":")).replace("<", r"\u003c")
    PAGE.write_text(before + marker + body + "</script>" + after, encoding="utf-8")
    print(PAGE, PAGE.stat().st_size)


if __name__ == "__main__":
    main()

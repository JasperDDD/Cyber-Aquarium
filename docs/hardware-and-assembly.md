# 鱼缸主板、外壳与整机装配指南

用新版 Chrome、Edge、Firefox 或 Safari 打开 [赛博鱼缸硬件装配页](../hardware/visuals/index.html)。这是单个离线 HTML，模型、板图和下载包都在文件里。保存到本地后双击打开即可。

- **3D 装配**。选棱镜尺寸，切到 [分层拆装](../hardware/visuals/index.html#70-open) 拖动进度条。点选电池、屏幕、扬声器或 [电源键剖面](../hardware/visuals/index.html#key) 的零件，可直接定位主板接口。
- **固定位置**。在 3D 视图下方点「固定位置」，切换 [电池魔术贴](../hardware/visuals/index.html#fix-battery)、[导套 502 胶点](../hardware/visuals/index.html#fix-guide) 和 [屏幕热熔胶](../hardware/visuals/index.html#fix-screen)。高亮表示固定区域，红色标记表示需要避开的部位。
- **PCB 焊接**。切换正反面、位号和铜层，搜索位号、规格或立创 C 编号。黄色圆点表示所选器件的 1 脚。[J2 极性](../hardware/visuals/index.html#pcb-J2) 和 [J4 针序](../hardware/visuals/index.html#pcb-J4) 有专门标注。焊接进度只统计 68 个装配件，另有 4 个安装孔、4 个测试点。进度保存在本机浏览器，移动页面文件或更换浏览器后可能读不到原记录。
- **下载**。装配页提供 50、60、70 mm 三种外壳包及锁点、按键试片。每种外壳包均含 [B3 直管导套](../hardware/visuals/index.html#b3)、顶杆、所选上盖、底座和托盘。板图页可下载 Gerber、BOM 和位号明细，展开 J4 的引脚表可下载 40 针对照表。

---

## 一、PCB 打样与 SMT 贴片

### 1. 制板参数（嘉立创 / 常规 PCB 厂通用）
- **Gerber 文件**：[hardware/pcb/gerber/tank-R1.0-2L-Gerber.zip](../hardware/pcb/gerber/tank-R1.0-2L-Gerber.zip)
- **可编辑源文件**：
  - KiCad 10：[hardware/pcb/kicad/tank.kicad_pro](../hardware/pcb/kicad/tank.kicad_pro)
  - 嘉立创 EDA 专业版：[hardware/pcb/jlceda/tank-R1.0.epro2](../hardware/pcb/jlceda/tank-R1.0.epro2)
- **板材与层数**：FR-4 **双面板（2 Layers）**
- **板厚**：**`1.6 mm`**（与底座铜柱及侧边电源按键高度匹配）
- **阻焊颜色**：推荐**哑光黑**（减少机身内部向 45° 分光棱镜底部的杂散反光）

### 2. 元器件采购清单（纯鱼缸单机 BOM）
- **立创商城 / SMT 一键导入 BOM**：[hardware/bom/tank-lcsc-oneclick.csv](../hardware/bom/tank-lcsc-oneclick.csv)（共 40 种立创 `C` 编号、单板 68 颗器件）。
- **主板器件位号明细**：[hardware/bom/tank-pcb-bom-detailed.csv](../hardware/bom/tank-pcb-bom-detailed.csv)。
- **板外配件与五金紧固件清单**：[hardware/bom/tank-offboard-and-screws.csv](../hardware/bom/tank-offboard-and-screws.csv)，核心外设包括：
  1. **显示屏**：`D395N930UV0`（3.95 寸 `480×480` RGB 接口 IPS 方屏，40P 0.5mm 下接 FPC，引脚核对见 [j4-d395-40p-pinout.webp](../hardware/visuals/j4-d395-40p-pinout.webp) 及校验脚本 [verify_d395.py](../hardware/pcb/kicad/verify_d395.py)）；
  2. **光学分光棱镜**：`50×50×50 mm`、`60×60×60 mm` 或 `70×70×70 mm` K9 光学玻璃 **45° 半透半反立方合色/分光棱镜（50R/50T）**，按所选尺寸打印对应上盖；
  3. **锂电池**：`523450` 单节 3.7V 聚合物锂电池（约 1000 mAh，带保护板与 `PH2.0-2P` 插头）；
  4. **扬声器**：`8Ω 1W` 微型腔体喇叭（接 `J5`，1 脚 SPK+、2 脚 SPK−，桥接输出的两端均不可接地），支持完整 BGM 配乐随机播放；
  5. **温度探头**：`10 kΩ @25 °C，B=3435 K / 103AT-2` 薄膜 NTC 热敏电阻（每台 1 支，贴紧电芯表面，接 `J6` 的 2.54 mm 排针，1 脚 BAT_NTC、2 脚 GND。温感悬空会阻止充电）。

---

## 二、上电前必检：J2 锂电池极性核对（极其重要！）

**先拔 USB，保持电池插头与主板分开。** PH2.0 两针插头存在相反线序，外形相同且能插入不代表极性正确。以 BAT2+ 版主板丝印和实测结果为准。

![电池插头与主板底面焊盘的不同观察方向](../hardware/visuals/j2-battery-polarity-check.webp)

1. 对照图中方向确认 J2 的 **1 脚 GND（负极）与 2 脚 VBAT（正极）**。从主板底面看、USB-C 朝下时，左侧为 2 脚，右侧为 1 脚。
2. 用独立匹配插座或绝缘转接线连接电池。万用表选直流电压档，黑表笔接 1 脚，红表笔接 2 脚。两脚不能短接。
3. 只有读数为正且符合电芯规格才可接入。若为负值、接近零或无法确认脚号，停止装配，联系供货方核对或更换线组。避免用金属工具同时接触电池端子。

---

## 三、3D 打印外壳（四点 M2 螺丝锁盖与 B3 直管导套）

所有模型位于 [hardware/enclosure-v3/stl/](../hardware/enclosure-v3/stl/)（可编辑 STEP 位于 [hardware/enclosure-v3/step/](../hardware/enclosure-v3/step/)）。下载包使用简化件名，和下表中的文件内容一致。底座、托盘和上盖可用哑光黑 PLA / PETG，层高 0.16 或 0.20 mm。**B3 无字大口朝下贴床，直管和凸字朝上**，建议层高 0.10 mm。按切片预览给大孔内台阶加局部可拆支撑，勿堵住细长导孔。

| 打印件文件 | 数量 | 说明 |
| :--- | :---: | :--- |
| [base_82x93.stl](../hardware/enclosure-v3/stl/base_82x93.stl) | 1 | 通用主底座（`82×93 mm`，含按键护圈最大深度 94.8 mm，带四处顶装 M2 螺母槽与出音孔） |
| [tray_75p3x80p5.stl](../hardware/enclosure-v3/stl/tray_75p3x80p5.stl) | 1 | D395 屏幕承托中框托盘 |
| [50 mm 上盖](../hardware/enclosure-v3/stl/lid_50_M2_V3.stl) / [60 mm 上盖](../hardware/enclosure-v3/stl/lid_60_M2_V3.stl) / [70 mm 上盖](../hardware/enclosure-v3/stl/lid_70_M2_V3.stl) | 3 选 1 | 按你的棱镜边长（`50` / `60` / `70 mm`）选择对应一个上盖打印（对比图见 [prism-sizes.webp](../hardware/visuals/prism-sizes.webp)） |
| [B3 直管导套 STL](../hardware/enclosure-v3/stl/tank_power_guide_B3.stl) | 1 | 外径 12.10 mm，长 7.70 mm，导孔 Ø3.60 mm，挡肩腔 Ø9.00 mm、深 1.50 mm。见 [安装图](../hardware/visuals/power-guide.webp) |
| [顶杆 STL](../hardware/enclosure-v3/stl/tank_power_plunger.stl) | 1 | 侧边电源键顶杆（配合 `345` 硅胶按键帽手感更佳，可先打 [按键帽试片](../hardware/enclosure-v3/stl/345_cap_fit_test.stl) 试装公差） |

---

## 四、断电试装与接线

先按 100% 打印 [锁座试片](../hardware/enclosure-v3/stl/01_M2_wall.stl) 和 [盖舌试片](../hardware/enclosure-v3/stl/02_M2_lid_tab.stl) 各一个，用实际五金试配。已打印的 V3 盖舌、三种上盖和托盘可沿用。由旧侧装版改为顶装时，只需重打底座和锁座试片。

![M2 螺母从锁座顶面装入、盖舌落座和横向锁紧](../hardware/visuals/m2-lock-joint.webp)

在 [锁点试片演示](../hardware/visuals/index.html#70-trial) 中拖动滑杆查看装法。螺母槽在靠壳内的窄口，顶口 5.28 × 2.40 mm，直槽 4.28 × 1.90 mm。用镊子把标准 M2 六角螺母（对边 4 mm、厚 1.6 mm）立起来，尖角朝下、螺纹孔朝向侧壁孔，顺槽放到 V 形底。清掉拉丝，确认螺丝能用手起牙、螺母不跟转、锁紧后盖舌不能拔出。遇阻先退回检查孔位。

空壳用平整替代物逐步加载到玻璃实称重量，确认四角承重平稳，撤载后无变形。70 mm 实心玻璃可能重约 0.86 kg，禁止用屏幕直接承重。

### 固定材料与位置

![底壳魔术贴位置、B3 导套外侧 502 胶点和 D395 屏幕两侧热熔胶点](../hardware/visuals/fixing-points.webp)

三种尺寸的外壳包及试片包都附有 `固定位置图.webp`、`板外配件与五金.csv` 和 `装配说明.txt`。图中的热熔胶点用于标明侧缝位置，数量按实际试装确定。

| 部位 | 材料与用量 | 固定位置 | 需避开的部位 |
| --- | --- | --- | --- |
| [523450 电池](../hardware/visuals/index.html#fix-battery) | 26 × 10 mm 背胶魔术贴 2 组 | 底壳内底面与电芯背面之间，前后各一组 | SW2 复位孔、螺丝孔、线束 |
| [B3 直管导套](../hardware/visuals/index.html#fix-guide) | 凝胶型 502，微量点 2–3 处 | 导套外缘与壳内圆台的外侧接缝 | 贴合端面、顶杆、导孔和胶帽 |
| [D395 屏幕](../hardware/visuals/index.html#fix-screen) | 热熔胶棒、配套热熔胶枪 | 屏幕左右两侧边缘与托盘交界处，少量分点固定 | 显示面、背光、排线出口、J4 锁扣及螺丝孔 |

**点胶前拔掉 USB、断开并移开电池。** 先试装再固定。建议选用适合打印件和屏幕边框材料的低温热熔胶，在边角料上试胶。使用 502 时保持通风，避免沾到皮肤和眼睛。待 502 完全固化、热熔胶冷却定形后再装回板组和电池。

### 装配顺序

1. **准备空壳和电池固定点**。装屏托前先从底壳顶面放入四颗螺母。翻转前用 M2×6 螺丝从外侧各带上 1–2 圈防掉，勿拧到底。将扬声器侧立固定在左侧出音孔处。以 USB-C 所在边为前方，把两组魔术贴的一面贴在底壳内底面，另一面贴在电芯背面。以电芯预定中心为基准，前后各约 13 mm 处贴一组，长边平行前壁。电芯长边沿前后方向，试合后确认不会挤压电芯或遮住 [SW2 复位孔](../hardware/visuals/base-mounting-holes.webp)。取出电池，留到点胶完成后再装。
2. **用 502 固定 B3 导套**。从壳外卡入 345 胶帽，从内侧放入顶杆，平头朝胶帽，细端朝 SW1。把 B3 无字大口套过细端，定位唇落在圆台内，凸字、三个圆点和直管朝主板。只装一个导套。临时固定后断电试装，确认 SW1 无预压，轻按能触发、松手能复位。取出板组，按 [导套剖面图](../hardware/visuals/power-guide.webp) 在外缘侧缝点 2–3 处微量凝胶型 502。不要在贴合端面涂胶，防止胶液渗入导孔粘住顶杆。完全固化后复测回弹。0.80 mm 是空壳顶杆限位，装板后触发即松手。
3. **安装铜柱和屏托**。H1–H4 上方分别安装 M3×11+6 公母铜柱，公牙穿过 PCB，背面用 M3×16 双通铜柱锁紧。托盘用 4 颗 M3×8 沉头螺钉固定在上柱，螺钉头应齐平或略低于承托面。清点金属件，检查焊脚绝缘。托盘左右两侧非显示边缘各放两条约 1.2 × 12 × 0.4 mm 绝缘软条，先垫平定位。
4. **接好排线，用热熔胶固定屏幕**。在壳外将 D395 正面朝上放平。排线经托盘前缘偏左的 49 mm 开口折回主板背面，金手指朝 PCB。打开 J4 翻盖，水平插到底后锁紧。对照 [针序图](../hardware/visuals/j4-d395-40p-pinout.webp) 确认 **屏 1 → 座 40（LED_A），屏 40 → 座 1（GND）**。检查屏幕居中、排线无拉力且无死折，背光支路未被夹压。保持断电，在**屏幕左右两侧边缘与托盘交界处**分别点少量热熔胶。枪嘴不要碰屏幕，胶不要覆盖显示面、灌入屏背或封住排线出口。冷却后轻推边框，确认无滑动、无翘起，试合上盖时胶点不顶盖。移动总成时托住托盘，勿按压玻璃。
5. **入壳**。将电芯与底壳的两组魔术贴对齐贴合，NTC 探头贴紧电芯。接好 J5 扬声器、J6 温感，复核 J2 极性。先完成断电试装，确认排线、线束和 USB-C 插口都能避让。J2 在背面，若需在入壳前插入，请最后再接电池，保持 USB 断开、SW1 松开，避免金属工具接触板上焊点。将总成自上方放入，再向 USB-C 开口平移约 3 mm。用另 4 颗 M3×8 沉头螺钉从底壳外锁入下柱。可选用 [USB-C 遮光贴刀模](../hardware/enclosure-v3/cad/usb_c_light_shield_1to1.svg)。
6. **固定盖框，最后放玻璃**。底壳开口朝上，退出临时固定的 M2 螺丝，确认四颗螺母仍在槽底。盖舌对准外侧宽槽，竖直落盖。先让前后共 4 颗 M2×6 沉头机螺钉全部吃牙，再手动对角轻锁。不要用螺钉拉平翘曲件。在四角承重台贴 5×5×0.8 mm 等厚防滑垫，放上与上盖匹配的棱镜，确认屏幕向上的光线能反射到正面。在网页选择对应的 50、60 或 70 mm 开窗。搬动、翻转或开盖前先取下玻璃。

## 五、资料复核

从仓库根目录运行。第一组只需 Python 3，读取本版 PCB、Gerber、预览数据、CSV 和电源网络。完整 D395 检查还要用 KiCad 10 的 `kicad-cli` 重导原理图网表并运行 DRC。

```bash
python3 -B hardware/pcb/kicad/verify_d395.py --pcb-only
python3 -B hardware/pcb/kicad/power-sim/verify.py
# 安装 KiCad 10 后
python3 -B hardware/pcb/kicad/verify_d395.py
```

结构脚本使用 CadQuery 2.7.0，默认在 `dist/` 下生成复核件。`lock_v3.py` 同时核对 B3 导套的打印文件和装配坐标。旧 V3.2 一体导向座保存在 `hardware/enclosure-v3/legacy/v32/`，不随当前外壳包分发。STL 检查使用 NumPy、trimesh 和 Open3D，读取仓库中的打印件。几何检查只能验证名义尺寸，打印误差、胶层、按键手感和玻璃承重仍需实物确认。

```bash
python3 -B hardware/enclosure-v3/cad/lock_v3.py
python3 -B hardware/enclosure-v3/cad/check_stl.py
```

## 六、维护离线页面

修改 BOM、STL、STEP 或 Gerber 后，在仓库根目录运行以下命令刷新下载内容并检查一致性。

```bash
python3 -B tools/build_hardware_view.py
python3 -B tools/build_hardware_view.py --check
```

修改 CAD 或装配坐标时使用 `--cad` 重建五金和剖面，需安装 CadQuery 2.7.0。修改 PCB 后应同步更新 `boards.js` 与制板资料，并用 `--plots 目录` 传入匹配新板的正反面 KiCad 合成 SVG（`tank-F-0.svg` 和 `tank-B-0.svg`，背面已镜像）。脚本检查板文件摘要，避免沿用旧板图。印制板丝印保留工程中的实际标记，便于比对实物。

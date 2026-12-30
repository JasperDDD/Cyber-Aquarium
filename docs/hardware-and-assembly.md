# 鱼缸硬件打样、物料采购与 V3/V3.2 整机装配指南

本指南适用于 **Tank R1.0 BAT2+**。下载后可用浏览器离线打开 [V3 交互式装配图](../hardware/visuals/tank-v3-3d-assembly.html)。页面内的下载包配有原 V3 导套，使用 V3.2 时请改用下表所列的新版导向座。

---

## 一、PCB 打样与 SMT 贴片

### 1. 制板参数（嘉立创 / 常规 PCB 厂通用）
- **Gerber 文件**：[hardware/pcb/gerber/tank-R1.0-2L-Gerber.zip](../hardware/pcb/gerber/tank-R1.0-2L-Gerber.zip)
- **可编辑源文件**：
  - KiCad 10：[hardware/pcb/kicad/tank.kicad_pro](../hardware/pcb/kicad/tank.kicad_pro)
  - 嘉立创 EDA 专业版：[hardware/pcb/jlceda/tank-R1.0.epro2](../hardware/pcb/jlceda/tank-R1.0.epro2)
- **板材与层数**：FR-4 **双面板（2 Layers）**
- **板厚**：**`1.6 mm`**（必须为 1.6 mm，以匹配 V3 底座铜柱高度与 V3.2 侧边电源按键中心高度）
- **阻焊颜色**：推荐**哑光黑**（减少机身内部向 45° 分光棱镜底部的杂散反光）

### 2. 元器件采购清单（纯鱼缸单机 BOM）
- **立创商城 / SMT 一键导入 BOM**：[hardware/bom/tank-lcsc-oneclick.csv](../hardware/bom/tank-lcsc-oneclick.csv)（共 40 种立创 `C` 编号、单板 68 颗器件）。
- **主板器件位号明细**：[hardware/bom/tank-pcb-bom-detailed.csv](../hardware/bom/tank-pcb-bom-detailed.csv)。
- **板外配件与五金紧固件清单**：[hardware/bom/tank-offboard-and-screws.csv](../hardware/bom/tank-offboard-and-screws.csv)，核心外设包括：
  1. **显示屏**：`D395N930UV0`（3.95 寸 `480×480` RGB 接口 IPS 方屏，40P 0.5mm 下接 FPC，引脚核对见 [j4-d395-40p-pinout.png](../hardware/visuals/j4-d395-40p-pinout.png) 及校验脚本 [verify_d395.py](../hardware/pcb/kicad/verify_d395.py)）；
  2. **光学分光棱镜**：`50×50×50 mm`、`60×60×60 mm` 或 `70×70×70 mm` K9 光学玻璃 **45° 半透半反立方合色/分光棱镜（50R/50T）**，按所选尺寸打印对应上盖；
  3. **锂电池**：`523450` 单节 3.7V 聚合物锂电池（约 1000 mAh，带保护板与 `PH2.0-2P` 插头）；
  4. **扬声器**：`8Ω 1W` 微型腔体喇叭（接 `J5`，1 脚 SPK+、2 脚 SPK−，桥接输出的两端均不可接地），支持完整 BGM 配乐随机播放；
  5. **温度探头**：`10 kΩ @25 °C，B=3435 K / 103AT-2` 薄膜 NTC 热敏电阻（每台 1 支，贴紧电芯表面，接 `J6` 的 2.54 mm 排针，1 脚 BAT_NTC、2 脚 GND。温感悬空会阻止充电）。

---

## 二、上电前必检：J2 锂电池极性核对（极其重要！）

**先拔 USB，保持电池插头与主板分开。** PH2.0 两针插头存在相反线序，外形相同且能插入不代表极性正确。以 BAT2+ 版主板丝印和实测结果为准。

![电池插头与主板底面焊盘的不同观察方向](../hardware/visuals/j2-battery-polarity-check.png)

1. 对照图中方向确认 J2 的 **1 脚 GND（负极）与 2 脚 VBAT（正极）**。从主板底面看、USB-C 朝下时，左侧为 2 脚，右侧为 1 脚。
2. 用独立匹配插座或绝缘转接线连接电池。万用表选直流电压档，黑表笔接 1 脚，红表笔接 2 脚。两脚不能短接。
3. 只有读数为正且符合电芯规格才可接入。若为负值、接近零或无法确认脚号，停止装配，联系供货方核对或更换线组。避免用金属工具同时接触电池端子。

---

## 三、3D 打印外壳（V3 四点 M2 隐藏锁扣 + V3.2 防歪按键座）

所有模型位于 [hardware/enclosure-v3/stl/](../hardware/enclosure-v3/stl/)（可编辑 STEP 位于 [hardware/enclosure-v3/step/](../hardware/enclosure-v3/step/)），建议使用 **哑光黑 PLA / PETG**（层高 `0.16 mm` 或 `0.20 mm`）打印：

| 打印件文件 | 数量 | 说明 |
| :--- | :---: | :--- |
| [base_82x93.stl](../hardware/enclosure-v3/stl/base_82x93.stl) | 1 | 通用主底座（`82×93 mm`，含按键护圈最大深度 94.8 mm，带四点 M2 螺母槽与出音孔） |
| [tray_75p3x80p5.stl](../hardware/enclosure-v3/stl/tray_75p3x80p5.stl) | 1 | D395 屏幕承托中框托盘 |
| `lid_50_M2_V3.stl` / `lid_60_M2_V3.stl` / `lid_70_M2_V3.stl` | 3 选 1 | 按你的棱镜边长（`50` / `60` / `70 mm`）选择对应一个上盖打印（对比图见 [v3-prism-50-60-70mm-comparison.png](../hardware/visuals/v3-prism-50-60-70mm-comparison.png)） |
| [tank_power_guide_V32.stl](../hardware/enclosure-v3/stl/tank_power_guide_V32.stl) | 1 | **推荐 V3.2 升级版**一体式电源键长导套防歪支架（剖面见 [v3.2-power-guide-cross-section.png](../hardware/visuals/v3.2-power-guide-cross-section.png)） |
| [tank_power_plunger.stl](../hardware/enclosure-v3/stl/tank_power_plunger.stl) | 1 | 侧边电源键顶杆（配合 `345` 硅胶按键帽手感更佳，可先打 [345_cap_fit_test.stl](../hardware/enclosure-v3/stl/345_cap_fit_test.stl) 试装公差） |

---

## 四、断电试装与接线

先用 [锁点试片](../hardware/visuals/v3-m2-lock-joint-detail.png) 对应的 `01_M2_wall.stl`、`02_M2_lid_tab.stl` 和实际五金试配。空壳用平整替代物逐步加载到玻璃实称重量，确认四角承重平稳，撤载后无变形。70 mm 实心玻璃可能重约 0.86 kg，禁止用屏幕直接承重。

1. **空壳准备**。从靠近中心的一侧滑入 4 颗 M2 六角螺母。将扬声器侧立固定在左侧出音孔处。把 NTC 探头贴紧电芯，用背胶魔术贴固定电芯，避开 [SW2 复位孔](../hardware/visuals/base-mounting-holes.png)。先不要插电池。
2. **电源键**。从开口上方装入 345 胶帽、顶杆和 V3.2 导向座，导向座大口朝前壁、细端朝 SW1。先断电试配，顶杆不卡滞、开关能回弹后再按剖面图固定。只在外圈平面少量点胶，滑动面和内孔不得沾胶。
3. **安装铜柱和屏托**。H1–H4 上方分别安装 M3×11+6 公母铜柱，公牙穿过 PCB，背面用 M3×16 双通铜柱锁紧。上柱承托屏托盘，托盘使用 4 颗 M3×8 沉头螺钉。检查跌落的金属件和焊脚绝缘。
4. **连接屏幕**。主板入壳前完成 J4 接线。屏幕正面朝上，排线沿屏幕下缘向下折至 PCB 背面。打开 J4 翻盖，金手指朝 PCB，水平插到底后锁扣。对照 [针序图](../hardware/visuals/j4-d395-40p-pinout.png) 确认 **屏 1 → 座 40（LED_A），屏 40 → 座 1（GND）**。不要扭转排线或压出死折。
5. **入壳**。接好 J5 扬声器、J6 温感，复核 J2 极性。先完成断电试装，确认排线、线束和 USB-C 插口都能避让。J2 在背面，若需在入壳前插入，请最后再接电池，保持 USB 断开、SW1 松开，避免金属工具接触板上焊点。将总成自上方放入，再向 USB-C 开口平移约 3 mm。用另 4 颗 M3×8 沉头螺钉从底壳外锁入下柱。可选用 [USB-C 遮光贴刀模](../hardware/enclosure-v3/cad/usb_c_light_shield_1to1.svg)。
6. **固定盖框，最后放玻璃**。竖直落盖，先让前后共 4 颗 M2×6 沉头机螺钉全部吃牙，再手动对角轻锁。不要用螺钉拉平翘曲件。在四角承重台贴 5×5×0.8 mm 等厚防滑垫，放上与上盖匹配的棱镜，确认屏幕向上的光线能反射到正面。在网页选择对应的 50、60 或 70 mm 开窗。搬动、翻转或开盖前先取下玻璃。

## 五、资料复核

从仓库根目录运行。第一组只需 Python 3，读取本版 PCB、Gerber、预览数据、CSV 和电源网络。完整 D395 检查还要用 KiCad 10 的 `kicad-cli` 重导原理图网表并运行 DRC。

```bash
python3 -B hardware/pcb/kicad/verify_d395.py --pcb-only
python3 -B hardware/pcb/kicad/power-sim/verify.py
# 安装 KiCad 10 后
python3 -B hardware/pcb/kicad/verify_d395.py
```

结构脚本使用 CadQuery 2.7.0，默认在 `dist/` 下生成复核件。STL 检查使用 NumPy、trimesh 和 Open3D，读取仓库中的打印件。几何检查只能验证名义尺寸，打印误差、胶层、按键手感和玻璃承重仍需实物确认。

```bash
python3 -B hardware/enclosure-v3/cad/lock_v3.py
python3 -B hardware/enclosure-v3/cad/guide_v32.py
python3 -B hardware/enclosure-v3/cad/check_stl.py
```

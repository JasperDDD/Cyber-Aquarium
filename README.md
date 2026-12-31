# 赛博鱼缸（Cyber Aquarium）

单机版 · ESP32-S3 · D395 方屏 · [CC BY-NC-SA 4.0](LICENSE)

> **未经另行授权，禁止商用。** 欢迎个人 DIY、学习和非商业性改作。不得利用本项目的设计、固件或其改版销售整机、主板、外壳、套件或预刷固件模块。公开分享时请署名、附上许可链接并注明改动，分享改版还须遵守相同方式共享条款。详见[授权说明](#授权协议与使用范围)。

一块 ESP32-S3-WROOM-1-N16R8 驱动 D395N930UV0 方屏和 MAX98357A 功放。将 45° 立方分光棱镜放在屏幕上方，正面就能看到悬浮的海底景观。仓库提供主板、物料清单、三种尺寸外壳、固件和本地工具，可以从打样一路做到无线更新。

<p align="center">
  <img width="720" height="406" alt="赛博鱼缸 45° 分光棱镜实拍预览" src="https://github.com/user-attachments/assets/719bb747-75ba-4a8b-90e7-44c9eedeb320" />
  <br />
  <sub>实拍演示使用作者个人自备素材，公开仓库仅含无版权示例资源与本地转码工具。</sub>
</p>

<details>
<summary><b>▶ 展开观看 20 秒高清实拍视频（正面互动 + 360° 机身细节）</b></summary>

https://github.com/user-attachments/assets/60cb6547-f989-4e07-aa35-5025e6fc00f2

</details>

**第一次接线前**请先看 [J2 极性图](hardware/visuals/j2-battery-polarity-check.webp)。电池接 J2，**1 脚负极、2 脚正极**，务必用万用表确认。扬声器接 J5，温感探头接 J6。

[硬件与装配](docs/hardware-and-assembly.md) · [编译与刷机](docs/flashing-and-ota.md) · [自定义配乐](docs/custom-bgm-and-assets.md) · [常见问题排障](docs/troubleshooting.md)

**[在线体验 3D 装配与 PCB 焊接页](https://jasperddd.github.io/Cyber-Aquarium/)**，可直接跳转 [分层拆装](https://jasperddd.github.io/Cyber-Aquarium/#70-open)、[顶装螺母](https://jasperddd.github.io/Cyber-Aquarium/#70-trial)、[B3 导套](https://jasperddd.github.io/Cyber-Aquarium/#b3)、[电源键剖面](https://jasperddd.github.io/Cyber-Aquarium/#key) 和 [PCB 焊接对照](https://jasperddd.github.io/Cyber-Aquarium/#pcb)（也支持下载离线单文件 [hardware/visuals/index.html](hardware/visuals/index.html) 双击打开，无需联网即可旋转模型、查位号、导入/导出焊接进度与下载打印包）。

| 3D 光学装配画廊 | PCB 焊接对照工作台 | 板载本地控制台（`:8080`） |
| :---: | :---: | :---: |
| ![3D 装配画廊](docs/images/hardware-3d-gallery.webp) | ![PCB 焊接工作台](docs/images/hardware-pcb-lab.webp) | ![鱼缸本地控制台](docs/images/local-console.webp) |

![50、60、70 mm 棱镜对应的上盖、开窗和装配高度](hardware/visuals/prism-sizes.webp)

## 单机功能

- **画面**。480×480 RGB565 方屏，目标 24 FPS。50、60、70 mm 棱镜分别使用 300×308、366×376、432×444 像素开窗，也可切换满屏。C 矢量引擎在 8 位调色板画布上绘制水面、光斑、海草、水母和鱼群，支持四种主题、轻敲缸壁、投喂互动和开关机巨浪动画。
- **背景配乐（BGM）**。MAX98357A 通过 I²S 驱动 8 Ω 扬声器，支持 0–100 级音量、淡入淡出和水花音效混音。多曲目按轮次洗牌，每首每轮播放一次，跨轮避免相邻重复。亮屏时双击 SW1 播放或暂停，三击切歌，未播放时三击也能启动。静音时播放会恢复上次音量。网页可播放、暂停、切歌、调音和单独静音。
- **自定义资源**。支持 MP3、WAV、MP4、FLAC 等本地音源一键转码为 16 kHz 单声道 AQB1 QOA，响度目标 −16 LUFS。动画和配乐按实际大小共享空间，可分别签名并通过局域网热更新，无需重启。仓库不附带影视原声或第三方角色动画包。可在本地生成几何示例动画和四首合成和弦，也可导入自己有权使用的素材。
- **供电与更新**。SW1 单击熄屏或唤醒，长按满 2 秒后松手关机。支持平滑电量估算、分级低电提示音、温感充电保护和热点空闲休眠。16 MiB Flash 保留双 2 MiB OTA 槽，动画和配乐共用 11.9375 MiB 的 `assets` 分区，扣除索引和恢复记录后可用约 11.93 MiB。升级包由本地 ECDSA P-256 密钥签名。
- **[在线固件更新](docs/flashing-and-ota.md#7-在线固件更新)** 支持 GitHub Pages 签名清单和 GitHub Releases 下载。可面向全部设备，也可按设备 ID 单独签名。鱼缸主动检查，用户在本地确认安装。无需自建服务器，断网仍可使用原有功能。

## 快速上手

以下命令均在仓库根目录执行。主机测试需要 Bash、GCC、`pkg-config`、OpenSSL 和 cJSON 开发库（Ubuntu 的 `libssl-dev libcjson-dev`）、Python 3.10+ 和 `cryptography`。构建和使用 `ota.sh` 还需要安装 ESP-IDF v5.5.x 的 esp32s3 工具链，并将 `IDF_PATH` 指向 ESP-IDF 源码目录。

### 1. 先做离线自检

```bash
bash firmware/tests/host/run.sh
```

脚本在临时目录内生成示例，对显示、按键、供电、动画、配乐、资源分配和模拟断电恢复运行 C11 ASan/UBSan 检查，再执行 17 项离线 OTA 测试，包括设备匹配、签名清单与定向包篡改检查。无需开发板、私钥、FFmpeg 或预制媒体。

### 2. 准备密钥、示例资源与刷机包

> **已用 v1.5.0 及以上共享分区的鱼缸**可用原密钥签名，通过局域网安装 v1.6.3 通用固件。仍使用旧独立资源分区的鱼缸需通过 USB 迁移。先备份密钥和资源。已有旧版 USB 包可按[迁移步骤](docs/flashing-and-ota.md#2-构建和验签)复用其中的动画与配乐。下方示例适用于首次搭建，刷入会替换原资源。

```bash
./firmware/ota.sh keygen
python3 -B tools/make_demo_assets.py --out-dir dist/demo
./firmware/ota.sh build --reef dist/demo/reef.rle --bgm dist/demo/bgm.qoa
for f in dist/*.aq; do ./firmware/ota.sh verify "$f"; done
./firmware/ota.sh verify-usb dist/tank-1.6.3-usb-migration.zip
```

保管好 `firmware/.keys/`，不要分享或覆盖私钥。构建会在 `dist/` 下生成固件、动画、配乐三个签名包和首次 USB 刷机 ZIP。只有提供相应的资源文件，刷机包才包含对应的画面和配乐。

### 3. 首次 USB-C 刷入和配网

按 [装配指南](docs/hardware-and-assembly.md) 核对电源及排线，连接 USB-C 数据线，持续按住 SW1，执行以下命令。

```bash
./firmware/ota.sh flash-usb dist/tank-1.6.3-usb-migration.zip
```

收到 `HOLD=1` 和 `ready=1` 后松手。用密码 **`88888888`** 连接鱼缸的 `Aquarium-XXXXXX` 热点，访问 [鱼缸控制台](http://192.168.4.1:8080/)，按 [首次配网说明](docs/flashing-and-ota.md) 配置可信的 2.4 GHz 网络和本地访问文件。命令行需要的 20 位管理码通过 USB 串口发送 `LOCALINFO` 获取。热点密码公开，附近连入热点的设备也可以操作网页，请只在可信环境中使用。

### 4. 更换自己的配乐

把有权使用的音源放入 `my_music/`，安装 FFmpeg 和 NumPy 后执行以下命令。上传前接稳 USB 供电、熄屏并等待音频停止。示例地址适用于直连鱼缸热点，走路由器时请改用鱼缸的实际地址。

```bash
set -o pipefail
python3 -B tools/encode_bgm_qoa.py ./my_music dist/custom.qoa &&
pkg=$(./firmware/ota.sh pack-bgm --src dist/custom.qoa --version 1.6.3 | tail -n 1) &&
./firmware/ota.sh verify "$pkg" && ./firmware/ota.sh upload 192.168.4.1 "$pkg" --stable-usb
```

等工具确认新配乐包已加载，再唤醒屏幕并开启 BGM。详见 [自定义配乐与热更新](docs/custom-bgm-and-assets.md)。

## 单台 DIY 参考物料成本

以下为个人少量自制时的常见参考区间（按当前物料清单估算，随采购渠道、是否 SMT 贴片及棱镜尺寸浮动，仅作复刻预算参考）：

| 模块 | 主要物料 | 参考预算（人民币） |
| --- | --- | :---: |
| 主板与电子件 | 2 层 1.6 mm 哑光黑 PCB + 68 颗器件（含 ESP32-S3-WROOM-1-N16R8、BQ24074、MAX98357A） | ¥55 – ¥90 |
| 显示屏 | D395N930UV0 3.95 寸 `480×480` RGB 方形 IPS 屏 | ¥45 – ¥65 |
| 45° 分光棱镜 | K9 光学玻璃立方棱镜（50 / 60 / 70 mm 三选一） | ¥35 – ¥110 |
| 电池、音频与五金 | 523450 锂电池、8 Ω 1 W 腔体喇叭、NTC 温感、345 硅胶帽、M2/M3 铜柱螺钉与辅料 | ¥25 – ¥40 |
| 3D 打印外壳 | 底座、屏托、对应尺寸上盖、B3 导套与顶杆（自打 PLA/PETG 或代打） | ¥15 – ¥40 |
| **合计参考** | **完整单台赛博鱼缸** | **约 ¥175 – ¥345** |

## 仓库目录结构

```text
cyber-aquarium-opensource/
├── LICENSE                         # CC BY-NC-SA 4.0 非商业性使用许可
├── README.md                       # 项目总览与快速上手指南
├── docs/
│   ├── hardware-and-assembly.md    # PCB 打样、J2 电池极性核对、D395 屏幕与外壳装配指南
│   ├── custom-bgm-and-assets.md    # 背景配乐（BGM）支持详解、自定义 MP3/WAV 转码与动画资源说明
│   ├── flashing-and-ota.md         # ESP-IDF 编译、自签密钥生成、首次 USB-C 刷机、局域网 OTA 及在线固件发布
│   └── troubleshooting.md          # 供电、黑屏、音频、热点配网、OTA 报错与装配公差排障速查
├── hardware/
│   ├── pcb/
│   │   ├── kicad/                  # KiCad 10 完整鱼缸主板原理图、PCB、封装库与 D395 引脚校验脚本
│   │   ├── jlceda/                 # 嘉立创 EDA 专业版工程文件 (tank-R1.0.epro2)
│   │   └── gerber/                 # 可直接上传嘉立创打样的双层板 Gerber (tank-R1.0-2L-Gerber.zip)
│   ├── bom/
│   │   ├── tank-lcsc-oneclick.csv  # 嘉立创商城/SMT 一键导入 BOM（纯鱼缸主板 40 种立创 C 编号 / 68 颗器件）
│   │   ├── tank-pcb-bom-detailed.csv # 鱼缸主板详细器件规格、位号与贴装说明
│   │   └── tank-offboard-and-screws.csv # 屏幕、45° 分光棱镜、523450 电池、扬声器、NTC 与 M2/M3 螺钉清单
│   ├── enclosure-v3/
│   │   ├── stl/                    # 底座、托盘、50/60/70 mm 上盖与B3 电源键导套 STL
│   │   ├── step/                   # 底座、上盖、托盘、锁点与B3 导套 STEP
│   │   └── cad/                    # 参数化结构生成与 STL 干涉检查脚本 + USB-C 遮光贴 1:1 刀模 SVG
│   └── visuals/                    # 单文件 3D 装配与 PCB 焊接页 (index.html) 及装配核对图
├── firmware/
│   ├── partitions/                 # 16 MiB Flash 双固件槽与共享资源区分区表
│   ├── apps/tank/                  # ESP32-S3 鱼缸主固件源码（含双核显示驱动、QOA 配乐引擎与实时生态）
│   ├── components/                 # 电源保持 (aquarium_power)、本地网页/OTA (device)、图形与世界逻辑组件
│   ├── tests/host/                 # 主机端 ASan/UBSan C11 单元测试与离线 OTA 协议单元测试
│   ├── idf-env.sh                  # ESP-IDF 环境加载脚本
│   ├── ota.py                      # 自签密钥生成、固件编译打包、配乐/动画独立签名与局域网断点续传工具
│   └── ota.sh                      # ota.py 快捷命令入口
└── tools/
    ├── encode_bgm_qoa.py           # 自定义配乐一键转码工具 (MP3/WAV/MP4/FLAC -> -16 LUFS 16kHz AQB1 bgm.qoa)
    ├── make_demo_assets.py         # 无版权几何示例动画 (reef.rle) + 海洋和弦示例配乐 (bgm.qoa) 生成器
    ├── build_hardware_view.py      # 刷新离线硬件页的模型、板图与下载包
    ├── display_watch.py            # 浏览器只读显示状态核对工具
    └── sync_from_dev.py            # 按白名单同步通用源码，支持 --dry-run
```

## 只读查看运行状态

填写好 `firmware/.keys/access.txt` 中的实际热点名后，在装有 `cryptography` 的 Python 环境执行以下命令，打开终端输出的本机地址。

```bash
python3 -B tools/display_watch.py --ip 192.168.4.1
```

页面每 5 秒读取一次设备状态，显示动画计数推算的帧率、扫描间断、背光和配乐状态，不采集屏幕像素。使用 `--recording` 指定本地 JSONL 可生成 `dist/display-watch.html` 离线核对页。每行应为一次完整的 `/api/status` 响应，并额外包含 ISO 8601 字符串 `when` 和以秒为单位的数值时间戳 `time`。原始记录可能包含网络信息，请保留在本地。

## 维护与同步

通用源码可用 `python3 -B tools/sync_from_dev.py --dry-run` 预览变更。默认读取同级开发目录，也可用 `--dev-root` 指定。去掉 `--dry-run` 会覆盖白名单中的对应源码，新增文件与单机专用入口需要单独审阅。同步后请重新自检和编译。

分享前请排除本地访问配置、私钥、构建产物和自备媒体。

## 授权协议与使用范围

本项目原创的硬件设计、外壳模型、固件源码、工具和文档采用 [CC BY-NC-SA 4.0（署名-非商业性使用-相同方式共享）](LICENSE)。

| 使用场景 | 许可条件 |
| --- | --- |
| 个人制作自用、学习、非商业性教学或修改 | 允许。仅供自己使用的修改无需公开 |
| 公开转载原作或分享改版 | 保留署名和版权声明，附上许可链接，注明改动。公开分享改版时，须按相同方式共享 |
| 以营利为目的销售整机、PCBA、打印件、套件或预刷模块，付费分发固件、图纸或改版 | **禁止商用**。如需商业使用，须事先取得相关权利人的单独书面授权 |

非商业性取决于使用的主要目的是否为获取商业优势或金钱报酬。改名、换标或修改设计不会自动获得商业许可。第三方组件和自备媒体遵循各自的授权条件。详见 [LICENSE](LICENSE) 和 [CC 官方中文法律文本](https://creativecommons.org/licenses/by-nc-sa/4.0/legalcode.zh-hans)。

# 固件编译、首次 USB-C 刷机与局域网 OTA

适用主板为 R1.0 BAT2+，主控为 ESP32-S3-WROOM-1-N16R8，固件基线为 v1.5.0。以下命令均从仓库根目录执行。初次上电前先按 [装配指南](hardware-and-assembly.md) 核对 J2、J4、J5、J6 和 SW1。

## 1. 编译环境与本地签名

按乐鑫的 [ESP-IDF v5.5 安装指南](https://docs.espressif.com/projects/esp-idf/zh_CN/v5.5/esp32s3/get-started/index.html) 安装 esp32s3 工具链。建议使用 v5.5.x，构建依赖 CMake、Ninja 及 IDF Python 环境中的 `cryptography`、`pyserial`、`esptool`。示例生成器还需要系统 GCC 和 Python 3.10+。

```bash
# 替换为你的实际 ESP-IDF 源码目录，已导出 IDF_PATH 时跳过
export IDF_PATH="$HOME/esp/esp-idf"
./firmware/ota.sh keygen
```

[环境脚本](../firmware/idf-env.sh) 优先加载 `$IDF_PATH/export.sh`，也支持 `$CYBER_AQUARIUM_SDK/esp-idf-v5.5.6` 和配套的 `idf-tools/`、`host-tools/` 布局。

| 本地文件 | 用途 |
| --- | --- |
| `firmware/.keys/signing.pem` | ECDSA P-256 私钥，权限 0600。离线备份，后续更新使用同一把私钥 |
| `firmware/.keys/public.der` | 构建时嵌入应用的公钥，用于验证签名 |
| `firmware/.keys/access.txt` | 权限 0600。首次启动后填写实际热点名和管理码，供命令行使用 |

`keygen --ap` 和 `--code` 只填写本机访问文件。热点密码固定为 `88888888`，设备首次启动时独立生成 20 位管理码。请勿在日常构建中使用 `--force`，换密钥后已刷设备无法验证新包，须重新通过 USB 写入绑定新公钥的固件。不要公开密钥目录、串口凭据或含个人媒体的刷机包。

## 2. 构建和验签

**已装旧固件的设备**需先通过 USB 写入新分区表和匹配的应用。v1.5.0 的 `pool-16mb-v2` 布局保留原 NVS 和两个应用槽的位置，将原有 `reef` 和 `bgm` 合并为 `assets`。应用升级包使用 AQU1 协议 2，旧固件会拒绝该包。新固件也拒绝旧布局的应用包。动画和配乐沿用协议 1，同一签名密钥制作的兼容资源包仍可分别上传。

请先离线备份原密钥和资源。若已有自己构建的旧版 `split-16mb-v1` USB ZIP，可用下面的命令替代示例资源构建，路径替换为实际文件。工具仅从清单的固定地址读取 `reef.bin` 和 `bgm.bin`，校验长度、AQA1 头和 SHA-256，使用当前本地密钥重新打包。旧固件、脚本和设备配置均不会导入。此命令不会连接设备或读取板上内容。

```bash
./firmware/ota.sh build --assets-from /path/to/old-usb-migration.zip
./firmware/ota.sh verify-usb dist/tank-1.5.0-usb-migration.zip
```

**首次搭建**可使用下方几何动画和合成配乐，也可把两条资源路径换为自己的文件。每次构建都会替换同版本的 USB ZIP，保留旧包时请另行备份。

```bash
python3 -B tools/make_demo_assets.py --out-dir dist/demo
./firmware/ota.sh build --reef dist/demo/reef.rle --bgm dist/demo/bgm.qoa
for f in dist/*.aq; do ./firmware/ota.sh verify "$f"; done
./firmware/ota.sh verify-usb dist/tank-1.5.0-usb-migration.zip
```

构建工具会检查引导程序在 `bootloader_init` 前调用 `bootloader_before_init` 拉高 GPIO1，核对 16 MiB 分区表、回滚配置和嵌入的公钥，再输出以下文件。

- `tank-1.5.0-摘要.aq` 为应用包，对应两个 2 MiB OTA 槽。
- `reef-1.5.0-摘要.aq` 和 `bgm-1.5.0-摘要.aq` 为独立的动画与配乐包。
- `tank-1.5.0-usb-migration.zip` 包含首次刷机镜像、SHA-256 清单及独立的 `flash_usb.py`。`verify-usb` 离线检查分区表、各段地址和长度、完整的 `assets.bin` 与摘要。仅使用自己构建或可信的 ZIP，清单哈希无法证明发布者身份。`verify` 用于验证 `.aq` 的 P-256 签名。

不传 `--reef`、`--bgm` 时，构建工具会在 `firmware/apps/tank/main/duo/` 查找同名资源。**USB 默认写入整个资源区，未提供的资源会留空。** 旧分区迁移请勿用 `--skip-assets`，该参数仅供已采用同一布局的设备重刷应用时保留资源。首次刷入后若无画面，可通过网页补传签名动画包。

## 3. 首次 USB-C 刷机

1. 使用带数据线的 USB-C 线连接电脑，只接一块待刷主板。按住 SW1 保持供电。若空板未进入下载模式，可在保持 SW1 的同时按住 SW3（BOOT），点按 SW2（RESET），随后松开 SW3。
2. 运行下列命令。多个端口时可加 `--port` 指定对应的原生 USB 串口。
   ```bash
   ./firmware/ota.sh flash-usb dist/tank-1.5.0-usb-migration.zip
   ```
3. 持续按住 SW1 至写入、复位结束。等工具确认同一设备的 `HOLD=1` 和 `ready=1` 后松手。只显示写入完成时，还需要确认 GPIO1 保持和应用启动。日志超时先检查端口和供电，避免盲目重刷。

完成后在网页「设备状态」检查共享区容量和资源挂载状态，或用下文的 `status` 确认 `layout` 为 `pool-16mb-v2`、`assets.reef.valid` 和 `assets.bgm.valid` 符合预期。

USB 刷机清单跳过 `0x9000` 起的 NVS，按此布局重刷时保留路由器连接配置与管理码。解压 ZIP 后也可用带 esptool 的 Python 执行 `python3 flash_usb.py --port /dev/ttyACM0`，请替换为实际串口。独立脚本只负责镜像校验和写入，需自行观察启动日志。

## 4. 首次配网

1. 在手机或电脑上选择设备的 `Aquarium-XXXXXX` 热点，密码为 **`88888888`**。打开 [http://192.168.4.1:8080/](http://192.168.4.1:8080/)，按顶部首次配网提示进入「网络与升级 → 配置局域网 Wi-Fi」，选择可信的 2.4 GHz 加密网络。只有直连鱼缸热点时才能配网。新固件启动后，即使保留了以前的 NVS 也使用新密码。如果手机缓存了旧密码，请先忽略该热点再连接。
2. 仅使用网页可跳过后续命令行配置。使用命令行时，关闭占用 USB 串口的刷机程序，用 115200 波特率打开原生 USB 串口，发送大写 `LOCALINFO` 并回车。返回字段依次为 `LOCALINFO 热点名 热点密码 管理码`。可在装有 pyserial 的环境里运行 `python3 -m serial.tools.miniterm /dev/ttyACM0 115200`，替换端口后再输入命令，按 Ctrl+] 退出。
3. 按实际串口返回值填写 `firmware/.keys/access.txt`。每行键名后保留一个半角空格。第二行填写 **20 位管理码**，请勿填入热点密码或家庭 Wi-Fi 密码。
   ```text
   鱼缸热点 Aquarium-XXXXXX
   管理码 替换为串口返回的管理码
   ```
4. 若编辑器改变了文件权限，运行 `chmod 600 firmware/.keys/access.txt`。使用路由器分配的地址访问 `http://192.168.x.x:8080/`，也可在「静止对照」画面或串口日志中查看地址。

**访问边界**。热点密码是公开的固定值，附近的人也能连接热点并操作网页。接入路由器后建议保留热点空闲休眠。命令行工具用管理码登录并核对热点名。当前网页在直连子网内开放状态查询和控制，控制操作无需管理码。HTTP 传输不加密，OTA 写入还要通过签名、供电和就绪检查。请只在可信网络中使用，不要将 8080 端口映射至公网。

## 5. SW1 和热点

| 状态与操作 | 效果 |
| --- | --- |
| 关机后按住 SW1 上电 | 引导程序拉高 GPIO1，应用接管后松手 |
| 运行中单击 | 熄屏休眠或渐亮唤醒 |
| 亮屏双击 | 静音或恢复 |
| 亮屏三击 | 切到下一首或开始随机播放 |
| 亮屏四击 | 唤醒自身热点 |
| 运行中长按满 2 秒并松手 | 亮屏时有蓄势浪峰提示，松手后执行关机流程并释放 GPIO1 |

默认开启热点空闲休眠。鱼缸连上路由器且热点连续 3 分钟没有客户端时，自动关闭自身热点。失去局域网连接约 10 秒后会重新开启。网页也可设为始终开启。

### 电池读数与低电提醒

网页的「电池电压」是最近 5 组有效电压的中位数，固件用它判断低电、限制 OTA 和保护关机。「估算电量」用单独平滑的电压查表，下降时跟随较快，回升时跟随较慢，减少亮度和配乐变化引起的跳动。进入 3.60 V、3.50 V、3.30 V 档时，估算值分别不高于 10%、5%、0%。异常或过期的读数显示为未知。可在 ADC 详情中对比两路电压。

本板没有电量计，也没有连接充电状态信号。百分比只能作为参考，充电时可能偏高，重负载时可能偏低。核对误差时应记录相同供电和负载下的电池端实测电压、网页保护判断电压及估算参考电压。

- 电压降至 3.60 V 或以下时，背光占空比上限为 6.25%，配乐暂停，禁止 OTA。恢复到 3.70 V 或以上才解除。
- 低压确认 15 秒后响两声，不强制熄屏或唤醒，遵循当前音量和静音状态。确认过程中允许回弹至 3.62 V。超过 3.62 V 或采样无效时中断确认，重新降至 3.60 V 后再计时。
- 持续低电时通常每 2 分钟提醒一次，降到 3.50 V 或以下时缩短为每分钟一次。间隔从上次音频任务接受提醒算起，静音和音频忙不会消耗提醒，也不会累积补播。
- 中位数或最新一组降到 3.30 V 或以下时暂停提示音。两者都不高于 3.30 V 持续 20 秒后，设备在就绪、非维护且已松开 SW1 时自动关机。

## 6. 局域网更新

接稳 USB 供电，先熄屏，等待音频、画面输出停止和电池采样稳定。写入期间不要拔线或关机。`--stable-usb` 是操作者对供电的确认。以下示例以直连热点为例，走路由器时改用实际 IP。

```bash
ip=192.168.4.1
./firmware/ota.sh status "$ip"
```

- **固件**。新版本必须高于设备当前版本。在 [CMakeLists.txt](../firmware/apps/tank/CMakeLists.txt) 的 `AQUARIUM_LOCAL_OTA` 分支递增 `PROJECT_VER` 后重新构建。将下方示例路径换成实际的单个文件名。
  ```bash
  pkg=dist/tank-1.5.1-实际摘要.aq
  ./firmware/ota.sh verify "$pkg" && ./firmware/ota.sh upload "$ip" "$pkg" --stable-usb
  ```
  收到暂存回执后手动关机再开机，重新查询 `status`，核对版本、`ready`、`confirmed` 以及是否还存在 `pending`。暂存成功与新版本运行成功是两个阶段。
- **动画或配乐**。可保持资源版本标签不变，更新后无需重启。网页选择对应的签名包，或参照 [配乐热更新命令](custom-bgm-and-assets.md) 上传。命令行会核对已加载资源的摘要。
- **中断恢复**。固件和资源共用一个断点，每 32 KiB 保存一次。换包会丢弃之前的进度。续传时设备核对角色、写入位置、版本、长度和摘要，并重新校验已写前缀。空间不足时资源需要原位更新，旧内容会先失效，详见[中断恢复](custom-bgm-and-assets.md#中断恢复)。网络恢复后如仍未确认，请先查状态，再重试同一包。遇到 `output_busy` 先熄屏并等待，遇到 `battery` 先检查电池与供电，遇到 `signature` 核实公钥和签名密钥。

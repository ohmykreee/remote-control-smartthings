# RC Companion · DSH 圆形副屏

给 [dsh-remote-control](https://github.com/ohmykreee/dsh-remote-control) 做的一块桌面小圆屏：
接上 Wi-Fi 后自动连到电脑上的 DSH 控制台，滚动展示时间、天气、音乐、余额和性能，
并在圆形外圈用进度环和呼吸灯表达状态。日常只有**左右滑动翻页**一个手势；
配网在屏幕上完成（点选网络、屏幕键盘输密码），长按 1.2 秒进入二维码页或回到配网。

> 目标硬件：微雪 **ESP32-S3-Touch-LCD-1.28**（1.28 英寸 240×240 圆屏）

---

## 一、它能做什么

| 页面 | 内容 | 外环表达 |
|---|---|---|
| 时钟 | 时间、日期、天气小图标与温度、Wi-Fi 信号柱 / DSH / 电量状态 | 秒进度，单色 |
| 天气 | 城市、天气图标、当前温度、湿度 / 最高 / 最低 | 日出到日落的日照进度，太阳位置光点 |
| 音乐 | 歌曲名（最多两行）、歌手（一行）、上一首 / 播放暂停 / 下一首、当前与总时长 | 整圈进度，9 点方向起顺时针，蓝→紫渐变，两端圆角 |
| 大肥鱼 | 余额、今日消费、会话状态 | 有会话运行时绿 / 黄 / 红呼吸灯，空闲时暗色常亮 |
| 性能 | CPU / 内存 / GPU / 显存四个占用（图标 + 百分比）、GPU 温度 | 四段彩色圆弧 |

补充行为：

- **屏幕配网**：没有 Wi-Fi 时设备自己扫描周围网络，屏幕上列出结果（按信号强弱排序），
  点一个网络即弹出**屏幕键盘**输密码；连上后屏幕显示本机 IP 与二维码，
  手机扫一下就能打开设置页。整个配网过程不需要设备开热点，也不需要手机连设备。
- **失败回退**：连不上会显示失败原因（错误码）并提供「重试 / 换一个」。
- **长按 = 二维码页**：任意页面空白处长按 1.2 秒，弹出地址页：二维码、IP，
  以及「临时热点」开关（开起来设备自己当热点，手机连上后打开 `192.168.4.1` 配置）
  和「换 Wi-Fi」入口；再长按或轻触一下回到页面。
- **Wi-Fi 强度**：状态栏用四档信号柱图标（`Lucide signal-*`），配网列表每行也按 RSSI 换图标。
- **自动旋转**：QMI8658 六轴传感器感知重力方向，屏幕内容跟随设备转动自动转正（0/90/180/270°）。
- **主题色**：从控制台的 `pageThemeColor` 读取强调色（默认蓝色），派生辅色与暗色后实时刷新。
- **时间**：SNTP 校时；没有外网时用天气数据里的时间戳兜底，内部 RTC 持续走时。

## 二、硬件

| 部件 | 型号 | 说明 |
|---|---|---|
| 主控 | ESP32-S3R2 | 双核 LX7 @240 MHz，512 KB SRAM，2 MB PSRAM（quad） |
| Flash | W25Q128JVSIQ | 16 MB，QIO 80 MHz |
| 屏幕 | GC9A01A | 240×240 圆形 IPS，4 线 SPI，最高 80 MHz |
| 触摸 | CST816S | 电容触摸，I2C 地址 0x15，中断 + 复位 |
| 姿态 | QMI8658 | 六轴 IMU（加速度 ±8 g / 陀螺 ±512 dps），I2C 0x6A/0x6B |
| 串口 | CH343P | USB 转 UART，烧录与日志 |
| 电源 | ETA6096 + MX1.25 | 3.7 V 锂电池充放电，GPIO1 分压测电量 |

引脚（与微雪示例一致）：

| 功能 | GPIO | 功能 | GPIO |
|---|---|---|---|
| LCD SCLK | 10 | LCD MOSI | 11 |
| LCD CS | 9 | LCD DC | 8 |
| LCD RST | 14 | LCD BL（PWM） | 2 |
| I2C SDA | 6 | I2C SCL | 7 |
| 触摸 RST | 13 | 触摸 INT | 5 |
| 电池 ADC | 1 | | |

## 三、目录

```
firmware/                ESP-IDF 工程
  main/
    main.c               启动流程与页面监督
    app_state.[ch]       线程安全状态模型（协议 ↔ UI）
    config.[ch]          NVS 配置
    drivers/             display / touch / imu / battery / console / i2c_bus
    net/                 wifi_manager / provision / portal / portal_page / dsh_client / timekeeper
    ui/                  五页 UI、主题、圆环、配网列表与屏幕键盘
    assets/              生成的图标与字体（见 tools/）
  components/lvgl/       LVGL 9.4.0（含 lv_conf.h）
  partitions.csv         16 MB flash 分区表（应用 6 MB）
  sdkconfig.defaults     关键 Kconfig
  build.bat / flash.bat  Windows 一键编译 / 烧录
sim/                     无头 LVGL 渲染器，用于设计预览与 CI 冒烟测试
tools/                   资源与字体生成脚本、图标源文件
```

## 四、编译与烧录

### 1. 安装 SDK（Windows，已优先使用 vfox）

ESP-IDF 官方没有 vfox 插件，因此 SDK 直接装在工程内的 `tools/`（vfox 只用来提供 Node / Python）：

```bat
:: 1) 下载 ESP-IDF v5.5.1 并解压到 tools\esp-idf-v5.5.1
:: 2) 安装 esp32s3 工具链（会写入 tools\espressif，不污染系统）
cd tools
set IDF_TOOLS_PATH=%CD%\espressif
cd esp-idf-v5.5.1
install.bat esp32s3
```

需要 Node.js（生成图标 / 字体）与 Python 3.10+。两者都可以用 vfox：

```bash
vfox add nodejs && vfox use nodejs@lts
vfox add python && vfox use python@3.12
```

### 2. 编译、烧录

```bat
cd firmware
build.bat build                 :: 仅编译
build.bat -p COM6 flash         :: 编译并烧录
build.bat -p COM6 flash monitor :: 烧录后看日志
```

产物在 `firmware/build/rc_companion.bin`，分区表见 `partitions.csv`。
第一次烧录建议先擦除：`build.bat -p COM6 erase-flash`。

### 3. 配网

1. 上电后设备扫描周围 Wi-Fi，屏幕列出网络（信号强的在上，带锁图标的需要密码）；
2. 点一个网络 → 屏幕键盘输密码 → 「连接」；
3. 连上后屏幕显示本机 IP 与二维码，手机在同一网络下打开 `http://<设备IP>/`；
4. 在设置页填 DSH 主机地址 / 端口 / 令牌，选 HTTPS；本机自签证书就保持
   「忽略自签证书错误」开启（换成受信任证书再关掉）。设置页里也能直接选 Wi-Fi 并改密码
   （改完设备立即切换，新地址会显示在屏幕上）。保存后设备立即重连，不用重启；
   随后自动进入首屏时钟页。

> 设备在控制台「设备」列表里显示为 `RC-Companion`：握手用的是 WebSocket 的
> `User-Agent` 字段（`esp_websocket_client` 的 `.user_agent`），不是附加 header。


> dsh-remote-control 默认端口 `38765`，TLS 开启时选 HTTPS（默认不校验证书，可在设置页打开校验）。
> 令牌在控制台「连接」页的配对链接里（`?token=`），访问验证关闭时可留空。

### 4. 重新生成资源（可选）

```bash
python tools/gen_fonts.py     # Montserrat 650 + Noto Sans SC 700 → LVGL 字体（含全 CJK 基本区）
node   tools/gen_icons.mjs    # Lucide 图标 → A8 位图
```

图标来自 [Lucide](https://lucide.dev)（ISC），字体来自 Montserrat、Noto Sans SC（OFL）。

中文字形只有一个 13 px 的字面，但覆盖 **CJK 基本区全量（U+4E00–U+9FFF）+ 假名 + 全角标点**，
共 21369 个字形：歌名、歌手、城市名都由控制台提供，字符不可预知，宁可少一个字号也不留方框。
再把 15 px 字面也做成全量会超过 6 MB 的应用分区，因此 `F_CJK15` 现在指向同一个字面。

## 五、协议实现

设备只实现控制台 LAN 协议里需要的部分（`docs/dev/protocol.md`）：

- 连接 `wss://<host>:<port>/ws?token=<token>`；默认不校验证书（设置页的「忽略自签证书错误」
  默认开启），关掉它即改用 ESP 证书包校验证书链；握手 UA 为
  `RC-Companion SmartThings (ESP32-S3)`，控制台设备列表里显示为 `RC-Companion`；
- 接收 `welcome` / `overview` / `sessions` / `account` / `weather` / `media` /
  `performance` / `token` / `error`；
- **丢弃** `notifications`、`quickqa-*`、`clients` 以及 `overview` 里的通知大字段、
  `media` 里的 base64 封面，避免 GB 级堆占用；
- 帧的 JSON 解析跑在独立任务里（`dsh-parse`，8 KB 栈）：`esp_websocket_client` 的事件
  派发在 4 KB 的 `sys_evt` 任务上，整套快照在那里解析会直接把板子撑爆重启；
- 只发送 `{"type":"action","action":"playpause|next|previous"}`；
- 服务器每 25 s 发 ping，esp_websocket_client 自动回 pong；断线自动重连。

## 六、开发工具

- **无头预览**：`bash sim/build.sh && ./sim/out/preview.exe` 渲染 10 张 PPM 到 `sim/out/`
  （5 个页面 + 扫描 / 列表 / 键盘 / 失败 / 已连接），改 UI 不用反复烧录（CI 也用它做冒烟测试）。
- **串口控制台** 115200：`help / shot / stat / prov / pick N / pw TEXT / page N /
  theme RRGGBB / setup / scan / lvl TAG debug / wifi SSID PASS / host HOST [PORT] [TOKEN] [TLS] /
  forget / apinfo / rot N / reset / reboot`。
  `shot` 会把当前画面以 base64 RGB565 打到串口，便于远程确认渲染效果；
  `prov` 打印配网状态与扫描结果，`pick N` / `pw TEXT` 可以不打屏就模拟一次选择与输密码。
- **主题色调试**：`theme 2EE6C5` 立即换色，不需要等控制台推送。

## 七、已知限制

- 只支持 **2.4 GHz** Wi-Fi；5 GHz 热点连不上。
- 米家 / 运营商路由器常见 **WPA2/WPA3 混合模式**：固件关闭了 WPA3-SAE 编译选项，
  固定走 WPA2-PSK；纯 WPA3 热点无法连接。
- 音乐只有播放 / 暂停 / 上一首 / 下一首，**不支持拖动进度**（协议侧也不开放 seek）。
- 天气、余额等依赖控制台自身的数据源，没数据时页面显示占位符。
- 设备侧不缓存历史数据，断网后页面保留最后一次快照。
- 屏幕 240×240，长歌名 / 长城市名会省略号截断。
- **-B 的 CNC 金属外壳会挡住板载天线**（见「故障排查 · 金属外壳会挡住 Wi-Fi」），
  装壳前请先决定是外置天线、开窗还是换塑料后盖。
- 屏幕键盘覆盖字母、数字和常用符号（`!@#$%^&*()-_=+/:;?.,'"`）；
  含 `[ ] { } < > | \ ~` 之类少见符号的密码建议改成简单密码，或用串口 `wifi SSID PASS` 写入。

## 八、故障排查

| 现象 | 排查 |
|---|---|
| 列表是空的 / 一直「正在扫描」 | `prov` 看扫描结果：`aps=0` 说明射频收不到任何网络，靠近路由器（别贴金属）再扫；`scan` 也能在串口打印每个 AP 的 RSSI 与信道 |
| 串口反复 `reason 2`（AUTH_EXPIRE） | 路由器加密方式不兼容（纯 WPA3 / MAC 过滤 / 访客网络隔离），换成 WPA2 或关闭过滤 |
| 串口 `reason 15` / `205` | 密码错误或信号太弱，看 `scan` 的 RSSI（低于 -80 会不稳） |
| 能扫到路由器但一直连不上 | 先确认有没有装金属外壳：装壳时收弱 15 dB、发射基本为零，`wifi:state: init -> auth` 之后必然是 `reason 2`，重试几次变 `205`。拆壳复测一次即可定性（见「金属外壳会挡住 Wi-Fi」） |
| 设置页打不开 | 手机要和设备在同一网段；地址用屏幕上的 IP（`http://<IP>/`），路由器开了「AP 隔离」时手机访问不到设备 |
| 屏幕有时间但没有数据 | `stat` 看 `ws=` 是否为 1；检查主机地址/端口/HTTPS/令牌 |
| HTTPS 连不上 | 控制台开了 TLS 就选 HTTPS；自签证书保持「忽略自签证书错误」开启，换成受信任证书再关掉。串口若出现 `No server verification option set` 说明固件编译时没开 `CONFIG_ESP_TLS_SKIP_SERVER_CERT_VERIFY`（`sdkconfig.defaults` 里已带） |

### 金属外壳会挡住 Wi-Fi（-B 实测）

`ESP32-S3-Touch-LCD-1.28-B`（SKU 26959）自带 CNC 铝合金外壳，装壳时这块板子
**几乎发不出去**：

- 收：`scan` 只能听到 3 个网络，同一位置拆壳后能听到 10 个，RSSI 从 -76 dBm 回到
  -55 ~ -60 dBm，差了约 15 dB；
- 发：装壳时路由器一次都不回，串口永远是 `reason 2`（认证超时）、几次之后变 `205`，
  自己拉起的 AP 手机和电脑都扫不到；
- **拆掉外壳立刻正常**：同一个固件、同一个位置，几秒内拿到 IP、WebSocket 也连上了。

原因是 Rev3 用的是板边那颗 **CA-C03 贴片天线**（红色陶瓷、印 `C3`，5.5 × 2.0 mm），
它离铝合金内壁只有 **1 mm 左右**，背后又贴着整块屏幕：金属环相当于一圈短路的屏蔽罩，
天线被严重失谐，发射功率大量反射回 PA，比接收更吃亏，于是"收得到、发不出"。
三套独立固件（ESP-IDF、微雪官方 MicroPython、Arduino）表现完全一致，也说明问题不在软件。
（早期版本的本 README 曾据此判为"射频损坏"，那是错的——真凶是外壳。）

想在保留外壳的前提下用 Wi-Fi，只有三条路：

| 方案 | 做法 | 说明 |
|---|---|---|
| **外置天线**（推荐） | 拆掉 CA-C03，在馈电焊盘焊 u.FL/IPEX 细同轴，2.4G FPC 天线贴到外壳外侧 | 恢复满血；Rev3 的匹配是 0R 直通，接 50 Ω 同轴正好 |
| **外壳开窗** | 天线正对位置开 ≥10 × 15 mm 窗口，内侧用塑料片封住 | 窗越大越好，小于 8 × 8 mm 效果明显打折 |
| **塑料后盖** | 金属环保留，后盖换成 3D 打印件 | 外观最接近原样 |

软件层没有补救手段（发射功率已是 20 dBm 上限）；本板的屏幕、触摸、IMU、Flash、
PSRAM 全部正常，所以拆壳状态下所有功能都能验证。

## 九、许可

本项目代码 MIT。第三方：

| 组件 | 许可 |
|---|---|
| LVGL 9.4.0 | MIT |
| Lucide 图标 | ISC |
| Montserrat | SIL OFL 1.1 |
| Noto Sans SC | SIL OFL 1.1 |
| ESP-IDF | Apache-2.0 |
| esp_websocket_client | Apache-2.0 |

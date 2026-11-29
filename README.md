# RC Companion · DSH 圆形副屏

给 [dsh-remote-control](https://github.com/ohmykreee/dsh-remote-control) 做的一块桌面小圆屏：
接上 Wi-Fi 后自动连到电脑上的 DSH 控制台，滚动展示时间、天气、音乐、余额和性能，
并在圆形外圈用进度环和呼吸灯表达状态。日常只有**左右滑动翻页**和**下拉面板**两个手势；
配网在屏幕上完成（点选网络、屏幕键盘输密码），二维码地址页收在下拉面板的第二页。

> 目标硬件：微雪 **ESP32-S3-Touch-LCD-1.28**（1.28 英寸 240×240 圆屏）

---

## 一、它能做什么

| 页面 | 内容 | 外环表达 |
|---|---|---|
| 时钟 | 时间、日期、天气小图标与温度、Wi-Fi 信号柱 / DSH / 电量状态 | 秒进度，单色 |
| 天气 | 城市、天气图标、当前温度、湿度 / 最高 / 最低 | 上半圆温度、下半圆湿度，两段都从 9 点方向分别顺 / 逆时针走到 3 点方向，两端各留 10° 缺口；整段纯色，颜色由数值决定（冷蓝→热红 / 干琥珀→湿靛蓝），不跟主题色 |
| 音乐 | 歌曲名（最多两行）、歌手（一行）、上一首 / 播放暂停 / 下一首、当前与总时长 | 整圈进度，9 点方向起顺时针，主题强调色纯色，两端圆角 |
| 大肥鱼 | 余额、今日消费、会话状态 | 只在运行 / 等待回答 / 异常时有呼吸环（绿 / 黄 / 红）；空闲时没有外环 |
| 性能 | CPU / 内存 / GPU / 显存四个占用（图标 + 百分比）、中间 GPU 温度卡片 | 四段固定配色的圆弧（不跟主题色），数值与文字都收在圆弧内侧留出余量 |

补充行为：

- **屏幕配网**：没有 Wi-Fi 时设备自己扫描周围网络，屏幕上列出结果（按信号强弱排序），
  点一个网络即弹出**屏幕键盘**输密码；连上后屏幕显示本机 IP 与二维码，
  手机扫一下就能打开设置页。整个配网过程不需要设备开热点，也不需要手机连设备。
- **失败回退**：连不上会显示失败原因（错误码）并提供「重试 / 换一个」。
- **下拉面板**：在任意页面自上往下滑，拉出两页的面板，下方圆点指示当前页；
  第一页调亮度（− / ＋）和「关闭屏幕」，第二页是二维码地址页。面板内左右滑动翻页，
  上滑或点顶部把手收起。
- **关闭屏幕**：背光降到 0 并切到纯黑画面；轻触一下屏幕唤醒，这一下只负责唤醒，
  不会顺带点到下面的按钮。
- **二维码页**：二维码、本机 IP，以及「临时热点」开关（设备自己当热点，手机连上后
  打开 `192.168.4.1` 配置）和「换 Wi-Fi」入口；配网流程的「已连接」页用的是同一块面板。
- **AP 直连配网**：Wi-Fi 列表下方「扫描」旁边是「热点」按钮，点它设备立刻开热点并跳到
  二维码页——金属外壳挡住路由器时不用等连接失败，直接从 `192.168.4.1` 进去配置。
- **Wi-Fi 强度**：状态栏用四档信号柱图标（`Lucide signal-*`），配网列表每行也按 RSSI 换图标。
- **自动旋转**：QMI8658 六轴传感器感知重力方向，屏幕内容跟随设备转动自动转正（0/90/180/270°）。
  换档时整屏重绘一次（MADCTL 变了以后旧像素全作废，局部重绘会留环残影），触摸坐标同步跟着转；
  判定稳定 500 ms 才换档，换完 2 s 内不再换（转身时的抖动不会连着刷屏）。设备平放桌面
  （`|az| > 0.75 g`）时方向无从判断，保持当前档不动。下拉面板第一页有「自动旋转 开/关」开关，
  关掉后重力只管数据、不再改画面。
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
    ui/                  五页 UI、下拉面板、二维码面板、主题、圆环、配网列表与屏幕键盘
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
「大肥鱼」页的图标不是 Lucide 的 `fish`，而是 dsh 客户端「运行中」状态那只鲸鱼尾巴
（`RunningWhaleTail.tsx` 里的 16×16 轮廓），描边是发丝级的，所以 `gen_icons.mjs` 里给它单独
指定了 `1.4`（其余图标按尺寸取 2.4–3.4），否则 28 px 下一粗就糊成一个 V。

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

- **无头预览**：`bash sim/build.sh && ./sim/out/preview.exe` 渲染 15 张 PPM 到 `sim/out/`
  （5 个页面 + 空闲大肥鱼 + 下拉面板两页与热点态 + 扫描 / 列表 / 键盘 / 失败 / 已连接 / AP 已连接），
  `python sim/ppm2png.py` 转成 PNG（1x / 2x）直接看；改 UI 不用反复烧录（CI 也用它做冒烟测试）。
- **键盘回归测试**：`bash sim/test_keys.sh` 用真实指针事件把密码页的 `123` / `ABC` 布局键
  来回按 240 次，确认换布局不再卡死（曾经的问题是重建整个键盘时删掉了正在响应事件的按钮）。
- **串口控制台** 115200：`help / shot / bench / stat / imu [secs] / orient N|off / autorot on|off /
  prov / pick N / pw TEXT / page N / theme RRGGBB / config / shade N / bright N / screen on|off /
  setup / scan / lvl TAG debug / wifi SSID PASS / host HOST [PORT] [TOKEN] [TLS] / forget / apinfo /
  rot N / reset / reboot`。
  `shot` 会把当前画面以 base64 RGB565 打到串口，便于远程确认渲染效果；
  `bench` 打一整屏 18 次并报告每帧耗时（换页动画的一帧就是这个量级），
  `stat` 末尾多一行内部 RAM / PSRAM / 任务数；
  `imu [secs]` 按 4 Hz 打重力矢量与当前档位，`autorot on|off` 等价于点下拉面板里的开关（会写 NVS），
  `rot N` 强制某个档（同时改触摸映射，会通知 IMU 别抢），`orient N|off` 进入方向标定页；
  `prov` 打印配网状态与扫描结果，`pick N` / `pw TEXT` 可以不打屏就模拟一次选择与输密码；
  `config` 打开下拉面板的二维码页，`shade N` 指定页，`bright N` / `screen on|off` 调背光与熄屏。
- **主题色调试**：`theme 2EE6C5` 立即换色，不需要等控制台推送。
- **串口小工具**：`python tools/serial_console.py --port COM6 --send "shade 1" --send shot --shot out.ppm`
  发一条命令并把 `shot` 的 base64 画面还原成 PPM（需要 pyserial，IDF 自带的 Python 环境就有）。
  装壳信号差、又不想每次摸屏幕时，用它就能远程看画面。

### 旋转方向是怎么标定出来的

这块板子的三套坐标系（面板、触摸、IMU）互相之间既不是镜像也不是简单的同向，靠推导很容易
差一个象限——第一版就是靠「重力 +X 大概是顺时针」猜的，结果每一档都偏 90°，表现为「正的也
歪、转完更歪」。现在表里的 `ay<0→1 / ax>0→2 / ay>0→3 / ax<0→0` 是实测出来的，不复用推导：

1. `orient N` 把画面钉在某一档，屏上四个标记分别放在四边中点（任何旋转下只有一个「朝上」，
   不会出现两个并列）；
2. 让设备摆成正常姿势，点一下「离天花板最近」的那个标记；再顺时针转 90° 点第二次；
3. 每次点击的日志把**答案和当时的重力矢量打在同一个时刻**：

   ```
   orient: T: lvgl 118,36 box 98,28 raw 118,36 grav -0.93,0.05,-0.20
   orient: L: lvgl 64,117 box 28,98 raw 64,117 grav 0.04,1.06,-0.19
   ```

   第一行：正常姿势下「面板上边缘」朝上 ⇒ 该姿势要 0 档；第二行：顺时针转 90° 后
   「面板左边缘」朝上 ⇒ 该姿势要 3 档。两个锚点一相减就是方向与偏移，四个象限全定下来。
4. `imu [secs]` 可以把当前重力与档位按 4 Hz 打出来复核；平放桌面时 `az ≈ -1 g`
   （屏幕朝上 ⇒ 传感器 +Z 指向屏幕里面，这也是当初符号猜反的原因）。

### 渲染与内存的几条硬约束

240 MHz 的软件渲染 + 80 MHz SPI，一帧的预算很紧，下面这些不是随手可改的：

- **圆环一律纯色**：LVGL 的抗锯齿圆弧按包围盒逐像素算角度，一整圈约 30 ms。把渐变环改成
  单一 `lv_arc` 后，天气页从 44 段、音乐页从 24 段降到 1～2 段，换页时才跟得上；
  天气的温度 / 湿度颜色由数值算出一个纯色，不再用多段渐变。
- **SPI 用 DMA 队列**（`display.c`）：`spi_device_queue_trans` + `post_cb` 里
  `lv_display_flush_ready`，画下一块时上一块还在总线上。窗口命令仍是轮询事务，
  靠 LVGL 的 `flushing` 等待保证串行。
- **绘制缓存**：`LV_DRAW_SW_SHADOW_CACHE_SIZE=32`、`LV_DRAW_SW_CIRCLE_CACHE_SIZE=32`
  （音乐页播放键的阴影从每帧重算变成查表，单页 60 ms → 17 ms）。
- **禁止空刷新**：页面每 250 ms 轮询一次，`ui_label_set()` 只在文字真的变了才重画，
  时钟的秒环、Wi-Fi / 电量图标也都做了变化检测。
- **内部 RAM 见底会把 TLS 握手饿死**：`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=4096` 让
  TLS 记录缓冲这类大块走 PSRAM；绘制缓冲从 40 行降到 24 行（两块共 23 KB）；
  配网键盘按需创建、离开密码页即释放（120 个控件）。掉到只剩 5 KB 时，
  mbedTLS 会报 `X509_ALLOC_FAILED`，WebSocket 起不来。

## 七、已知限制

- 只支持 **2.4 GHz** Wi-Fi；5 GHz 热点连不上。
- 米家 / 运营商路由器常见 **WPA2/WPA3 混合模式**：固件关闭了 WPA3-SAE 编译选项，
  固定走 WPA2-PSK；纯 WPA3 热点无法连接。
- 音乐只有播放 / 暂停 / 上一首 / 下一首，**不支持拖动进度**（协议侧也不开放 seek）。
- 天气、余额等依赖控制台自身的数据源，没数据时页面显示占位符。
- 设备侧不缓存历史数据，断网后页面保留最后一次快照。
- 屏幕 240×240，长歌名 / 长城市名会省略号截断。
- 整屏软件渲染大约 17～43 ms 一帧（视页面上的圆弧多少而定）：换页与下拉动画约 25～50 fps，
  大肥鱼的整圈呼吸环是最贵的一页。
- 关屏是「背光 0 + 纯黑画面」的组合：面板背光电路在 0 占空比下未必完全熄灭，黑画面兜底；
  熄灭期间触摸控制器仍在工作，轻触即唤醒。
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
| 触摸放着不用后突然点不动（像死机） | CST816S 空闲一段时间会进 auto sleep 并停止应答 I2C；固件启动时写 `0xFE=0x01` 关掉自动休眠，万无一失地连续读失败约 2 s 还会复位控制器，串口打印 `touch controller unresponsive, resetting` 即表示它在自救 |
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

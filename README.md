# ESP32 盆栽监测：土壤相对湿度与光照度

本版本采集土壤相对湿度与光照度，支持 USB 串口查看、手机热点配网、EMQX MQTT 云端上报和手机端 Dashboard/PWA 查看。水泵、窗帘等执行器控制仍未实现，只预留扩展接口。

## 1. 准备与接线

准备经典 ESP32 DevKit（如 ESP32-WROOM-32 模组开发板）、支持 3.3 V 供电的电容式土壤湿度探头（带 AO 模拟输出）、BH1750 光照模块（如 GY-302，带 I²C 上拉）、杜邦线和 USB 数据线。不要直接套用到 ESP32-C3/S2/S3 或单独的裸模组上。

拔掉 USB 后，按**引脚丝印**接线。两块模块共用 3V3 和 GND，可用面包板分线。

![ESP32 接线示意图](wiring.png)

| 模块 | 模块端 | ESP32 开发板端 |
|---|---|---|
| 土壤探头 | VCC / + | 3V3 |
| 土壤探头 | GND / − | GND |
| 土壤探头 | AO / AOUT | GPIO34（有时标为 D34） |
| BH1750 | VCC | 3V3 |
| BH1750 | GND | GND |
| BH1750 | SDA | GPIO21 |
| BH1750 | SCL | GPIO22 |
| BH1750 | ADDR（若引出） | GND，地址为 `0x23` |

不要接探头的 DO 数字阈值输出。ESP32 的 GPIO 不能承受 5 V，确认 AO 和 I²C 上拉不超过 3.3 V。若 BH1750 的 ADDR 已固定为高电平，不要再接地，将 [Sensors.h](PlantMonitor/Sensors.h) 的 `kLightAddress` 改为 `0x5C`。GPIO34 属于 ADC1，后续使用 Wi-Fi 时仍可采样。

## 2. 烧录，任选其一

**Arduino IDE 2**：在首选项的“其他开发板管理器地址”中添加 `https://espressif.github.io/arduino-esp32/package_esp32_index.json`。从开发板管理器安装 Espressif Systems 的 `esp32`（可用 2.0.17）。打开 [PlantMonitor.ino](PlantMonitor/PlantMonitor.ino)，选择 `ESP32 Dev Module` 和对应 COM 口，上传。项目使用核心自带的 Wire 和 Preferences，无需另装 BH1750 库。

**PlatformIO**：在 VS Code 的 PlatformIO 中打开含 [platformio.ini](platformio.ini) 的外层目录。用 Upload 上传，之后打开 Monitor。也可以在该目录执行：

```sh
pio run
pio run -t upload
pio device monitor -b 115200
```

串口设为 **115200、8N1、换行 LF 或 CRLF**，每次只开一个串口工具。若一直停在 `Connecting...`，可在连接阶段按住 BOOT，开始写入后松开。若无串口，检查 USB 线是否支持数据传输以及板载 USB 转串口驱动。

## 3. 首次使用与标定

上电后约每两秒一条数据。先用手遮挡再移开，确认 `lux` 下降再回升。插入不同干湿程度的土样，确认 `soil_raw` 有明显变化。首次使用 `soil_pct` 为 `null`，按以下步骤标定：

1. 用同一种盆土准备两份样品。一份较干，另一份浇透后充分沥去多余水分。两次插入深度、压实程度尽量一致，感应面要贴土。不要把电路板、接头浸水或埋过探头标线。
2. 探头插入干土，等连续几条 `soil_raw` 趋于稳定，发送小写 `dry`，看到 `dry_recorded`。此时先不要断电或关闭串口，部分开发板重开串口会复位。
3. 换到湿土，待读数稳定后发送 `wet`，看到 `saved` 即完成。发送 `status` 可查保存的 `dry`、`wet` 和临时值 `pending_dry`，其中 0 表示未设置。复位后再次发送 `status`，确认两个端点仍在。

读数为 15 次采样的中位数。干、湿两个端点分别对应 0% 和 100%，中间线性换算，超出区间时截断。**这是相对于这两份土样的湿度指数，不是土壤体积含水率**。换土、换探头或改变供电后要重新标定。重新标定期间继续用原参数，只有新的两点均有效并且成功写入时才更新。

## 4. 数据与排错

串口示例（模拟数据）：

```json
{"type":"sample","ms":2415,"soil_raw":2100,"soil_pct":50,"lux":1000.0,"calibrated":true}
```

上位机可按行解析，只接收 `type` 为 `sample` 的记录，忽略启动日志和命令响应。`ms` 是启动以来的毫秒计数，约 49.7 天回绕；`soil_raw` 为 12 位 ADC 值；`calibrated` 仅表示有有效标定参数。`lux` 是照度（勒克斯），不是光合作用光子通量密度。传感器宜放在叶片高度，避免被外壳遮挡。

**本地采样与串口输出每 2 秒一次；云端 MQTT 每 60 秒上传一次。** MQTT 首次连接或重连后，会在下一次采样时先上传一条，不必等满一分钟。

| 现象 | 含义与处理 |
|---|---|
| `lux: null` | I²C 通信失败或光照饱和；检查 SDA、SCL、地址及供电，避开强直射光。下轮自动重试。`0.0` 则是有效暗读数。 |
| `soil_pct: null` | 未标定或原始值为 0 或 4095。持续到达量程边界时检查供电、共地和 AO 电压。悬空 ADC 也可能给出看似正常的数值，软件不能可靠识别断线。 |
| `dry_first` / `adc_at_limit` | 先发 `dry`，或检查探头量程后重新采样。 |
| `span_too_small` | 两次 ADC 差值不足 100。检查土样差别和接触情况，重新发送 `dry`、`wet`。 |
| `storage_unavailable` / `save_failed` | 存储初始化或写入失败，查看 `status`，不要把本次标定当作已保存。 |

本版没有水泵或幕布输出。以后做控制时，禁止将无效读数当成 0；接泵前还需独立驱动、电源保护、限时和异常停机逻辑。

## 5. 手机热点配网与 MQTT 上报

**热点配网**：用 Edge/Chrome 打开 [WiFi.html](WiFi.html)，点击“选择串口”，选择 ESP32 对应的 COM 口。在页面里输入 2.4 GHz 热点名称和密码，点击“连接热点”。连接成功后热点信息保存在 ESP32 的 NVS 中，串口会自动释放，设备继续运行。热点密码只在页面内输入，不会显示在串口日志或聊天中。

**MQTT 上报**：固件通过 TLS 连接 EMQX 的 `8883` 端口，默认主题为：

```text
plant-v1/e0-5a-1b-c7-e4-f4/sample
```

上报数据示例：

```json
{"ms":4395232,"soil_raw":3095,"soil_pct":2,"lux":160.8,"calibrated":true}
```

MQTT 用户名和密码目前通过 [Cloud.h](PlantMonitor/Cloud.h) 的 `PLANT_MQTT_USER`、`PLANT_MQTT_PASSWORD` 编译宏注入，最终项目中保持为空，不要把真实凭据提交到仓库。后续应改为 USB 本地配置并保存到 NVS。

> **安全说明（待完善）**：当前设备端使用 `WiFiClientSecure::setInsecure()`，即加密传输但不校验证书，不能防止中间人攻击。正式长期使用前应改为 `setCACert()` 校验证书，并评估设备时间同步；在此之前不要在不可信网络上长期运行。

## 6. 手机端 Dashboard / PWA

源码在 [dashboard/](dashboard/) 目录，直接通过 EMQX 的 WSS 连接读取数据，不需要额外的后端服务器。

**本地预览**：在项目根目录执行：

```sh
python -m http.server 8765 --directory dashboard
```

电脑浏览器打开 `http://127.0.0.1:8765/`。手机与电脑连接同一热点时，用电脑的局域网 IP 访问，例如 `http://192.168.152.x:8765/`。在页面里填写服务器地址、端口 `8084`、路径 `/mqtt`、订阅主题、MQTT 用户名和密码，点击“连接并订阅”。

**安装到手机桌面**：PWA 的 Service Worker 需要 HTTPS 或 `localhost`，通过局域网 `http://` 打开时页面可用，但通常不能安装成完整 PWA。

**已部署地址（GitHub Pages）**：

```text
https://hyx0828.github.io/plant-monitor/
```

手机浏览器直接打开这个地址，填写 MQTT 用户名和密码后点击“连接并订阅”。这是 HTTPS 站点，手机浏览器可以安装为 PWA。

**更新 GitHub Pages**：`main` 分支保存源码，`gh-pages` 分支保存静态站点。修改 `dashboard/` 后，在项目根目录执行：

```powershell
.\scripts\deploy-pages.cmd
```

脚本会把 `dashboard/` 的内容发布到 `gh-pages` 分支，GitHub Pages 会自动重新构建。需要先在本机完成 `gh auth login` 或配置 Git 凭据。也可以直接运行 `powershell -ExecutionPolicy Bypass -File .\scripts\deploy-pages.ps1`。

**使用说明**：

- 页面只订阅并解析 `sample` 类型的数据，显示土壤湿度、原始 ADC、光照、校准状态、最近更新时间和最近 2 小时曲线。
- 云端每 60 秒更新一次；超过 150 秒没有新数据会显示“数据超时”，并让湿度卡片变暗。
- 密码只保存在当前页面内存中，刷新或关闭页面后需要重新输入；页面只记住服务器、端口、路径、主题和用户名。浏览器自身可能询问是否保存密码，这是浏览器功能，建议不要在公共设备上保存。
- Dashboard 只读，不包含水泵、窗帘等控制功能。

**建议权限**：为 Dashboard 单独创建一个只允许订阅 `plant-v1/e0-5a-1b-c7-e4-f4/sample` 的 MQTT 用户；ESP32 使用只允许发布该主题的单独用户，不要共用高权限账号。

## 7. 水泵自动控制

水泵通过 HW-517 MOSFET 模块控制，控制脚为 **GPIO26**。接线：

```text
ESP32 GPIO26 → 模块 TRIG/PWM
ESP32 GND    → 模块 GND
独立 5V 2A 电源 + → VIN+
独立 5V 2A 电源 − → VIN− 和 GND
水泵 + → OUT+
水泵 − → OUT−
```

水泵两端并联 1N4007 续流二极管，带银圈的一端接水泵正极。模块 J1 跳线选 **3.3V 高电平触发**。

控制规则：

```text
soil_pct ≤ 25%  → 开泵
soil_pct ≥ 45%  → 停泵
单次最长运行 10 秒
停泵后冷却 10 分钟
传感器无效或未校准 → 不允许开泵
上电默认手动模式、水泵关闭
```

串口命令：

```text
pump auto      进入自动模式
pump manual    进入手动模式并关泵
pump on        手动开泵，10 秒后自动关
pump off       立即关泵
pump test 3    测试运行 3 秒（1～10 秒）
pump reset     清除冷却时间
pump status    查看水泵状态
status         查看校准和水泵状态
```

自动模式下，停止条件“湿度达到 45%”和“运行满 10 秒”是**任意一个满足就停泵**。冷却时间是停止后的最短等待时间，即使湿度仍低于 25%，也要等冷却结束才会再次自动开泵。`pump reset` 只用于测试时清除冷却，不建议长期使用。

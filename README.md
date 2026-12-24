# ESP32 盆栽监测：土壤相对湿度与光照度

本阶段只采集数据。接好两个模块，用 USB 数据线连接电脑，在串口监视器看结果，不需要联网、屏幕、上位机或电机驱动。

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

上位机将来可按行解析，只接收 `type` 为 `sample` 的记录，忽略启动日志和命令响应。`ms` 是启动以来的毫秒计数，约 49.7 天回绕；`soil_raw` 为 12 位 ADC 值；`calibrated` 仅表示有有效标定参数。`lux` 是照度（勒克斯），不是光合作用光子通量密度。传感器宜放在叶片高度，避免被外壳遮挡。

| 现象 | 含义与处理 |
|---|---|
| `lux: null` | I²C 通信失败或光照饱和；检查 SDA、SCL、地址及供电，避开强直射光。下轮自动重试。`0.0` 则是有效暗读数。 |
| `soil_pct: null` | 未标定或原始值为 0 或 4095。持续到达量程边界时检查供电、共地和 AO 电压。悬空 ADC 也可能给出看似正常的数值，软件不能可靠识别断线。 |
| `dry_first` / `adc_at_limit` | 先发 `dry`，或检查探头量程后重新采样。 |
| `span_too_small` | 两次 ADC 差值不足 100。检查土样差别和接触情况，重新发送 `dry`、`wet`。 |
| `storage_unavailable` / `save_failed` | 存储初始化或写入失败，查看 `status`，不要把本次标定当作已保存。 |

本版没有水泵或幕布输出。以后做控制时，禁止将无效读数当成 0；接泵前还需独立驱动、电源保护、限时和异常停机逻辑。

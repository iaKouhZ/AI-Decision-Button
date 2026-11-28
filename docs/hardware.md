# 硬件采购与接线

## 采购清单

下表是人民币预算分配，可按现有配件抵扣。价格是预算估计，运费、API 和已部署的网站不计入。

| 物品 | 推荐规格 | 数量 | 预算 |
| --- | --- | ---: | ---: |
| ESP32 开发板 | ESP32-WROOM-32 DevKit V1，30 针，已焊排针，4 MB Flash | 1 | ¥19 |
| OLED | 0.96 寸，128×64，SSD1306，4 针 I²C，3.3 V 供电，已焊排针 | 1 | ¥9 |
| 轻触按键 | 四脚直插常开、非自锁。6×6 mm 易找，12×12 mm 可选面包板适配款 | 3 | ¥2 |
| 面包板 | 830 孔免焊接 | 1 | ¥7 |
| 杜邦线 | 20 cm，公对公 40 根、公对母 40 根 | 各 1 排 | ¥7 |
| USB 数据线 | 与开发板接口匹配，能传输数据 | 1 | ¥6 |
| **合计** |  |  | **约 ¥50** |

以上规格约用 11 根线，两排各 40 根足够。下单时确认屏幕标的是 **SSD1306**，而且针脚有 **GND / VCC / SCL / SDA**。部分同尺寸模块采用 SH1106 或 SPI。开发板确认是经典 ESP32-WROOM-32 型号。

## 接线

![ESP32、OLED 和三个常开按键的接线图](wiring.png)

[查看矢量版接线图](wiring.svg)

| ESP32 丝印 | 连接位置 |
| --- | --- |
| 3V3 | OLED VCC |
| GND | 面包板负电源轨，OLED GND 与三个按键均接此轨 |
| GPIO21 / D21 | OLED SDA |
| GPIO22 / D22 | OLED SCL |
| GPIO32 / D32 | 饮食按键一组触点 |
| GPIO26 / D26 | 运动按键一组触点 |
| GPIO27 / D27 | 学习按键一组触点 |

1. 拔掉 USB。把 OLED 和按钮插到面包板可独立接线的位置。有些 30 针板插在中缝后两侧没有空孔，可以把 ESP32 放在板旁，用公对母线的母头直接插开发板排针。
2. 接公共地。若面包板负电源轨中途分段，所有地线接同一段，或用一根跳线连通两段。接好 3V3 和 I²C 信号线。OLED 的四脚顺序以实际丝印为准，尤其留意 GND 和 VCC。
3. 四脚按钮有两组常通的引脚，各组内两脚在松开时也相通。每个按钮从两组各选一脚，一组接 GPIO，另一组接 GND。优先让开关跨中缝并确认两组未被面包板铜片直接导通。如果拿不准，断电时用通断档检查选出的两脚松开时断开、按下时相通。
4. 按键使用内部上拉。松开读高电平，按下接地读低电平。程序消抖 35 ms，每路独立判断，长按只触发一次。启动或请求结束时已按住的键，松开再按才触发。
5. 最后插入 USB。OLED 使用 3.3 V，I²C 线上拉电压同样应为 3.3 V。采购带 I²C 上拉的常见模块可直接使用 100 kHz 总线。模块若缺 I²C 上拉，优先更换合适的模块。

默认 I²C 地址是 `0x3C`，可在 `Config.h` 改成 `0x3D`。配置里填的是 7 位地址，固件在调用 U8g2 时负责左移一位。

- [Espressif Arduino-ESP32 I²C 文档](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/i2c.html)
- [Espressif Arduino-ESP32 GPIO 文档](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/gpio.html)
- [Espressif ESP32 GPIO 引脚说明](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/peripherals/gpio.html)

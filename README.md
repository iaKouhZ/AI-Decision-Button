# 基于大语言模型的个性化桌面智能决策终端

ESP32 读取三个实体按键，通过 Wi‑Fi 请求文本模型生成饮食和运动建议，或从现有 todo-endfield 网站读取待办并在本地随机抽取。结果显示在 128×64 OLED 上，烧录后接 USB 电源即可独立运行。

| 按键 | 推荐依据 | OLED |
| --- | --- | --- |
| 饮食 | 餐次、偏好、忌口、预算、可用时间、近期推荐 | 餐食和简短理由 |
| 运动 | 时间、器材、偏好、可用时间、近期推荐 | 运动、建议分钟数、简短理由 |
| 学习 | 从 todo-endfield 接口提供的近期追踪待办中随机抽取 | 学习推荐、主任务名、子任务名（推荐主任务时留空）、截止倒计时 |

## 快速开始

1. 准备 ESP32-WROOM-32 DevKit V1、0.96 寸 SSD1306 I²C OLED、三个轻触按键、面包板、杜邦线和 USB 数据线。按[采购与接线](docs/hardware.md)组装。
2. 在 Arduino IDE 安装 Espressif 的 ESP32 开发板支持包，以及 ArduinoJson 7.3.2 和 U8g2 2.36.19。解压后打开 `AI_Decision_Button/AI_Decision_Button.ino`。保留 Arduino 草图目录名。
3. 在草图目录复制 `Config.example.h` 为 `Config.h`。ESP32 端的配置都在这个文件里。先填 2.4 GHz Wi‑Fi 的名称和密码、API Base URL、API Key 和模型名，再在文件末尾填写模型 API 的根 CA。填法见[安装、配置与烧录](docs/setup.md)。
4. 启用学习功能时，将 `todo-endfield/decision-feed.php` 放到现有 todo-endfield 网站根目录，在文件顶部填入只读令牌和可选的分类名称。把完整 HTTPS 接口地址、同一个只读令牌和网站根 CA 填入同一份 `Config.h`。详见 [todo-endfield 接入](docs/todo.md)。
5. 选择 **ESP32 Dev Module** 和 **Minimal SPIFFS** 分区，选择串口，点击上传。OLED 显示「等待决策」后短按任一按钮。

`Config.h` 包含本地配置和访问凭据，由 `.gitignore` 排除。交付包只包含空白凭据字段，直接打开原样草图也可编译。修改本地配置后重新烧录。饮食和运动分别保存最多三条去重的近期推荐，用于减少重复。

## 文档

- [采购清单、接线图与接线步骤](docs/hardware.md)
- [Arduino IDE、模型 API、HTTPS 与烧录](docs/setup.md)
- [todo-endfield 接入、筛选和日期规则](docs/todo.md)
- [使用方法、OLED 布局与故障排查](docs/usage.md)
- [课程报告 · 项目与电子科学与技术的联系](docs/course-report.md)

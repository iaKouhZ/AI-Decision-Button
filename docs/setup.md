# Arduino IDE、HTTPS 配置与烧录

## 1. 安装开发环境

1. 安装 [Arduino IDE](https://www.arduino.cc/en/software)。
2. 打开 **文件 → 首选项 → 其他开发板管理器地址**，添加 Espressif 稳定索引。

   ```text
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```

   若下载不畅，可使用 Espressif 安装文档提供的镜像地址。

3. 在开发板管理器搜索 **esp32**，安装 **esp32 by Espressif Systems**。验证版本为 **3.3.13**。
4. 在库管理器安装以下两个库。其余依赖随 ESP32 开发板包提供。

   | 库 | 验证版本 | 用途 |
   | --- | --- | --- |
   | ArduinoJson，Benoit Blanchon | 7.3.2 | 生成请求，解析模型结果和待办数据 |
   | U8g2，Oliver Kraus | 2.36.19 | OLED 驱动和中文字库 |

- [Espressif 安装说明](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html)
- [ArduinoJson 7 API](https://arduinojson.org/v7/api/)
- [U8g2 字库清单](https://github.com/olikraus/u8g2/wiki/fntlistallplain)

## 2. 配置本地头文件

将 `AI_Decision_Button/Config.example.h` 复制为同目录的 `Config.h`。用 UTF‑8 保存文件。Wi‑Fi、模型 API 和 TodoList 的连接信息放在开头，HTTPS 根 CA 放在末尾。偏好、超时和 OLED 地址也在这同一份文件里。修改后重新烧录。

| 字段 | 如何填写 |
| --- | --- |
| `wifiSsid`、`wifiPassword` | 使用 2.4 GHz 家庭 Wi‑Fi 或手机热点。手机热点可开启最大兼容性。 |
| `apiBaseUrl` | 填服务商给的 HTTPS 基础 URL，保留要求的路径前缀，如 `https://api.example.com/v1`。设备会追加 `/chat/completions`。 |
| `apiKey`、`apiModel` | 填服务商控制台生成的 Key 及官方模型 ID。优先使用支持文本 Chat Completions 的非深度推理模型。 |
| `todoFeedUrl`、`todoReadToken` | 启用学习模式时填写。地址为完整的 `https://你的域名/decision-feed.php`，令牌填网站端设置的同一个值。详见 [todo-endfield 接入](todo.md)。 |
| `timeZone` | POSIX TZ 格式，UTC+8 用默认 `CST-8`。POSIX 的符号方向与普通 UTC 偏移相反。 |
| `ntpServer`、`ntpBackup` | 常用 NTP 主机名。设备首次启动要成功取得网络时间，HTTPS 才能检查证书有效期。 |
| `apiTimeoutMs`、`connectTimeoutMs` | 模型和待办接口共用这两个超时设置，默认分别为 20 秒等待单次 HTTP 读操作和 7 秒连接。 |
| `maxTokens`、`requestJsonObject` | 默认请求最多 256 输出 token，system 提示给出 JSON 字段和示例。使用 DeepSeek 官方 API 时，固件自动启用 JSON Output 并关闭思考模式。其他服务商支持 `json_object` 时可开启 `requestJsonObject`，不支持 `max_tokens` 时将 `maxTokens` 设为 0。 |
| `foodPreferences`、`foodAvoid`、`foodBudgetYuan`、`foodMinutes` | 饮食偏好、忌口、人民币预算和可用分钟数。 |
| `exercisePreferences`、`exerciseEquipment`、`exerciseMinutes` | 运动偏好、有无器材及可用分钟数。 |
| `oledAddress` | OLED 的 I²C 地址，默认为 `0x3C`。 |
| `saveHistory` | 设为 `false` 可关闭读取与写入推荐记忆。 |
| `apiRootCa`、`todoRootCa` | 分别填写模型 API 和 TodoList 域名证书链的根 CA。启用学习模式时填写 `todoRootCa`，获取方法见下节。 |

字符串里的英文双引号写成 `\"`，反斜线写成 `\\`。保存私密的 `Config.h` 和配置后编译出的固件在本地即可。

接口直接使用 HTTPS POST，带 `Authorization: Bearer`。饮食期望 `{"result":"番茄鸡蛋面","reason":"清淡省时"}`，运动增加整数 `minutes`，学习期望 `{"id":1}`。三个模式都读取标准响应中的 `choices[0].message.content`。以服务商文档确认 API Base URL、模型名和 JSON 选项。部分反向代理会先重定向，填写最终 HTTPS 地址。

- [DeepSeek 的 Chat Completions 文档](https://api-docs.deepseek.com/api/create-chat-completion/)

## 3. 填写根 CA

1. 在浏览器正常打开 API 域名，查看有效的证书链和根证书颁发机构。有的 API 根路径返回 404，只要浏览器认可其 HTTPS 证书，即可查看证书链。
2. 从根 CA 颁发机构官网或操作系统受信任证书库导出对应根证书，选择 PEM / Base‑64 X.509。浏览器展示的域名证书和中间证书可以用来辨认签发链，配置应使用相应的可信根证书。
3. 用原始字符串替换 `apiRootCa` 的空值。保留实际 PEM 的头尾行和换行。下面是填空形状。

   ```cpp
   constexpr char apiRootCa[] = R"PEM(-----BEGIN CERTIFICATE-----
   在这里粘贴实际 PEM 的 Base64 内容
   -----END CERTIFICATE-----
   )PEM";
   ```

4. 对 todo-endfield 的域名重复一次，填入 `todoRootCa`。两个站点证书链一致时可使用同一个根 CA。采用私有 CA 的站点须使用你信任的私有根证书。

设备用 `WiFiClientSecure::setCACert()` 验证证书链和域名。排查时可用串口看 HTTPClient 状态码，也可在电脑用浏览器或正常校验的 curl 检查站点。证书签发链改变时，重新填入相符的根 CA 并烧录。

## 4. 编译与烧录

1. 打开 `AI_Decision_Button/AI_Decision_Button.ino`。Arduino 要求草图目录与入口文件同名。
2. 接入 USB 数据线，选择 **工具 → 开发板 → ESP32 Arduino → ESP32 Dev Module**。4 MB 板选择 **4MB (32Mb)**。分区使用 **Minimal SPIFFS (1.9MB APP with OTA/128KB SPIFFS)**。完整字库和 HTTPS 合计略大于默认分区，4 MB Flash 的硬件不变。
3. 选择对应串口，点击 **验证**，再点击 **上传**。上传速度可先用 115200。若一直显示 `Connecting...`，按住板上的 **BOOT**，连接成功开始写入后松开。
4. 首次启动看 OLED。屏幕依次进入联网、对时和等待决策。串口监视器设为 **115200**。确认运行后，可用 USB 充电器或带稳定 5 V 输出的 USB 电源供电。

可选命令行编译方式，在解压目录运行：

```bash
arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs AI_Decision_Button
```

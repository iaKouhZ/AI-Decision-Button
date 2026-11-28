#pragma once
#include <Arduino.h>

namespace Config {
// 复制为同目录的 Config.h，填好连接信息和文末的 HTTPS 根 CA 后烧录。

// Wi-Fi（2.4 GHz 或手机热点）
constexpr char wifiSsid[] = "";     // Wi-Fi 名称
constexpr char wifiPassword[] = ""; // Wi-Fi 密码

// 大模型 API（饮食、运动、学习共用）
constexpr char apiBaseUrl[] = ""; // 例如 https://api.example.com/v1，程序追加 /chat/completions
constexpr char apiKey[] = "";     // 服务商控制台生成的 API Key
constexpr char apiModel[] = "";   // 服务商给出的模型 ID

// TodoList（学习模式）
constexpr char todoFeedUrl[] = "";   // 完整接口地址，例如 https://todo.example.com/decision-feed.php
constexpr char todoReadToken[] = ""; // 网站为 decision-feed.php 设置的只读令牌

// 时间与请求选项（通常保留默认值）
constexpr char timeZone[] = "CST-8"; // POSIX TZ：中国大陆 / 台湾 UTC+8
constexpr char ntpServer[] = "pool.ntp.org";
constexpr char ntpBackup[] = "time.cloudflare.com";
constexpr uint16_t apiTimeoutMs = 20000;
constexpr uint16_t connectTimeoutMs = 7000;
constexpr unsigned int maxTokens = 256; // 设为 0 可省略 max_tokens 字段
constexpr bool requestJsonObject = false; // 服务商明确支持 response_format 时可开启

// 饮食偏好
constexpr char foodPreferences[] = "清淡、家常，可外食";
constexpr char foodAvoid[] = "香菜、重辣";
constexpr unsigned int foodBudgetYuan = 25;
constexpr unsigned int foodMinutes = 35;

// 运动偏好
constexpr char exercisePreferences[] = "喜欢低强度运动";
constexpr char exerciseEquipment[] = "运动鞋，室内无器材";
constexpr unsigned int exerciseMinutes = 30;

// 学习、屏幕与推荐记忆
constexpr uint8_t oledAddress = 0x3C; // I2C 7 位地址，部分屏幕为 0x3D
constexpr bool saveHistory = true;

// HTTPS 根 CA。首次接入时按 docs/setup.md 填写对应站点的 PEM 原始字符串。
constexpr char apiRootCa[] = "";  // 大模型 API 域名证书链的根 CA
constexpr char todoRootCa[] = ""; // TodoList 域名证书链的根 CA，学习模式使用
}

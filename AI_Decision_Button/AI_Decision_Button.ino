#include <U8g2lib.h>
#include <WiFi.h>
#include <Wire.h>
#include <time.h>

#include "Decision.h"
#include "Settings.h"

namespace {
constexpr uint8_t sdaPin = 21;
constexpr uint8_t sclPin = 22;
constexpr uint32_t debounceMs = 35;
constexpr uint32_t wifiWaitMs = 12000;
constexpr uint32_t ntpWaitMs = 10000;
constexpr uint32_t deadlineRefreshMs = 10000;
constexpr time_t earliestValidTime = 1704067200; // 2024-01-01 UTC

struct Button {
  Button(uint8_t gpio, Mode buttonMode) : pin(gpio), mode(buttonMode) {}

  uint8_t pin;
  Mode mode;
  bool rawPressed = false;
  bool stablePressed = false;
  uint32_t changedAt = 0;
};

// 多键同时有效时按数组顺序接受第一项。
Button buttons[] = {{32, Mode::Food}, {26, Mode::Exercise}, {27, Mode::Study}};
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, sclPin, sdaPin);

Recommendation studyResult;
uint32_t lastDeadlineRefresh = 0;
bool showingStudy = false;
String shownDeadline;

// 逐个读取 UTF-8 字符。遇到缺字或控制字符时显示 ? 或空格。
String nextGlyph(const String &text, size_t &offset) {
  const uint8_t first = text[offset++];
  if (first < 32 || first == 127) return " ";
  if (first < 128) return String(static_cast<char>(first));

  size_t extra = 0;
  uint32_t codepoint = 0;
  if (first >= 0xC2 && first <= 0xDF) {
    extra = 1;
    codepoint = first & 0x1F;
  } else if (first >= 0xE0 && first <= 0xEF) {
    extra = 2;
    codepoint = first & 0x0F;
  } else if (first >= 0xF0 && first <= 0xF4) {
    extra = 3;
    codepoint = first & 0x07;
  } else {
    return "?";
  }

  const size_t start = offset - 1;
  if (offset + extra > text.length()) return "?";
  for (size_t i = 0; i < extra; ++i) {
    const uint8_t next = text[offset];
    if ((next & 0xC0) != 0x80) return "?";
    codepoint = (codepoint << 6) | (next & 0x3F);
    ++offset;
  }

  if ((extra == 2 && codepoint < 0x800) || (codepoint >= 0xD800 && codepoint <= 0xDFFF) ||
      codepoint > 0xFFFF) return "?";

  String glyph = text.substring(start, offset);
  return u8g2_IsGlyph(oled.getU8g2(), static_cast<uint16_t>(codepoint)) ? glyph : "?";
}

String nextLine(const String &text, size_t &offset, bool lastLine) {
  constexpr unsigned int maxWidth = 127;
  String line;
  while (offset < text.length()) {
    const size_t before = offset;
    const String glyph = nextGlyph(text, offset);
    const String candidate = line + glyph;
    if (oled.getUTF8Width(candidate.c_str()) > maxWidth) {
      offset = before;
      break;
    }
    line = candidate;
  }

  if (lastLine && offset < text.length()) {
    while (!line.isEmpty() && oled.getUTF8Width((line + "...").c_str()) > maxWidth) {
      size_t last = line.length() - 1;
      while (last > 0 && (static_cast<uint8_t>(line[last]) & 0xC0) == 0x80) --last;
      line.remove(last);
    }
    line += "...";
  }
  return line;
}

void draw(const String &first, const String &second = "", const String &third = "",
          const String &fourth = "") {
  const String *lines[] = {&first, &second, &third, &fourth};
  const uint8_t baselines[] = {12, 27, 43, 59};
  oled.clearBuffer();
  for (size_t i = 0; i < 4; ++i) {
    size_t offset = 0;
    String line = nextLine(*lines[i], offset, true);
    oled.drawUTF8(0, baselines[i], line.c_str());
  }
  oled.sendBuffer();
}

String deadlineText(time_t due) {
  const int64_t remaining = due - time(nullptr);
  if (remaining < 0) return "已逾期";
  const unsigned long hours = remaining / 3600;
  return String(hours / 24) + "天" + String(hours % 24) + "小时后截止";
}

void drawStudy() {
  const String deadline = deadlineText(studyResult.deadline);
  if (shownDeadline == deadline) return;
  shownDeadline = deadline;
  draw(modeTitle(Mode::Study), studyResult.title, studyResult.subtitle, deadline);
}

void drawRecommendation(Mode mode, const Recommendation &result) {
  if (mode == Mode::Study) {
    studyResult = result;
    showingStudy = true;
    shownDeadline = "";
    lastDeadlineRefresh = millis();
    drawStudy();
    return;
  }

  size_t offset = 0;
  if (mode == Mode::Exercise) {
    draw(modeTitle(mode), result.title, result.subtitle, nextLine(result.reason, offset, true));
    return;
  }
  const String reasonFirst = nextLine(result.reason, offset, false);
  const String reasonSecond = nextLine(result.reason, offset, true);
  draw(modeTitle(mode), result.title, reasonFirst, reasonSecond);
}

bool prepareNetwork() {
  if (!Config::wifiSsid[0]) {
    Serial.println("[network] Wi-Fi is not configured");
    draw("请配置无线网络");
    return false;
  }

  if (WiFi.status() != WL_CONNECTED) {
    draw("正在连接网络");
    WiFi.begin(Config::wifiSsid, Config::wifiPassword);
    const uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < wifiWaitMs) delay(100);
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("[network] Wi-Fi connection failed");
      draw("网络连接失败", "按任意键重试");
      return false;
    }
  }

  if (time(nullptr) < earliestValidTime) {
    draw("正在同步时间");
    configTzTime(Config::timeZone, Config::ntpServer, Config::ntpBackup);
    const uint32_t start = millis();
    while (time(nullptr) < earliestValidTime && millis() - start < ntpWaitMs) delay(100);
    if (time(nullptr) < earliestValidTime) {
      Serial.println("[network] Time sync failed");
      draw("时间同步失败", "按任意键重试");
      return false;
    }
  }

  return true;
}

void handlePress(Mode mode) {
  showingStudy = false;

  if (!prepareNetwork()) return;
  draw(mode == Mode::Study ? "正在读取待办" : "AI正在思考");

  int httpStatus = 0;
  Recommendation result;
  if (const char *error = recommend(mode, result, httpStatus)) {
    // 状态码有助于排查，响应正文和配置不写入串口。
    Serial.printf("[decision] %s\n", error);
    if (httpStatus > 0 && httpStatus != 200) {
      Serial.printf("HTTP %d\n", httpStatus);
      draw(error, "HTTP " + String(httpStatus), "按键重试");
    } else if (httpStatus < 0) {
      Serial.printf("HTTPClient %d\n", httpStatus);
      draw(error, "按键重试");
    } else {
      draw(error);
    }
    return;
  }
  Serial.println("[decision] Recommendation ready");
  drawRecommendation(mode, result);
}

void resetButtonStates(bool reportState) {
  const uint32_t now = millis();
  // 启动或请求结束时，已经按住的键须先松开，再按一次才触发。
  for (Button &button : buttons) {
    button.rawPressed = digitalRead(button.pin) == LOW;
    button.stablePressed = button.rawPressed;
    button.changedAt = now;
    if (reportState) {
      Serial.printf("[button] GPIO%u initial %s\n",
                    static_cast<unsigned>(button.pin), button.rawPressed ? "LOW" : "HIGH");
    }
  }
}

void checkButtons() {
  const uint32_t now = millis();
  for (Button &button : buttons) {
    const bool pressed = digitalRead(button.pin) == LOW;
    if (pressed != button.rawPressed) {
      button.rawPressed = pressed;
      button.changedAt = now;
    }
    if (pressed != button.stablePressed && now - button.changedAt >= debounceMs) {
      button.stablePressed = pressed;
      Serial.printf("[button] GPIO%u %s\n",
                    static_cast<unsigned>(button.pin), pressed ? "LOW (pressed)" : "HIGH (released)");
      if (pressed) {
        handlePress(button.mode);
        resetButtonStates(false);
        return;
      }
    }
  }
}
}

void setup() {
  Serial.begin(115200);
  Serial.println("[boot] AI Decision Button");
  for (const Button &button : buttons) pinMode(button.pin, INPUT_PULLUP);

  oled.setI2CAddress(Config::oledAddress << 1);
  oled.setBusClock(100000);
  oled.begin();
  oled.setFont(u8g2_font_wqy12_t_gb2312);
  if (prepareNetwork()) draw("等待决策");
  resetButtonStates(true);
}

void loop() {
  checkButtons();
  if (showingStudy && millis() - lastDeadlineRefresh >= deadlineRefreshMs) {
    lastDeadlineRefresh = millis();
    drawStudy();
  }
  delay(5);
}

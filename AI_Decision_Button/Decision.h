#pragma once

#include <Arduino.h>
#include <time.h>

enum class Mode : uint8_t { Food, Exercise, Study };

struct Recommendation {
  String title;
  String subtitle;
  String reason;
  time_t deadline = 0;
};

// 成功返回 nullptr，失败返回适合 OLED 的简短提示。
const char *recommend(Mode mode, Recommendation &result, int &httpStatus);
const char *modeTitle(Mode mode);

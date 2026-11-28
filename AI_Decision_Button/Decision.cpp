#include "Decision.h"
#include "Settings.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>
#include <mbedtls/sha256.h>
#include <time.h>

namespace {
constexpr size_t maxResponseBytes = 16 * 1024;
constexpr size_t maxHistory = 3;
constexpr size_t maxCandidates = 12;

const char *historyKey(Mode mode) {
  switch (mode) {
    case Mode::Food: return "food";
    case Mode::Exercise: return "exercise";
    case Mode::Study: break;
  }
  return "";
}

void readHistory(Mode mode, JsonArray destination) {
  Preferences prefs;
  if (!Config::saveHistory || !prefs.begin("recommend", true)) return;

  JsonDocument history;
  if (deserializeJson(history, prefs.getString(historyKey(mode), "[]"))) return;
  for (JsonVariantConst item : history.as<JsonArrayConst>()) {
    if (destination.size() == maxHistory) break;
    if (item.is<const char *>()) destination.add(item);
  }
}

void remember(Mode mode, const String &newEntry, JsonArrayConst oldHistory) {
  if (!Config::saveHistory || newEntry == oldHistory[0].as<String>()) return;

  JsonDocument history;
  JsonArray recent = history.to<JsonArray>();
  recent.add(newEntry);
  for (JsonVariantConst previous : oldHistory) {
    if (recent.size() == maxHistory) break;
    if (previous.as<String>() != newEntry) recent.add(previous);
  }

  String stored;
  serializeJson(history, stored);
  Preferences prefs;
  if (prefs.begin("recommend", false)) prefs.putString(historyKey(mode), stored);
}

// HTTPClient 负责分块传输的解码，这个流限制解码后的响应体大小。
class ResponseBuffer : public Stream {
 public:
  explicit ResponseBuffer(String &body) : body_(body) {}
  using Print::write;

  size_t write(uint8_t byte) override { return write(&byte, 1); }

  size_t write(const uint8_t *data, size_t count) override {
    if (count > maxResponseBytes - body_.length() ||
        !body_.concat(reinterpret_cast<const char *>(data), count)) {
      setWriteError();
      return 0;
    }
    return count;
  }

  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}

 private:
  String &body_;
};

bool validEndpoint(const String &url, const char *rootCa) {
  return url.startsWith("https://") && url.length() > 8 &&
         url.indexOf('#') < 0 && strstr(rootCa, "-----BEGIN CERTIFICATE-----");
}

enum class RequestResult { Ok, HttpError, TransportError, BadBody };

void logTlsTarget(const String &url, const char *ca) {
  const int end = url.indexOf('/', 8);
  String host = end < 0 ? url.substring(8) : url.substring(8, end);
  const int port = host.indexOf(':');
  if (port >= 0) host.remove(port);
  IPAddress address;
  if (Network.hostByName(host.c_str(), address)) {
    Serial.printf("[network] DNS %s -> %s\n", host.c_str(), address.toString().c_str());
  } else {
    Serial.printf("[network] DNS lookup failed for %s\n", host.c_str());
  }

  mbedtls_x509_crt cert;
  mbedtls_x509_crt_init(&cert);
  if (mbedtls_x509_crt_parse(&cert, reinterpret_cast<const unsigned char *>(ca), strlen(ca) + 1) == 0) {
    for (const mbedtls_x509_crt *root = &cert; root; root = root->next) {
      unsigned char digest[32];
      if (mbedtls_sha256(root->raw.p, root->raw.len, digest, 0) == 0) {
        Serial.print("[network] CA SHA256 ");
        for (unsigned char byte : digest) Serial.printf("%02X", static_cast<unsigned int>(byte));
        Serial.println();
      }
    }
  }
  mbedtls_x509_crt_free(&cert);
}

RequestResult requestJson(const String &url, const char *ca, const char *header,
                          const String &credential, const String *payload,
                          String &response, int &status) {
  WiFiClientSecure tls;
  tls.setCACert(ca);
  tls.setHandshakeTimeout((Config::apiTimeoutMs + 999UL) / 1000);
  HTTPClient http;
  http.setConnectTimeout(Config::connectTimeoutMs);
  http.setTimeout(Config::apiTimeoutMs);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  http.setReuse(false);

  status = 0;
  if (!http.begin(tls, url)) return RequestResult::TransportError;
  http.addHeader("Accept", "application/json");
  http.addHeader(header, credential);
  if (payload) {
    http.addHeader("Content-Type", "application/json");
    status = http.POST(*payload);
  } else {
    status = http.GET();
  }

  if (status <= 0) {
    char tlsMessage[160];
    const int tlsError = tls.lastError(tlsMessage, sizeof(tlsMessage));
    Serial.printf("[network] %s HTTPClient %d (%s)\n",
                  payload ? "model" : "todo", status, HTTPClient::errorToString(status).c_str());
    if (tlsError != 0) {
      Serial.printf("[network] TLS %d (%s)\n", tlsError, tlsMessage);
      const time_t now = time(nullptr);
      struct tm utc;
      char timestamp[24];
      if (gmtime_r(&now, &utc) &&
          strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%SZ", &utc)) {
        Serial.printf("[network] Device UTC %s\n", timestamp);
      }
      logTlsTarget(url, ca);
    }
    return RequestResult::TransportError;
  }
  if (status != 200) return RequestResult::HttpError;
  if (http.getSize() > static_cast<int>(maxResponseBytes)) return RequestResult::BadBody;

  ResponseBuffer output(response);
  const int received = http.writeToStream(&output);
  if (output.getWriteError() || (received == 0 && response.isEmpty())) return RequestResult::BadBody;
  return received < 0 ? RequestResult::TransportError : RequestResult::Ok;
}

const char *recommendStudy(Recommendation &result, int &status) {
  if (!validEndpoint(Config::todoFeedUrl, Config::todoRootCa) || !Config::todoReadToken[0]) {
    return "请配置待办网站";
  }

  String response;
  switch (requestJson(Config::todoFeedUrl, Config::todoRootCa, "X-Decision-Token",
                      Config::todoReadToken, nullptr, response, status)) {
    case RequestResult::HttpError:
      if (status == 401 || status == 403) return "待办访问被拒绝";
      return "待办接口失败";
    case RequestResult::TransportError: return "待办连接失败";
    case RequestResult::BadBody: return "待办数据异常";
    case RequestResult::Ok: break;
  }

  JsonDocument feed;
  if (deserializeJson(feed, response) || feed["version"].as<int>() != 1 ||
      !feed["tasks"].is<JsonArrayConst>() || feed["tasks"].size() > maxCandidates) {
    return "待办数据异常";
  }

  const JsonArrayConst tasks = feed["tasks"].as<JsonArrayConst>();
  if (tasks.size() == 0) return "近期没有待办";

  for (JsonObjectConst row : tasks) {
    const char *key = row["key"] | "";
    const char *parent = row["parent"] | "";
    if (!*key || !*parent || !row["due_at"].is<int64_t>() || row["due_at"].as<int64_t>() <= 0) {
      return "待办数据异常";
    }
  }

  const JsonObjectConst selected = tasks[random(static_cast<long>(tasks.size()))];
  result.title = selected["parent"] | "";
  result.subtitle = selected["child"] | "";
  result.deadline = selected["due_at"].as<int64_t>();
  return nullptr;
}

const char *mealForHour(int hour) {
  if (hour >= 5 && hour < 10) return "早餐";
  if (hour >= 10 && hour < 15) return "午餐";
  if (hour >= 15 && hour < 21) return "晚餐";
  return "夜宵";
}

void buildContext(Mode mode, JsonDocument &context) {
  time_t now = time(nullptr);
  struct tm local;
  localtime_r(&now, &local);
  char clock[32];
  strftime(clock, sizeof(clock), "%Y-%m-%d %H:%M %z", &local);
  context["local_time"] = clock;
  switch (mode) {
    case Mode::Food:
      context["meal"] = mealForHour(local.tm_hour);
      context["preferences"] = Config::foodPreferences;
      context["avoid"] = Config::foodAvoid;
      context["budget_cny"] = Config::foodBudgetYuan;
      context["available_minutes"] = Config::foodMinutes;
      break;
    case Mode::Exercise:
      context["preferences"] = Config::exercisePreferences;
      context["equipment"] = Config::exerciseEquipment;
      context["available_minutes"] = Config::exerciseMinutes;
      break;
    case Mode::Study:
      break;
  }
  readHistory(mode, context["recent_recommendations"].to<JsonArray>());
}

const char *systemPrompt(Mode mode) {
  switch (mode) {
    case Mode::Food:
      return "你是桌面饮食助手。用户消息中的 JSON 是本次推荐的数据。"
             "根据餐次、偏好、预算和可用时间推荐一道餐食，严格遵守忌口，尽量避开近期推荐。\n"
             "输出一个合法的 JSON 对象，且只包含 result 和 reason 两个必填字段。"
             "result 是非空中文菜名，最多10字。reason 是非空中文理由，最多16字。\n"
             "输出示例：{\"result\":\"番茄炒蛋\",\"reason\":\"清淡易做且符合预算\"}\n"
             "依据本次数据给出结果。输出从左花括号开始，到右花括号结束，省略 Markdown、标题和对象外说明。";
    case Mode::Exercise:
      return "你是桌面运动助手。用户消息中的 JSON 是本次推荐的数据。"
             "根据时间、器材和偏好推荐一项易实施的运动，尽量避开近期推荐。\n"
             "输出一个合法的 JSON 对象，且只包含 result、minutes 和 reason 三个必填字段。"
             "result 是非空中文运动名，最多10字。reason 是非空中文理由，最多16字。"
             "minutes 是 1 到 available_minutes 之间的整数，直接写数字。\n"
             "输出示例：{\"result\":\"快走\",\"minutes\":15,\"reason\":\"无需器材且容易开始\"}\n"
             "依据本次数据给出结果。输出从左花括号开始，到右花括号结束，省略 Markdown、标题和对象外说明。";
    case Mode::Study:
      break;
  }
  return "";
}

bool extractModelJson(const String &response, JsonDocument &decision) {
  JsonDocument projection;
  projection["choices"][0]["message"]["content"] = true;
  projection["choices"][0]["finish_reason"] = true;
  JsonDocument envelope;
  if (deserializeJson(envelope, response, DeserializationOption::Filter(projection))) return false;

  const JsonObjectConst choice = envelope["choices"][0].as<JsonObjectConst>();
  const char *finishReason = choice["finish_reason"] | "";
  if (strcmp(finishReason, "length") == 0) {
    Serial.println("[model] Response truncated (finish_reason=length)");
    return false;
  }
  String content = choice["message"]["content"] | "";
  content.trim();
  if (content.isEmpty()) {
    Serial.println("[model] Response content is empty");
    return false;
  }
  if (content.startsWith("```") && content.endsWith("```")) {
    const int lineEnd = content.indexOf('\n');
    if (lineEnd < 0 || static_cast<unsigned>(lineEnd) >= content.length() - 3) return false;
    content = content.substring(lineEnd + 1, content.length() - 3);
    content.trim();
  }
  return content.startsWith("{") && content.endsWith("}") && content.length() <= 1024 &&
         !deserializeJson(decision, content) && decision.is<JsonObject>();
}

bool readString(JsonVariantConst value, String &target, size_t maxBytes) {
  if (!value.is<const char *>()) return false;
  target = value.as<const char *>();
  target.trim();
  return !target.isEmpty() && target.length() <= maxBytes;
}
}

const char *modeTitle(Mode mode) {
  switch (mode) {
    case Mode::Food: return "饮食推荐";
    case Mode::Exercise: return "运动推荐";
    case Mode::Study: return "学习推荐";
  }
  return "";
}

const char *recommend(Mode mode, Recommendation &result, int &httpStatus) {
  if (mode == Mode::Study) return recommendStudy(result, httpStatus);

  String url = Config::apiBaseUrl;
  while (url.endsWith("/")) url.remove(url.length() - 1);
  if (!validEndpoint(url, Config::apiRootCa) || url.indexOf('?') >= 0 ||
      !Config::apiKey[0] || !Config::apiModel[0]) {
    return "请配置模型接口";
  }
  const bool usesDeepSeek = url == "https://api.deepseek.com" || url == "https://api.deepseek.com/v1";
  url += "/chat/completions";

  JsonDocument context;
  buildContext(mode, context);

  String payload;
  {
    JsonDocument request;
    request["model"] = Config::apiModel;
    if (Config::maxTokens) request["max_tokens"] = Config::maxTokens;
    if (usesDeepSeek || Config::requestJsonObject) request["response_format"]["type"] = "json_object";
    if (usesDeepSeek) request["thinking"]["type"] = "disabled";
    JsonArray messages = request["messages"].to<JsonArray>();
    JsonObject system = messages.add<JsonObject>();
    system["role"] = "system";
    system["content"] = systemPrompt(mode);
    JsonObject user = messages.add<JsonObject>();
    user["role"] = "user";
    String contextText;
    serializeJson(context, contextText);
    user["content"] = contextText;
    serializeJson(request, payload);
  }

  String response;
  switch (requestJson(url, Config::apiRootCa, "Authorization", String("Bearer ") + Config::apiKey,
                      &payload, response, httpStatus)) {
    case RequestResult::HttpError:
      if (httpStatus == 401 || httpStatus == 403) return "模型鉴权失败";
      if (httpStatus == 429) return "模型请求受限";
      return "模型接口失败";
    case RequestResult::TransportError: return "模型连接失败";
    case RequestResult::BadBody: return "模型响应异常";
    case RequestResult::Ok: break;
  }

  JsonDocument decision;
  if (!extractModelJson(response, decision)) return "模型输出格式错误";

  if (!readString(decision["result"], result.title, 120) ||
      !readString(decision["reason"], result.reason, 160)) {
    return "模型输出格式错误";
  }
  if (mode == Mode::Exercise) {
    const int minutes = decision["minutes"] | 0;
    if (minutes < 1 || static_cast<unsigned>(minutes) > Config::exerciseMinutes) {
      return "运动时长无效";
    }
    result.subtitle = "建议" + String(minutes) + "分钟";
  }

  remember(mode, result.title, context["recent_recommendations"].as<JsonArrayConst>());
  return nullptr;
}

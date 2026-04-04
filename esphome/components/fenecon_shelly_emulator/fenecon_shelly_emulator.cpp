#include "fenecon_shelly_emulator.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/log.h"

namespace esphome {
namespace fenecon_shelly_emulator {

static const char *const TAG = "fenecon_shelly_emulator";

void FeneconShellyEmulator::setup() {
  this->tracked_minute_ = millis() / 60000UL;

  if (this->power_sensor_ != nullptr) {
    this->power_sensor_->add_on_state_callback([this](float state) {
      this->last_power_w_ = state;
      this->last_power_update_ms_ = millis();
    });
  }

  if (this->energy_sensor_ != nullptr) {
    this->energy_sensor_->add_on_state_callback([this](float state) {
      // We only receive a cumulative energy total from HA. The Shelly API also
      // exposes minute buckets, so we rebuild those incrementally from deltas.
      this->update_minute_buckets_(state);
      this->last_energy_wh_ = state;
      this->last_energy_update_ms_ = millis();
    });
  }

#if defined(USE_ESP32_VARIANT_ESP32C3)
  temperature_sensor_config_t temp_sensor_config = {};
  temp_sensor_config.range_min = 20;
  temp_sensor_config.range_max = 100;
  if (temperature_sensor_install(&temp_sensor_config, &this->temperature_sensor_handle_) == ESP_OK &&
      temperature_sensor_enable(this->temperature_sensor_handle_) == ESP_OK) {
    this->temperature_sensor_ready_ = true;
  } else {
    ESP_LOGW(TAG, "CPU temperature sensor could not be initialized, falling back to a static value");
  }
#endif
  ESP_LOGI(TAG, "Shelly emulator initialized, waiting for WiFi before starting HTTP servers");
}

void FeneconShellyEmulator::loop() {
  this->ensure_minute_window_();
#ifdef USE_ESP32
  const bool sta_connected =
      wifi::global_wifi_component != nullptr && wifi::global_wifi_component->is_connected();

  if (!this->servers_started_ && sta_connected) {
    // Captive portal owns the AP-mode web stack. We only expose the Shelly API
    // once ESPHome confirms that the node is online as a normal STA client.
    this->api_server_ = std::make_unique<WebServer>(80);
    this->setup_api_routes_();
    this->api_server_->begin();

    this->servers_started_ = true;
    ESP_LOGI(TAG, "Shelly emulator HTTP server started on port 80");
  }
  if (this->servers_started_ && !sta_connected) {
    this->api_server_.reset();
    this->servers_started_ = false;
    ESP_LOGI(TAG, "Shelly emulator HTTP server stopped because STA connection is no longer active");
  }
  if (this->api_server_ != nullptr) {
    this->api_server_->handleClient();
  }
#endif
}

void FeneconShellyEmulator::dump_config() {
  ESP_LOGCONFIG(TAG, "FENECON Shelly Emulator:");
  ESP_LOGCONFIG(TAG, "  Device name: %s", this->device_name_.c_str());
  ESP_LOGCONFIG(TAG, "  Model: %s", this->model_.c_str());
  ESP_LOGCONFIG(TAG, "  App: %s", this->app_.c_str());
  ESP_LOGCONFIG(TAG, "  Firmware version: %s", this->firmware_version_.c_str());
  ESP_LOGCONFIG(TAG, "  API timeout: %u s", this->timeout_seconds_);
  ESP_LOGCONFIG(TAG, "  Overpower limit: %.0f W", this->overpower_limit_w_);
  ESP_LOGCONFIG(TAG, "  MAC override: %s", this->mac_override_.empty() ? "<hardware MAC>" : this->mac_override_.c_str());
}

void FeneconShellyEmulator::setup_api_routes_() {
#ifdef USE_ESP32
  this->api_server_->on("/", HTTP_GET, [this]() {
    ESP_LOGD(TAG, "HTTP GET /");
    this->api_server_->send(200, "text/html", this->build_status_page_html_().c_str());
  });

  this->api_server_->on("/shelly", HTTP_GET, [this]() {
    ESP_LOGD(TAG, "HTTP GET /shelly");
    this->api_server_->send(200, "application/json", this->build_shelly_info_json_().c_str());
  });

  this->api_server_->on("/status", HTTP_GET, [this]() {
    ESP_LOGD(TAG, "HTTP GET /status");
    this->api_server_->send(200, "application/json", this->build_legacy_status_json_().c_str());
  });

  this->api_server_->on("/meter/0", HTTP_GET, [this]() {
    ESP_LOGD(TAG, "HTTP GET /meter/0");
    this->api_server_->send(200, "application/json", this->build_meter_json_().c_str());
  });

  this->api_server_->on("/relay/0", HTTP_GET, [this]() {
    ESP_LOGD(TAG, "HTTP GET /relay/0");
    this->api_server_->send(200, "application/json", this->build_relay_json_().c_str());
  });

  this->api_server_->on("/rpc/Shelly.GetDeviceInfo", HTTP_GET, [this]() {
    ESP_LOGD(TAG, "HTTP GET /rpc/Shelly.GetDeviceInfo");
    this->api_server_->send(200, "application/json", this->build_device_info_json_().c_str());
  });

  this->api_server_->on("/rpc/Shelly.GetStatus", HTTP_GET, [this]() {
    ESP_LOGD(TAG, "HTTP GET /rpc/Shelly.GetStatus");
    this->api_server_->send(200, "application/json", this->build_shelly_status_json_().c_str());
  });

  this->api_server_->on("/rpc/Switch.GetStatus", HTTP_GET, [this]() {
    ESP_LOGD(TAG, "HTTP GET /rpc/Switch.GetStatus");
    this->api_server_->send(200, "application/json", this->build_switch_status_json_().c_str());
  });

  this->api_server_->onNotFound([this]() {
    ESP_LOGD(TAG, "HTTP %s %s -> 404", this->api_server_->method() == HTTP_GET ? "GET" : "OTHER", this->api_server_->uri().c_str());
    this->api_server_->send(404, "application/json", "{\"error\":\"not_found\"}");
  });
#endif
}

void FeneconShellyEmulator::update_minute_buckets_(float current_energy_wh) {
  this->ensure_minute_window_();
  if (std::isnan(current_energy_wh)) {
    return;
  }
  if (!std::isnan(this->previous_energy_wh_) && current_energy_wh >= this->previous_energy_wh_) {
    const float delta_wh = current_energy_wh - this->previous_energy_wh_;
    this->minute_buckets_wmin_[2] += delta_wh * 60.0f;
  }
  this->previous_energy_wh_ = current_energy_wh;
}

void FeneconShellyEmulator::ensure_minute_window_() {
  const uint32_t now_minute = millis() / 60000UL;
  while (this->tracked_minute_ < now_minute) {
    this->minute_buckets_wmin_[0] = this->minute_buckets_wmin_[1];
    this->minute_buckets_wmin_[1] = this->minute_buckets_wmin_[2];
    this->minute_buckets_wmin_[2] = 0.0f;
    this->tracked_minute_++;
  }
}

bool FeneconShellyEmulator::power_is_fresh_() const {
  const uint32_t now = millis();
  return this->last_power_update_ms_ > 0 && (now - this->last_power_update_ms_) <= this->timeout_seconds_ * 1000UL;
}

bool FeneconShellyEmulator::energy_is_fresh_() const {
  const uint32_t now = millis();
  return this->last_energy_update_ms_ > 0 && (now - this->last_energy_update_ms_) <= this->timeout_seconds_ * 1000UL;
}

bool FeneconShellyEmulator::inputs_are_fresh_() const {
  return this->power_is_fresh_() && this->energy_is_fresh_();
}

bool FeneconShellyEmulator::has_valid_power_() const { return !std::isnan(this->last_power_w_); }

bool FeneconShellyEmulator::has_valid_energy_() const { return !std::isnan(this->last_energy_wh_); }

std::string FeneconShellyEmulator::device_id_() const { return "shellyplugsg3-" + this->mac_nocolon_(); }

std::string FeneconShellyEmulator::normalized_mac_(const std::string &raw_mac) const {
  std::string mac = raw_mac;
  mac.erase(std::remove(mac.begin(), mac.end(), ':'), mac.end());
  mac.erase(std::remove(mac.begin(), mac.end(), '-'), mac.end());
  for (auto &ch : mac) {
    ch = static_cast<char>(toupper(ch));
  }
  return mac;
}

std::string FeneconShellyEmulator::mac_nocolon_() const {
  // Hardware MAC is the safest default for a physical ESP32 emulator because it
  // is unique and stable. YAML override remains available for users who need a
  // fixed synthetic Shelly identity across hardware swaps.
  if (!this->mac_override_.empty()) {
    return this->normalized_mac_(this->mac_override_);
  }
#ifdef USE_ESP32
  uint8_t mac[6] = {0, 0, 0, 0, 0, 0};
  if (esp_efuse_mac_get_default(mac) == ESP_OK) {
    char buffer[13];
    std::snprintf(buffer, sizeof(buffer), "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return buffer;
  }
  ESP_LOGW(TAG, "Could not read hardware MAC from eFuse, falling back to zeros");
  return "000000000000";
#else
  return "E86BEAE6CAFE";
#endif
}

std::string FeneconShellyEmulator::sta_ip_() const {
#ifdef USE_ESP32
  const std::string ip = WiFi.localIP().toString().c_str();
  // On the ESP32-C3 we repeatedly observed WiFi.localIP() returning 0.0.0.0
  // even while the node was reachable. Returning an empty string is safer than
  // advertising a known-bad address to clients that may validate the field.
  return ip == "0.0.0.0" ? "" : ip;
#else
  return "";
#endif
}

uint32_t FeneconShellyEmulator::uptime_seconds_() const { return millis() / 1000UL; }

uint32_t FeneconShellyEmulator::unix_time_() const {
  // We do not have an RTC or a real time source yet. Keep these fields
  // consistent and explicitly uptime-based until a proper wall-clock source is
  // introduced.
  return this->uptime_seconds_();
}

std::string FeneconShellyEmulator::time_string_() const {
  const uint32_t uptime = this->uptime_seconds_();
  const uint32_t hours = (uptime / 3600UL) % 24UL;
  const uint32_t minutes = (uptime / 60UL) % 60UL;
  char buffer[6];
  std::snprintf(buffer, sizeof(buffer), "%02lu:%02lu", static_cast<unsigned long>(hours),
                static_cast<unsigned long>(minutes));
  return buffer;
}

float FeneconShellyEmulator::chip_temperature_c_() const {
#if defined(USE_ESP32_VARIANT_ESP32C3)
  if (this->temperature_sensor_ready_ && this->temperature_sensor_handle_ != nullptr) {
    float temperature_c = 0.0f;
    if (temperature_sensor_get_celsius(this->temperature_sensor_handle_, &temperature_c) == ESP_OK) {
      return temperature_c;
    }
  }
#endif
  return 32.0f;
}

std::string FeneconShellyEmulator::build_shelly_info_json_() const {
  std::ostringstream os;
  os << "{"
     << "\"id\":" << json_string_(this->device_id_()) << ","
     << "\"mac\":" << json_string_(this->mac_nocolon_()) << ","
     << "\"model\":" << json_string_(this->model_) << ","
     << "\"gen\":3,"
     << "\"fw_id\":" << json_string_("esphome/" + this->firmware_version_) << ","
     << "\"ver\":" << json_string_(this->firmware_version_) << ","
     << "\"app\":" << json_string_(this->app_) << ","
     << "\"auth_en\":false,"
     << "\"auth_domain\":null"
     << "}";
  return os.str();
}

std::string FeneconShellyEmulator::build_device_info_json_() const { return this->build_shelly_info_json_(); }

std::string FeneconShellyEmulator::build_sys_status_json_() const {
  const uint32_t uptime = this->uptime_seconds_();
  const uint32_t unix_time = this->unix_time_();
  std::ostringstream os;
  os << "{"
     << "\"mac\":" << json_string_(this->mac_nocolon_()) << ","
     << "\"restart_required\":false,"
     << "\"time\":" << json_string_(this->time_string_()) << ","
     << "\"unixtime\":" << unix_time << ","
     << "\"last_sync_ts\":" << unix_time << ","
     << "\"uptime\":" << uptime << ","
     << "\"ram_size\":262144,"
     << "\"ram_free\":180224,"
     << "\"fs_size\":524288,"
     << "\"fs_free\":393216,"
     << "\"cfg_rev\":1,"
     << "\"kvs_rev\":1,"
     << "\"schedule_rev\":0,"
     << "\"webhook_rev\":0,"
     << "\"btrelay_rev\":0,"
     << "\"available_updates\":{}"
     << "}";
  return os.str();
}

std::string FeneconShellyEmulator::build_wifi_status_json_() const {
  const std::string sta_ip = this->sta_ip_();
  std::ostringstream os;
  os << "{"
     << "\"sta_ip\":" << json_string_(sta_ip) << ","
     << "\"status\":\"got ip\","
     << "\"ssid\":" << json_string_(this->device_name_) << ","
     << "\"rssi\":-55,"
     << "\"bssid\":\"AA:BB:CC:DD:EE:FF\""
     << "}";
  return os.str();
}

std::string FeneconShellyEmulator::build_switch_status_json_() const {
  // Power and cumulative energy age differently in HA. A stale energy total
  // should not blank a still-fresh live power reading.
  const float power = this->power_is_fresh_() && this->has_valid_power_() ? this->last_power_w_ : 0.0f;
  const float energy = this->has_valid_energy_() ? this->last_energy_wh_ : 0.0f;
  const float current = power > 0.0f ? power / 230.0f : 0.0f;
  const uint32_t now_seconds = this->unix_time_();
  const float chip_temperature_c = this->chip_temperature_c_();

  std::ostringstream os;
  os << "{"
     << "\"id\":0,"
     << "\"source\":\"timer\","
     << "\"output\":true,"
     << "\"timer_started_at\":" << now_seconds << ","
     << "\"timer_duration\":60,"
     << "\"apower\":" << json_float_(power, 3) << ","
     << "\"voltage\":230.0,"
     << "\"current\":" << json_float_(current, 3) << ","
     << "\"pf\":1.0,"
     << "\"freq\":50.0,"
     << "\"aenergy\":{"
     << "\"total\":" << json_float_(energy, 3) << ","
     << "\"by_minute\":["
     << json_float_(this->minute_buckets_wmin_[0], 3) << ","
     << json_float_(this->minute_buckets_wmin_[1], 3) << ","
     << json_float_(this->minute_buckets_wmin_[2], 3) << "],"
     << "\"minute_ts\":" << now_seconds
     << "},"
     << "\"ret_aenergy\":{"
     << "\"total\":0,"
     << "\"by_minute\":[0.0,0.0,0.0],"
     << "\"minute_ts\":" << now_seconds
     << "},"
     << "\"temperature\":{"
     << "\"tC\":" << json_float_(chip_temperature_c, 1) << ","
     << "\"tF\":" << json_float_(chip_temperature_c * 9.0f / 5.0f + 32.0f, 1)
     << "}"
     << "}";
  return os.str();
}

std::string FeneconShellyEmulator::build_shelly_status_json_() const {
  std::ostringstream os;
  os << "{"
     << "\"ble\":{},"
     << "\"cloud\":{\"connected\":false},"
     << "\"sys\":" << this->build_sys_status_json_() << ","
     << "\"wifi\":" << this->build_wifi_status_json_() << ","
     << "\"mqtt\":{\"connected\":false},"
     << "\"ws\":{\"connected\":false},"
     << "\"switch:0\":" << this->build_switch_status_json_()
     << "}";
  return os.str();
}

std::string FeneconShellyEmulator::build_legacy_status_json_() const {
  const float chip_temperature_c = this->chip_temperature_c_();
  std::ostringstream os;
  os << "{"
     << "\"relays\":[" << this->build_relay_json_() << "],"
     << "\"meters\":[" << this->build_meter_json_() << "],"
     << "\"temperature\":" << json_float_(chip_temperature_c, 1) << ","
     << "\"overtemperature\":false,"
     << "\"tmp\":{\"tC\":" << json_float_(chip_temperature_c, 1) << ",\"tF\":"
     << json_float_(chip_temperature_c * 9.0f / 5.0f + 32.0f, 1) << ",\"is_valid\":true}"
     << "}";
  return os.str();
}

std::string FeneconShellyEmulator::build_meter_json_() const {
  const float power = this->power_is_fresh_() && this->has_valid_power_() ? this->last_power_w_ : 0.0f;
  const float energy = this->has_valid_energy_() ? this->last_energy_wh_ : 0.0f;
  std::ostringstream os;
  os << "{"
     << "\"power\":" << json_float_(power, 3) << ","
     << "\"overpower\":" << json_float_(this->overpower_limit_w_, 1) << ","
     << "\"is_valid\":true,"
     << "\"timestamp\":" << this->unix_time_() << ","
     << "\"counters\":["
     << json_float_(this->minute_buckets_wmin_[0], 3) << ","
     << json_float_(this->minute_buckets_wmin_[1], 3) << ","
     << json_float_(this->minute_buckets_wmin_[2], 3) << "],"
     << "\"total\":" << json_float_(energy * 60.0f, 3)
     << "}";
  return os.str();
}

std::string FeneconShellyEmulator::build_relay_json_() const {
  return "{\"ison\":true,\"has_timer\":false,\"timer_started\":0,\"timer_duration\":0,\"timer_remaining\":0,\"overpower\":false,\"source\":\"http\"}";
}

std::string FeneconShellyEmulator::build_status_page_html_() const {
#if defined(USE_ESP32_VARIANT_ESP32C3)
  const float chip_temperature_c = this->chip_temperature_c_();
#endif
  std::ostringstream os;
  os << "<!doctype html><html><head><meta charset='utf-8'><title>" << this->device_name_
     << "</title><style>body{font-family:Arial,sans-serif;margin:2rem;line-height:1.5}"
        "code{background:#f3f3f3;padding:0.2rem 0.4rem}pre{background:#111;color:#f7f7f7;padding:1rem;overflow:auto}"
        ".muted{color:#555}</style></head><body>";
  os << "<h1>" << this->device_name_ << "</h1>";
  os << "<p class='muted'>ESPHome-backed Shelly emulator for FENECON.<br>Reload page to update values.</p>";
  os << "<p><strong>Power:</strong> "
     << json_float_(this->power_is_fresh_() && this->has_valid_power_() ? this->last_power_w_ : 0.0f, 2) << " W</p>";
  os << "<p><strong>Energy total:</strong> " << json_float_(this->has_valid_energy_() ? this->last_energy_wh_ : 0.0f, 3)
     << " Wh</p>";
#if defined(USE_ESP32_VARIANT_ESP32C3)
  os << "<p><strong>CPU Temperature:</strong> " << json_float_(chip_temperature_c, 1) << "&deg;C</p>";
#endif
  os << "<p><strong>HA Data within last " << this->timeout_seconds_ << " sec:</strong> "
     << (this->inputs_are_fresh_() ? "yes" : "no") << "</p>";
  os << "<h2>Endpoints</h2><ul>"
     << "<li><code>/shelly</code></li>"
     << "<li><code>/rpc/Shelly.GetDeviceInfo</code></li>"
     << "<li><code>/rpc/Shelly.GetStatus</code></li>"
     << "</ul>";
  os << "</body></html>";
  return os.str();
}

std::string FeneconShellyEmulator::json_string_(const std::string &value) {
  std::string escaped = "\"";
  for (char ch : value) {
    if (ch == '"' || ch == '\\') {
      escaped.push_back('\\');
    }
    escaped.push_back(ch);
  }
  escaped.push_back('"');
  return escaped;
}

std::string FeneconShellyEmulator::json_float_(float value, int decimals) {
  if (std::isnan(value) || std::isinf(value)) {
    return "0";
  }
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, value);
  return buffer;
}

}  // namespace fenecon_shelly_emulator
}  // namespace esphome

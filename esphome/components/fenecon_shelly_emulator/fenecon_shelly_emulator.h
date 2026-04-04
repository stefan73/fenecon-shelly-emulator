#pragma once

#include <array>
#include <memory>
#include <string>

#include "esphome/components/sensor/sensor.h"
#include "esphome/core/component.h"

#ifdef USE_ESP32
#ifdef HTTP_ANY
#undef HTTP_ANY
#endif
#if defined(USE_ESP32_VARIANT_ESP32C3)
#include <driver/temperature_sensor.h>
#endif
#include <esp_mac.h>
#include <WebServer.h>
#include <WiFi.h>
#endif

namespace esphome {
namespace fenecon_shelly_emulator {

class FeneconShellyEmulator : public Component {
 public:
  void set_power_sensor(sensor::Sensor *sensor) { this->power_sensor_ = sensor; }
  void set_energy_sensor(sensor::Sensor *sensor) { this->energy_sensor_ = sensor; }
  void set_timeout_seconds(uint16_t timeout_seconds) { this->timeout_seconds_ = timeout_seconds; }
  void set_device_name(const std::string &device_name) { this->device_name_ = device_name; }
  void set_model(const std::string &model) { this->model_ = model; }
  void set_app(const std::string &app) { this->app_ = app; }
  void set_firmware_version(const std::string &firmware_version) { this->firmware_version_ = firmware_version; }
  void set_overpower_limit_w(float overpower_limit_w) { this->overpower_limit_w_ = overpower_limit_w; }
  void set_mac_override(const std::string &mac_override) { this->mac_override_ = mac_override; }

  void setup() override;
  void loop() override;
  void dump_config() override;

 protected:
  void setup_api_routes_();
  void update_minute_buckets_(float current_energy_wh);
  void ensure_minute_window_();
  bool power_is_fresh_() const;
  bool energy_is_fresh_() const;
  bool inputs_are_fresh_() const;
  bool has_valid_power_() const;
  bool has_valid_energy_() const;
  std::string device_id_() const;
  std::string normalized_mac_(const std::string &raw_mac) const;
  std::string mac_nocolon_() const;
  std::string sta_ip_() const;
  uint32_t uptime_seconds_() const;
  uint32_t unix_time_() const;
  std::string time_string_() const;
  float chip_temperature_c_() const;
  std::string build_shelly_info_json_() const;
  std::string build_device_info_json_() const;
  std::string build_sys_status_json_() const;
  std::string build_wifi_status_json_() const;
  std::string build_switch_status_json_() const;
  std::string build_shelly_status_json_() const;
  std::string build_legacy_status_json_() const;
  std::string build_meter_json_() const;
  std::string build_relay_json_() const;
  std::string build_status_page_html_() const;
  static std::string json_string_(const std::string &value);
  static std::string json_float_(float value, int decimals = 3);

  sensor::Sensor *power_sensor_{nullptr};
  sensor::Sensor *energy_sensor_{nullptr};

  uint16_t timeout_seconds_{120};
  std::string device_name_{"Virtual Plug S Gen3"};
  std::string model_{"S3PL-00112EU"};
  std::string app_{"PlugSG3"};
  std::string firmware_version_{"1.5.1"};
  float overpower_limit_w_{20000.0f};
  std::string mac_override_{};

  float last_power_w_{NAN};
  float last_energy_wh_{NAN};
  float previous_energy_wh_{NAN};
  uint32_t last_power_update_ms_{0};
  uint32_t last_energy_update_ms_{0};
  std::array<float, 3> minute_buckets_wmin_{{0.0f, 0.0f, 0.0f}};
  uint32_t tracked_minute_{0};

#ifdef USE_ESP32
  std::unique_ptr<WebServer> api_server_;
  bool servers_started_{false};
#if defined(USE_ESP32_VARIANT_ESP32C3)
  temperature_sensor_handle_t temperature_sensor_handle_{nullptr};
  bool temperature_sensor_ready_{false};
#endif
#endif
};

}  // namespace fenecon_shelly_emulator
}  // namespace esphome

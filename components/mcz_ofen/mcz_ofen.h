#pragma once
#include "esphome/core/component.h"
#include "esphome/components/datetime/time_entity.h"
#include "esphome/components/number/number.h"
#include "esphome/components/remote_transmitter/remote_transmitter.h"
#include "esphome/components/select/select.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/time/real_time_clock.h"
#include "mcz_logic.h"
#include <deque>

namespace esphome {
namespace mcz_ofen {

class MczOfen : public Component {
 public:
  void set_transmitter(remote_transmitter::RemoteTransmitterComponent *t) { this->tx_ = t; }
  void set_adresse(uint8_t a, uint8_t b, uint8_t c) { this->addr_[0] = a; this->addr_[1] = b; this->addr_[2] = c; }
  void set_temperature(sensor::Sensor *s) { this->temp_ = s; }
  void set_time(time::RealTimeClock *t) { this->time_ = t; }
  void set_mode_select(select::Select *s) { this->mode_ = s; }
  void set_stufe_number(number::Number *n) { this->stufe_ = n; }
  void set_luefter1_select(select::Select *s) { this->l1_ = s; }
  void set_luefter2_select(select::Select *s) { this->l2_ = s; }
  void set_soll_number(number::Number *n) { this->soll_ = n; }
  void set_timer_ein(datetime::TimeEntity *t) { this->timer_ein_ = t; }
  void set_timer_aus(datetime::TimeEntity *t) { this->timer_aus_ = t; }
  void set_last_sent_sensor(text_sensor::TextSensor *s) { this->last_sent_ = s; }
  void set_regelung_sensor(text_sensor::TextSensor *s) { this->regelung_ = s; }
  void set_timer_aktiv(switch_::Switch *s) { this->timer_aktiv_ = s; }
  void set_timer_start_select(select::Select *s) { this->timer_start_ = s; }
  void set_verlauf_sensor(text_sensor::TextSensor *s) { this->verlauf_ = s; }

  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::LATE; }

  // Knopf „Erneut senden“: aktuellen Zustand sofort 3× senden
  void resend() { this->pending_ = 3; this->next_send_ms_ = millis(); }

 protected:
  mcz::Settings read_settings_() const;
  void transmit_(const mcz::Packet &p);
  void publish_regelung_(const std::string &s);
  void check_timer_();
  void log_(const std::string &msg);            // Verlauf: neueste Zeile oben, max. VERLAUF_MAX

  remote_transmitter::RemoteTransmitterComponent *tx_{nullptr};
  sensor::Sensor *temp_{nullptr};
  time::RealTimeClock *time_{nullptr};
  select::Select *mode_{nullptr}, *l1_{nullptr}, *l2_{nullptr};
  number::Number *stufe_{nullptr}, *soll_{nullptr};
  datetime::TimeEntity *timer_ein_{nullptr}, *timer_aus_{nullptr};
  text_sensor::TextSensor *last_sent_{nullptr}, *regelung_{nullptr}, *verlauf_{nullptr};
  switch_::Switch *timer_aktiv_{nullptr};
  select::Select *timer_start_{nullptr};

  mcz::Packet wanted_{};
  bool have_wanted_{false};
  uint8_t pending_{0};            // noch zu sendende Wiederholungen
  uint32_t next_send_ms_{0};
  uint32_t last_tx_ms_{0};
  mcz::SendeBudget budget_;       // höchstens 300 Sendungen je Stunde
  bool budget_gemeldet_{false};
  uint32_t minute_{0};            // eigene Minutenzählung: übersteht den millis()-Überlauf nach 49,7 Tagen
  uint32_t minute_ms_{0};
  bool gestartet_{false};
  uint32_t last_tick_ms_{0};
  uint32_t last_auto_ms_{0};
  uint32_t last_temp_ms_{0};      // Zeitpunkt des letzten gültigen Messwerts
  float last_temp_{NAN};
  uint8_t auto_stufe_{3};         // Startwert wie die Originalfernbedienung
  mcz::Mode last_mode_{mcz::Mode::AUS};
  int last_min_{-1};              // Minute des letzten Ticks (-1 = noch keine gültige Uhrzeit)
  bool first_tick_{true};
  uint8_t addr_[3]{0, 0, 0};                  // Funkadresse aus ofen.yaml (adresse: !secret …)
  bool logged_mode_valid_{false};
  mcz::Mode logged_mode_{mcz::Mode::AUS};
  bool logged_timer_{false};
  std::deque<std::string> verlauf_zeilen_;
  std::string last_regelung_;
};

}  // namespace mcz_ofen
}  // namespace esphome

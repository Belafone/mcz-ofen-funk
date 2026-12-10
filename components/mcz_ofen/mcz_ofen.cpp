#include "mcz_ofen.h"
#include "esphome/core/log.h"

namespace esphome {
namespace mcz_ofen {

static const char *const TAG = "mcz_ofen";
static constexpr uint32_t START_DELAY_MS = 15000;     // Einstellungen + Uhrzeit nach dem Start abwarten
static constexpr uint32_t TICK_MS = 1000;
static constexpr uint32_t REPEAT_GAP_MS = 4000;       // Abstand der 3 Wiederholungen
static constexpr uint32_t MIN_GAP_MS = 3000;          // Leitplanke: nie schneller senden
static constexpr uint32_t REFRESH_MS = 10UL * 60 * 1000;
static constexpr uint32_t AUTO_STEP_MS = 60UL * 1000;
static constexpr uint32_t SENSOR_TIMEOUT_MS = 2UL * 60 * 1000;
static constexpr size_t VERLAUF_MAX = 8;              // nur im RAM, nach Neustart leer

static const char *const MODE_TXT[] = {"Aus", "Manuell", "Auto"};
static std::string fan_txt(uint8_t v) { return v == 0 ? "aus" : v == 6 ? "auto" : std::to_string(v); }
static std::string packet_txt(const mcz::Packet &p) {
  if (!(p.b[3] & 1)) return "aus";
  return "an, Stufe " + std::to_string(mcz::power(p)) + ", Lüfter " + fan_txt(mcz::fan(p)) + "/" +
         fan_txt(mcz::fan2(p));
}

void MczOfen::setup() {
  this->temp_->add_on_state_callback([this](float v) {
    if (!std::isnan(v)) {
      this->last_temp_ = v;
      this->last_temp_ms_ = millis();
    }
  });
}

void MczOfen::dump_config() {
  ESP_LOGCONFIG(TAG, "MCZ-Ofen: max. Stufe %u, 3x senden, Refresh %lu min", mcz::MAX_STUFE,
                (unsigned long) (REFRESH_MS / 60000));
}

mcz::Settings MczOfen::read_settings_() const {
  mcz::Settings s;
  auto idx = [](select::Select *sel, size_t def) -> size_t {
    auto i = sel->active_index();
    return i.has_value() ? *i : def;
  };
  s.mode = mcz::modeFromIndex(idx(this->mode_, 0));
  if (this->stufe_->has_state() && !std::isnan(this->stufe_->state)) s.stufe = (uint8_t) this->stufe_->state;
  s.l1 = (uint8_t) idx(this->l1_, mcz::FAN_AUTO);    // Optionen: aus,1..5,auto -> Index = Lüfterwert
  s.l2 = (uint8_t) idx(this->l2_, mcz::FAN_AUTO);
  if (this->soll_->has_state() && !std::isnan(this->soll_->state)) s.soll = this->soll_->state;
  return s;
}

void MczOfen::publish_regelung_(const std::string &s) {
  if (s != this->last_regelung_) {
    this->last_regelung_ = s;
    this->regelung_->publish_state(s);
    if (s.rfind("GESPERRT", 0) == 0 || s.rfind("FÜHLERFEHLER", 0) == 0) this->log_(s);
  }
}

void MczOfen::transmit_(const mcz::Packet &p) {
  if (const char *why = mcz::checkLimits(p)) {
    ESP_LOGW(TAG, "GESPERRT: %s", why);
    this->publish_regelung_(std::string("GESPERRT: ") + why);
    return;
  }
  static int32_t buf[1024];
  const int n = mcz::buildTransmission(p, buf, 1024);
  auto call = this->tx_->transmit();
  auto *data = call.get_data();
  data->reserve(n);
  for (int i = 0; i < n; i++) {
    if (buf[i] > 0) data->mark(buf[i]); else data->space(-buf[i]);
  }
  call.perform();
  this->last_tx_ms_ = millis();

  ESPTime now = this->time_->now();
  char zeit[8] = "--:--";
  if (now.is_valid()) snprintf(zeit, sizeof(zeit), "%02u:%02u", now.hour, now.minute);
  const std::string txt = std::string(zeit) + " " + packet_txt(p) + " (gesendet, keine Bestätigung)";
  // Adresse UND Prüfsumme maskiert: Logs landen gern in Fehlermeldungen und Bildschirmfotos, und aus
  // Nutzbytes + Prüfsumme ließe sich die Adresse weitgehend zurückrechnen.
  ESP_LOGI(TAG, "Gesendet: ** ** ** %02X %02X ** **", p.b[3], p.b[4]);
  this->last_sent_->publish_state(txt);
}

void MczOfen::log_(const std::string &msg) {
  ESPTime t = this->time_->now();
  char zeit[8] = "--:--";
  if (t.is_valid()) snprintf(zeit, sizeof(zeit), "%02u:%02u", t.hour, t.minute);
  ESP_LOGI(TAG, "Verlauf: %s", msg.c_str());
  this->verlauf_zeilen_.push_front(std::string(zeit) + " " + msg);
  while (this->verlauf_zeilen_.size() > VERLAUF_MAX) this->verlauf_zeilen_.pop_back();
  std::string all;
  for (const auto &z : this->verlauf_zeilen_) {
    if (!all.empty()) all += "\n";
    all += z;
  }
  this->verlauf_->publish_state(all);
}

// Timer = Zeitschaltuhr: zur Einschaltzeit Betriebsart auf „Start mit“, zur Ausschaltzeit auf Aus.
// Dazwischen entscheidet der Mensch. Verpasstes Aus wird nachgeholt, verpasstes Ein nie (mcz::timerEvent).
void MczOfen::check_timer_() {
  const bool aktiv = this->timer_aktiv_->state;
  if (aktiv != this->logged_timer_) {
    this->log_(aktiv ? "Timer eingeschaltet" : "Timer ausgeschaltet");
    this->logged_timer_ = aktiv;
  }
  ESPTime t = this->time_->now();
  if (!t.is_valid()) {
    this->last_min_ = -1;
    return;
  }
  const int now_min = t.hour * 60 + t.minute;
  const int prev = this->last_min_;
  this->last_min_ = now_min;
  if (!aktiv || now_min == prev) return;
  const int an = this->timer_ein_->hour * 60 + this->timer_ein_->minute;
  const int aus = this->timer_aus_->hour * 60 + this->timer_aus_->minute;
  const mcz::TimerEvent ev = mcz::timerEvent(prev, now_min, an, aus);
  if (ev == mcz::TimerEvent::KEINS) return;
  mcz::Mode ziel = mcz::Mode::AUS;
  if (ev == mcz::TimerEvent::EIN) {
    auto i = this->timer_start_->active_index();
    ziel = (i.has_value() && *i == 1) ? mcz::Mode::AUTO : mcz::Mode::MANUELL;   // Optionen: Manuell, Auto
  }
  this->log_(ev == mcz::TimerEvent::EIN ? std::string("Timer: an (") + MODE_TXT[(int) ziel] + ")" : "Timer: aus");
  this->logged_mode_ = ziel;                  // eigener Verlaufseintrag reicht, kein doppeltes „Betriebsart“
  this->logged_mode_valid_ = true;
  auto call = this->mode_->make_call();
  call.set_index((size_t) ziel);
  call.perform();
}

void MczOfen::loop() {
  const uint32_t now_ms = millis();
  if (!this->gestartet_) {                    // Startverzögerung nur einmal (nicht nach dem millis()-Überlauf)
    if (now_ms < START_DELAY_MS) return;
    this->gestartet_ = true;
  }
  if (now_ms - this->last_tick_ms_ < TICK_MS) return;
  this->last_tick_ms_ = now_ms;

  if (this->first_tick_) {
    this->first_tick_ = false;
    this->logged_timer_ = this->timer_aktiv_->state;   // wiederhergestellter Zustand ist kein Ereignis
    // Sicherheit (Gutachten Astra 09.12., #5): Ein Neustart schaltet den Ofen NIE ein. Der Flash hält
    // die Betriebsart bis zu 5 min alt (flash_write_interval) – nach Aus + Stromflackern stünde dort
    // noch „Manuell“ und der Ofen würde zünden. Deshalb immer Aus; „aus“ wird gleich gesendet.
    // Folge: auch ein Update per WLAN schaltet einen heizenden Ofen aus (im Zweifel aus).
    const auto gespeichert = this->mode_->active_index();
    const bool war_an = gespeichert.has_value() && *gespeichert != (size_t) mcz::Mode::AUS;
    this->log_(std::string("Neustart (Timer ") + (this->logged_timer_ ? "an" : "aus") +
               (war_an ? std::string(") – war ") + MODE_TXT[*gespeichert] + ", Sicherheit: Aus" : ")"));
    if (war_an) {
      this->logged_mode_ = mcz::Mode::AUS;      // eigener Verlaufseintrag oben reicht
      this->logged_mode_valid_ = true;
      auto call = this->mode_->make_call();
      call.set_index((size_t) mcz::Mode::AUS);
      call.perform();
    }
  }
  this->check_timer_();                       // drückt ggf. die Betriebsart-Knöpfe, VOR dem Lesen
  const mcz::Settings s = this->read_settings_();
  if (!this->logged_mode_valid_ || s.mode != this->logged_mode_) {
    if (this->logged_mode_valid_) this->log_(std::string("Betriebsart: ") + MODE_TXT[(int) s.mode]);
    this->logged_mode_ = s.mode;
    this->logged_mode_valid_ = true;
  }

  // Auto-Regler: beim Wechsel in Auto mit Stufe 3 beginnen, dann jede Minute ein Schritt
  if (s.mode == mcz::Mode::AUTO && this->last_mode_ != mcz::Mode::AUTO) {
    this->auto_stufe_ = 3;
    this->last_auto_ms_ = now_ms;
  }
  this->last_mode_ = s.mode;
  const bool temp_ok = this->last_temp_ms_ != 0 && now_ms - this->last_temp_ms_ < SENSOR_TIMEOUT_MS;
  char grund[96];
  if (s.mode == mcz::Mode::AUTO) {
    if (!temp_ok) {
      this->auto_stufe_ = 1;
      snprintf(grund, sizeof(grund), "FÜHLERFEHLER: kein Messwert seit 2 min -> Stufe 1");
    } else {
      if (now_ms - this->last_auto_ms_ >= AUTO_STEP_MS) {
        this->last_auto_ms_ = now_ms;
        this->auto_stufe_ = mcz::nextAutoStufe(this->auto_stufe_, this->last_temp_, s.soll);
      }
      snprintf(grund, sizeof(grund), "Auto: Raum %.1f °C, Soll %.1f °C -> Stufe %u", this->last_temp_, s.soll,
               this->auto_stufe_);
    }
  }

  const mcz::Wunsch w = mcz::wunsch(s, this->auto_stufe_);
  this->publish_regelung_(s.mode == mcz::Mode::AUTO ? std::string(grund) : std::string(w.grund));

  const mcz::Packet p = w.on ? mcz::buildPacket(this->addr_, true, w.stufe, s.l1, s.l2)
                             : mcz::offPacket(this->addr_);
  if (!this->have_wanted_ || memcmp(p.b, this->wanted_.b, 7) != 0) {
    this->wanted_ = p;
    this->have_wanted_ = true;
    this->pending_ = 3;                       // neue Änderung: 3x senden
    this->next_send_ms_ = now_ms;
    this->log_("Ziel: " + packet_txt(p));
  }

  // Refresh: aktuellen Zustand alle 10 min wiederholen (Pakete sind Zustände -> harmlos)
  if (this->have_wanted_ && this->pending_ == 0 && now_ms - this->last_tx_ms_ >= REFRESH_MS) {
    this->pending_ = 1;
    this->next_send_ms_ = now_ms;
  }

  // Zeitvergleich als Differenz: übersteht den millis()-Überlauf (direktes >= würde danach ~49 Tage blockieren)
  if (this->pending_ > 0 && (int32_t) (now_ms - this->next_send_ms_) >= 0 &&
      (this->last_tx_ms_ == 0 || now_ms - this->last_tx_ms_ >= MIN_GAP_MS)) {
    // Minuten überlaufsicher weiterzählen (Differenz unsigned bleibt auch über den Überlauf korrekt)
    const uint32_t vergangen = (now_ms - this->minute_ms_) / 60000;
    this->minute_ += vergangen;
    this->minute_ms_ += vergangen * 60000;
    const uint32_t minute = this->minute_;
    // Sendezeit-Budget erschöpft: später senden, nicht verwerfen. „Aus“ wartet nie.
    if (mcz::brauchtBudget(this->wanted_) && !this->budget_.erlaubt(minute)) {
      if (!this->budget_gemeldet_) this->log_("Sendezeit-Budget (300/h) erschöpft – sende, sobald wieder frei");
      this->budget_gemeldet_ = true;
      return;
    }
    this->budget_gemeldet_ = false;
    this->budget_.zaehle(minute);
    this->transmit_(this->wanted_);
    this->pending_--;
    this->next_send_ms_ = now_ms + REPEAT_GAP_MS;
  }
}

}  // namespace mcz_ofen
}  // namespace esphome

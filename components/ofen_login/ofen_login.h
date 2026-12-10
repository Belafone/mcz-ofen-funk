#pragma once
// Liefert die Login-Seite unter GET /login OHNE Anmeldung aus (Seite enthält keine Daten).
// Muster wie captive_portal/prometheus. Nur ESP8266 (url() statt url_to()).
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/components/web_server_base/web_server_base.h"

namespace esphome::ofen_login {

class OfenLogin : public AsyncWebHandler, public Component {
 public:
  explicit OfenLogin(web_server_base::WebServerBase *base) : base_(base) {}
  void set_seite(const uint8_t *daten, size_t laenge) {
    this->seite_ = daten;
    this->laenge_ = laenge;
  }
  void setup() override {
    this->base_->init();
    this->base_->add_handler_without_auth(this);
  }
  float get_setup_priority() const override { return setup_priority::WIFI - 1.0f; }

  bool canHandle(AsyncWebServerRequest *request) const override {
    return request->method() == HTTP_GET && request->url() == ESPHOME_F("/login");
  }
  void handleRequest(AsyncWebServerRequest *req) override {
    auto *r = req->beginResponse(200, ESPHOME_F("text/html"), this->seite_, this->laenge_);
    r->addHeader(ESPHOME_F("Content-Encoding"), ESPHOME_F("gzip"));
    r->addHeader(ESPHOME_F("Cache-Control"), ESPHOME_F("no-store"));
    req->send(r);
  }

 protected:
  web_server_base::WebServerBase *base_;
  const uint8_t *seite_{nullptr};
  size_t laenge_{0};
};

}  // namespace esphome::ofen_login

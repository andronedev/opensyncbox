#pragma once

#include "esphome/core/defines.h"

#ifdef USE_OPENSYNCBOX_PAGE

#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/core/component.h"

// The compressed page, written by __init__.py.
extern const uint8_t OPENSYNCBOX_PAGE[];

namespace esphome::opensyncbox {

class OpenSyncBox;

/// The page of the box (firmware/web), in place of the one ESPHome generates.
///
/// GET /live returns the state, the settings and the colours of the strip as JSON. POST /set changes a setting and
/// POST /test lights a few zones in a plain colour. The web server checks the password and the origin first.
class WebPage : public Component, public AsyncWebHandler {
 public:
  WebPage(OpenSyncBox *box, web_server_base::WebServerBase *server) : box_(box), server_(server) {}

  void setup() override;
  // Just before the web server, which would otherwise answer first.
  float get_setup_priority() const override { return setup_priority::WIFI - 0.5f; }

  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;
  bool isRequestHandlerTrivial() const override { return false; }

 protected:
  void send_page_(AsyncWebServerRequest *request);
  void send_live_(AsyncWebServerRequest *request);
  void set_(AsyncWebServerRequest *request);
  void test_(AsyncWebServerRequest *request);

  OpenSyncBox *box_;
  web_server_base::WebServerBase *server_;
};

}  // namespace esphome::opensyncbox

#endif

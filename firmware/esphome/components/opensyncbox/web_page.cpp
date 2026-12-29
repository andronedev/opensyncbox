#include "web_page.h"

#ifdef USE_OPENSYNCBOX_PAGE

#include <cstdlib>
#include <string>

#ifdef USE_CAPTIVE_PORTAL
#include "esphome/components/captive_portal/captive_portal.h"
#endif
#include "opensyncbox.h"

namespace esphome::opensyncbox {

void WebPage::setup() {
  this->server_->init();
  this->server_->add_handler(this);
}

bool WebPage::canHandle(AsyncWebServerRequest *request) const {
#ifdef USE_CAPTIVE_PORTAL
  // Without Wi-Fi, the page that asks for a network comes first.
  if (captive_portal::global_captive_portal != nullptr && captive_portal::global_captive_portal->is_active())
    return false;
#endif
  const auto &url = request->url();
  if (request->method() == HTTP_GET)
    return url == "/" || url == "/live";
  return request->method() == HTTP_POST && (url == "/set" || url == "/test");
}

void WebPage::handleRequest(AsyncWebServerRequest *request) {
  const auto &url = request->url();
  if (url == "/") {
    this->send_page_(request);
  } else if (url == "/live") {
    this->send_live_(request);
  } else if (url == "/set") {
    this->set_(request);
  } else {
    this->test_(request);
  }
}

void WebPage::send_page_(AsyncWebServerRequest *request) {
  auto *response = request->beginResponse(200, "text/html", OPENSYNCBOX_PAGE, OPENSYNCBOX_PAGE_SIZE);
  response->addHeader("Content-Encoding", "gzip");
  response->addHeader("Cache-Control", "no-cache");
  // The browser itself then refuses any other address.
  response->addHeader("Content-Security-Policy",
                      "default-src 'none'; connect-src 'self'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; "
                      "img-src data:");
  request->send(response);
}

void WebPage::send_live_(AsyncWebServerRequest *request) {
  const std::string state = this->box_->live();
  auto *response = request->beginResponse(200, "application/json", state.c_str());
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

void WebPage::set_(AsyncWebServerRequest *request) {
  if (!request->hasArg("id") || !request->hasArg("value")) {
    request->send(400);
    return;
  }
  const uint8_t setting = request->arg("id").toInt();
  const int32_t value = request->arg("value").toInt();
  // Entities belong to the main loop.
  this->defer([this, setting, value]() { this->box_->apply(setting, value); });
  request->send(204);
}

void WebPage::test_(AsyncWebServerRequest *request) {
  const uint32_t colour = strtoul(request->arg("colour").c_str(), nullptr, 16);
  this->box_->test(request->arg("first").toInt(), request->arg("count").toInt(), colour);
  request->send(204);
}

}  // namespace esphome::opensyncbox

#endif

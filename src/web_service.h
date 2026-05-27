#pragma once

#include <Arduino.h>
#include <IPAddress.h>
#include <WebServer.h>
#include <WiFi.h>

namespace app {

class WebService {
 public:
  using JsonProvider = String (*)();
  using ActionHandler = String (*)(const char *action, int value);

  bool begin(const char *ssid,
             const char *password,
             JsonProvider statusProvider,
             JsonProvider testProvider,
             JsonProvider resultsProvider,
             ActionHandler actionHandler);
  void stop();
  void update();

  bool running() const {
    return running_;
  }

  uint8_t clientCount() const;
  const char *ssid() const {
    return ssid_;
  }
  const char *ipText() const;
  const char *statusText() const;

 private:
  void configureRoutes();
  void handleRoot();
  void handleStatus();
  void handleAction(const char *action, const char *argName);
  void handleNotFound();

  WebServer server_{80};
  JsonProvider statusProvider_ = nullptr;
  JsonProvider testProvider_ = nullptr;
  JsonProvider resultsProvider_ = nullptr;
  ActionHandler actionHandler_ = nullptr;
  bool running_ = false;
  bool routesConfigured_ = false;
  char ssid_[33] = {};
  char password_[33] = {};
  mutable char ipText_[16] = "0.0.0.0";
};

}  // namespace app

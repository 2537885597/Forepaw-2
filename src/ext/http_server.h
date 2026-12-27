#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <thread>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>

namespace fp {

struct HttpRequest {
  std::string method;
  std::string path;
  std::string query;
  std::string body;
};

struct HttpResponse {
  int status = 200;
  std::string contentType = "application/json; charset=utf-8";
  std::string body;
};

using HttpHandler = std::function<HttpResponse(const HttpRequest&)>;

// Tiny loopback-only HTTP/1.1 server. Binds 127.0.0.1 on the first free port in a
// small range so it never conflicts with other applications and is never reachable
// from the network.
class HttpServer {
 public:
  HttpServer() = default;
  ~HttpServer();

  bool Start(int startPort, int maxPort, HttpHandler handler);
  void Stop();
  int port() const { return port_; }

 private:
  void Loop();

  SOCKET listen_ = INVALID_SOCKET;
  int port_ = 0;
  std::atomic<bool> running_{false};
  std::thread thread_;
  HttpHandler handler_;
};

}  // namespace fp
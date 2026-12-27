#pragma once

#include <string>

namespace fp {

struct HttpResult {
  int status = 0;
  std::string body;
  std::string error;
  bool Ok() const { return error.empty() && status >= 200 && status < 300; }
};

// Sends one HTTP/1.1 request to the local Forepaw-2 API on 127.0.0.1:<port>.
HttpResult HttpLocalRequest(int port, const std::string& method, const std::string& path,
                            const std::string& body = std::string());

// Reads server.json ({ "port": N }) written by a running instance. Returns 0 if missing.
int DiscoverServerPort();

}  // namespace fp
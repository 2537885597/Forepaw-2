#include "core/http_client.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <mutex>

#include "core/common.h"
#include "core/json.h"

namespace fp {

namespace {
void EnsureWinsock() {
  static std::once_flag once;
  std::call_once(once, [] {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
  });
}
}  // namespace

HttpResult HttpLocalRequest(int port, const std::string& method, const std::string& path,
                            const std::string& body) {
  HttpResult res;
  if (port <= 0 || port > 65535) {
    res.error = "invalid port";
    return res;
  }
  EnsureWinsock();
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == INVALID_SOCKET) {
    res.error = "socket failed";
    return res;
  }
  DWORD timeout = 4000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<u_short>(port));
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    closesocket(s);
    res.error = "cannot connect to Forepaw-2 on 127.0.0.1:" + std::to_string(port);
    return res;
  }

  std::string req;
  req += method + " " + path + " HTTP/1.1\r\n";
  req += "Host: 127.0.0.1\r\n";
  req += "X-Forepaw2-Client: 1\r\n";
  req += "User-Agent: Forepaw-2/" + std::string(kAppVersion) + "\r\n";
  req += "Accept: application/json\r\n";
  if (!body.empty()) req += "Content-Type: application/json\r\n";
  req += "Content-Length: " + std::to_string(body.size()) + "\r\n";
  req += "Connection: close\r\n\r\n";
  req += body;

  size_t sent = 0;
  while (sent < req.size()) {
    int n = send(s, req.data() + sent, static_cast<int>(req.size() - sent), 0);
    if (n <= 0) {
      closesocket(s);
      res.error = "send failed";
      return res;
    }
    sent += static_cast<size_t>(n);
  }

  std::string raw;
  char buf[8192];
  while (true) {
    int n = recv(s, buf, sizeof(buf), 0);
    if (n <= 0) break;
    raw.append(buf, static_cast<size_t>(n));
    if (raw.size() > 4u * 1024 * 1024) break;
  }
  closesocket(s);

  size_t sep = raw.find("\r\n\r\n");
  if (sep == std::string::npos) {
    res.error = "malformed response";
    return res;
  }
  std::string head = raw.substr(0, sep);
  res.body = raw.substr(sep + 4);
  size_t sp1 = head.find(' ');
  if (sp1 == std::string::npos) {
    res.error = "malformed status line";
    return res;
  }
  res.status = atoi(head.c_str() + sp1 + 1);
  return res;
}

int DiscoverServerPort() {
  std::string text;
  if (!ReadTextFile(JoinPath(DataDir(), "server.json"), text)) return 0;
  Json j;
  if (!Json::Parse(text, j)) return 0;
  int port = j.At("port").AsInt(0);
  if (port < 1024 || port > 65535) return 0;
  return port;
}

}  // namespace fp
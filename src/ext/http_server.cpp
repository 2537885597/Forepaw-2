#include "ext/http_server.h"

#include <ws2tcpip.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

#include "core/common.h"
#include "core/json.h"

namespace fp {

namespace {

constexpr size_t kMaxHeaderBytes = 16u * 1024u;
constexpr size_t kMaxBodyBytes = 64u * 1024u;

void EnsureWinsock() {
  static std::once_flag once;
  std::call_once(once, [] {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
  });
}

const char* StatusText(int code) {
  switch (code) {
    case 200: return "OK";
    case 202: return "Accepted";
    case 204: return "No Content";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 413: return "Payload Too Large";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    case 503: return "Service Unavailable";
    default: return "OK";
  }
}

bool SendAll(SOCKET s, const std::string& data) {
  size_t sent = 0;
  while (sent < data.size()) {
    int n = send(s, data.data() + sent, static_cast<int>(data.size() - sent), 0);
    if (n <= 0) return false;
    sent += static_cast<size_t>(n);
  }
  return true;
}

void SendResponse(SOCKET s, const HttpResponse& res) {
  std::string out;
  out.reserve(160 + res.body.size());
  out += "HTTP/1.1 " + std::to_string(res.status) + " " + StatusText(res.status) + "\r\n";
  out += "Content-Type: " + res.contentType + "\r\n";
  out += "Content-Length: " + std::to_string(res.body.size()) + "\r\n";
  out += "Cache-Control: no-store\r\n";
  out += "X-Content-Type-Options: nosniff\r\n";
  out += "Connection: close\r\n\r\n";
  out += res.body;
  SendAll(s, out);
}

HttpResponse MakeError(int status, const std::string& msg) {
  HttpResponse out;
  out.status = status;
  Json j = Json::MakeObject();
  j.Set("ok", false);
  j.Set("error", msg);
  out.body = j.Dump();
  return out;
}

std::string TrimLower(std::string s) {
  return ToLower(Trim(s));
}

std::string UrlDecode(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    char c = s[i];
    if (c == '+') {
      out.push_back(' ');
    } else if (c == '%' && i + 2 < s.size() && isxdigit(static_cast<unsigned char>(s[i + 1])) &&
               isxdigit(static_cast<unsigned char>(s[i + 2]))) {
      char hex[3] = {s[i + 1], s[i + 2], 0};
      out.push_back(static_cast<char>(strtol(hex, nullptr, 16)));
      i += 2;
    } else {
      out.push_back(c);
    }
  }
  return out;
}

}  // namespace

HttpServer::~HttpServer() { Stop(); }

bool HttpServer::Start(int startPort, int maxPort, HttpHandler handler) {
  EnsureWinsock();
  if (running_) return true;
  handler_ = std::move(handler);
  if (startPort < 1024 || startPort > 65535) return false;
  if (maxPort < startPort) maxPort = startPort;
  if (maxPort - startPort > 200) maxPort = startPort + 200;

  for (int p = startPort; p <= maxPort; ++p) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) continue;
    BOOL excl = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&excl), sizeof(excl));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<u_short>(p));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0 && listen(s, 16) == 0) {
      listen_ = s;
      port_ = p;
      break;
    }
    closesocket(s);
  }
  if (listen_ == INVALID_SOCKET) return false;
  running_ = true;
  thread_ = std::thread(&HttpServer::Loop, this);
  return true;
}

void HttpServer::Stop() {
  if (!running_ && listen_ == INVALID_SOCKET) return;
  running_ = false;
  if (listen_ != INVALID_SOCKET) {
    closesocket(listen_);
    listen_ = INVALID_SOCKET;
  }
  if (thread_.joinable()) thread_.join();
  port_ = 0;
}

void HttpServer::Loop() {
  while (running_) {
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(listen_, &rfds);
    timeval tv{};
    tv.tv_sec = 0;
    tv.tv_usec = 200000;
    int sel = select(0, &rfds, nullptr, nullptr, &tv);
    if (sel <= 0) continue;
    sockaddr_in peer{};
    int peerLen = sizeof(peer);
    SOCKET c = accept(listen_, reinterpret_cast<sockaddr*>(&peer), &peerLen);
    if (c == INVALID_SOCKET) continue;
    if (peer.sin_addr.s_addr != htonl(INADDR_LOOPBACK)) {
      closesocket(c);
      continue;
    }
    DWORD timeout = 4000;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));

    std::string raw;
    raw.reserve(2048);
    char buf[4096];
    size_t headerEnd = std::string::npos;
    bool tooBig = false;
    while (headerEnd == std::string::npos) {
      int n = recv(c, buf, sizeof(buf), 0);
      if (n <= 0) break;
      raw.append(buf, static_cast<size_t>(n));
      headerEnd = raw.find("\r\n\r\n");
      if (headerEnd == std::string::npos && raw.size() > kMaxHeaderBytes) {
        tooBig = true;
        break;
      }
    }
    if (headerEnd == std::string::npos) {
      if (tooBig) SendResponse(c, MakeError(431, "request headers too large"));
      closesocket(c);
      continue;
    }

    std::string head = raw.substr(0, headerEnd);
    std::string body = raw.substr(headerEnd + 4);

    // Request line: METHOD SP TARGET SP VERSION
    size_t lineEnd = head.find("\r\n");
    std::string reqLine = lineEnd == std::string::npos ? head : head.substr(0, lineEnd);
    std::vector<std::string> parts = Split(reqLine, ' ');
    if (parts.size() < 2) {
      SendResponse(c, MakeError(400, "bad request line"));
      closesocket(c);
      continue;
    }
    HttpRequest req;
    req.method = parts[0];
    std::string target = parts[1];
    size_t qpos = target.find('?');
    if (qpos != std::string::npos) {
      req.path = UrlDecode(target.substr(0, qpos));
      req.query = target.substr(qpos + 1);
    } else {
      req.path = UrlDecode(target);
    }

    // Headers.
    std::vector<std::string> headers;
    size_t pos = (lineEnd == std::string::npos) ? head.size() : lineEnd + 2;
    while (pos < head.size()) {
      size_t eol = head.find("\r\n", pos);
      if (eol == std::string::npos) eol = head.size();
      headers.push_back(head.substr(pos, eol - pos));
      pos = eol + 2;
    }
    size_t contentLen = 0;
    bool hasClientHeader = false;
    bool bodyTooLarge = false;
    for (const auto& h : headers) {
      size_t colon = h.find(':');
      if (colon == std::string::npos) continue;
      std::string key = TrimLower(h.substr(0, colon));
      std::string val = Trim(h.substr(colon + 1));
      if (key == "content-length") {
        long long v = atoll(val.c_str());
        if (v < 0) v = 0;
        if (v > static_cast<long long>(kMaxBodyBytes)) {
          bodyTooLarge = true;
        } else {
          contentLen = static_cast<size_t>(v);
        }
      } else if (key == "x-forepaw2-client") {
        hasClientHeader = (val == "1");
      }
    }
    if (bodyTooLarge) {
      SendResponse(c, MakeError(413, "request body too large (64 KiB max)"));
      closesocket(c);
      continue;
    }
    while (body.size() < contentLen) {
      int n = recv(c, buf, sizeof(buf), 0);
      if (n <= 0) break;
      body.append(buf, static_cast<size_t>(n));
      if (body.size() > kMaxBodyBytes) break;
    }
    if (contentLen == 0) {
      body.clear();
    } else if (body.size() > contentLen) {
      body.resize(contentLen);
    }
    req.body = body;

    if (req.path == "/health") {
      HttpResponse res;
      Json j = Json::MakeObject();
      j.Set("ok", true);
      j.Set("name", kAppName);
      j.Set("version", kAppVersion);
      res.body = j.Dump();
      SendResponse(c, res);
      closesocket(c);
      continue;
    }
    if (!hasClientHeader) {
      SendResponse(c, MakeError(403, "missing header: X-Forepaw2-Client: 1"));
      closesocket(c);
      continue;
    }
    if (!handler_) {
      SendResponse(c, MakeError(500, "no handler"));
      closesocket(c);
      continue;
    }
    HttpResponse res = handler_(req);
    SendResponse(c, res);
    closesocket(c);
  }
}

}  // namespace fp
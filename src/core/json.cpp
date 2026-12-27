#include "core/json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace fp {

namespace {
const Json& NullValue() {
  static const Json kNull;
  return kNull;
}

void AppendUtf8(std::string& out, unsigned cp) {
  if (cp <= 0x7F) {
    out.push_back(static_cast<char>(cp));
  } else if (cp <= 0x7FF) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp <= 0xFFFF) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

struct Parser {
  const std::string& s;
  size_t i = 0;
  std::string err;

  explicit Parser(const std::string& text) : s(text) {}

  void SkipWs() {
    while (i < s.size()) {
      char c = s[i];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        ++i;
      } else {
        break;
      }
    }
  }
  bool Fail(const std::string& m) {
    if (err.empty()) err = m + " @" + std::to_string(i);
    return false;
  }
  bool ParseHex4(unsigned& out) {
    if (i + 4 > s.size()) return Fail("bad unicode escape");
    out = 0;
    for (int k = 0; k < 4; ++k) {
      char c = s[i++];
      out <<= 4;
      if (c >= '0' && c <= '9') out |= static_cast<unsigned>(c - '0');
      else if (c >= 'a' && c <= 'f') out |= static_cast<unsigned>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') out |= static_cast<unsigned>(c - 'A' + 10);
      else return Fail("bad hex digit");
    }
    return true;
  }
  bool ParseString(std::string& out) {
    if (i >= s.size() || s[i] != '"') return Fail("expected string");
    ++i;
    out.clear();
    while (i < s.size()) {
      char c = s[i++];
      if (c == '"') return true;
      if (c == '\\') {
        if (i >= s.size()) return Fail("bad escape");
        char e = s[i++];
        switch (e) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case 'u': {
            unsigned cp = 0;
            if (!ParseHex4(cp)) return false;
            if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
              size_t save = i;
              i += 2;
              unsigned lo = 0;
              if (!ParseHex4(lo)) return false;
              if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
              } else {
                i = save;
              }
            }
            AppendUtf8(out, cp);
            break;
          }
          default: return Fail("bad escape char");
        }
      } else {
        out.push_back(c);
      }
    }
    return Fail("unterminated string");
  }
  bool ParseValue(Json& out, int depth) {
    if (depth > 64) return Fail("too deep");
    SkipWs();
    if (i >= s.size()) return Fail("unexpected end");
    char c = s[i];
    if (c == '{') {
      ++i;
      out = Json::MakeObject();
      SkipWs();
      if (i < s.size() && s[i] == '}') {
        ++i;
        return true;
      }
      while (true) {
        SkipWs();
        std::string key;
        if (!ParseString(key)) return false;
        SkipWs();
        if (i >= s.size() || s[i] != ':') return Fail("expected ':'");
        ++i;
        Json val;
        if (!ParseValue(val, depth + 1)) return false;
        out.Set(key, val);
        SkipWs();
        if (i < s.size() && s[i] == ',') {
          ++i;
          continue;
        }
        if (i < s.size() && s[i] == '}') {
          ++i;
          return true;
        }
        return Fail("expected ',' or '}'");
      }
    }
    if (c == '[') {
      ++i;
      out = Json::MakeArray();
      SkipWs();
      if (i < s.size() && s[i] == ']') {
        ++i;
        return true;
      }
      while (true) {
        Json val;
        if (!ParseValue(val, depth + 1)) return false;
        out.Push(val);
        SkipWs();
        if (i < s.size() && s[i] == ',') {
          ++i;
          continue;
        }
        if (i < s.size() && s[i] == ']') {
          ++i;
          return true;
        }
        return Fail("expected ',' or ']'");
      }
    }
    if (c == '"') {
      std::string v;
      if (!ParseString(v)) return false;
      out = Json(v);
      return true;
    }
    if (s.compare(i, 4, "true") == 0) {
      i += 4;
      out = Json(true);
      return true;
    }
    if (s.compare(i, 5, "false") == 0) {
      i += 5;
      out = Json(false);
      return true;
    }
    if (s.compare(i, 4, "null") == 0) {
      i += 4;
      out = Json();
      return true;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
      const char* begin = s.c_str() + i;
      char* end = nullptr;
      double v = strtod(begin, &end);
      if (end == begin) return Fail("bad number");
      i += static_cast<size_t>(end - begin);
      out = Json(v);
      return true;
    }
    return Fail("unexpected character");
  }
};

void EscapeString(const std::string& s, std::string& out) {
  out.push_back('"');
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
    }
  }
  out.push_back('"');
}
}  // namespace

Json::Json() {}
Json::Json(std::nullptr_t) {}
Json::Json(bool v) : type_(Type::Bool), b_(v) {}
Json::Json(int v) : type_(Type::Number), n_(v) {}
Json::Json(double v) : type_(Type::Number), n_(v) {}
Json::Json(const char* v) : type_(Type::String), s_(v ? v : "") {}
Json::Json(const std::string& v) : type_(Type::String), s_(v) {}

Json Json::MakeArray() {
  Json j;
  j.type_ = Type::Array;
  return j;
}
Json Json::MakeObject() {
  Json j;
  j.type_ = Type::Object;
  return j;
}

bool Json::Parse(const std::string& text, Json& out, std::string* err) {
  Parser p(text);
  Json v;
  if (!p.ParseValue(v, 0)) {
    if (err) *err = p.err;
    return false;
  }
  p.SkipWs();
  if (p.i != text.size()) {
    if (err) *err = "trailing characters";
    return false;
  }
  out = v;
  return true;
}

bool Json::AsBool(bool def) const { return type_ == Type::Bool ? b_ : def; }

double Json::AsDouble(double def) const {
  if (type_ == Type::Number) return n_;
  if (type_ == Type::Bool) return b_ ? 1.0 : 0.0;
  return def;
}

int Json::AsInt(int def) const {
  if (type_ == Type::Number) return static_cast<int>(n_);
  if (type_ == Type::Bool) return b_ ? 1 : 0;
  return def;
}

std::string Json::AsString(const std::string& def) const { return type_ == Type::String ? s_ : def; }

bool Json::Has(const std::string& key) const {
  if (type_ != Type::Object) return false;
  for (const auto& kv : obj_) {
    if (kv.first == key) return true;
  }
  return false;
}

const Json& Json::At(const std::string& key) const {
  if (type_ == Type::Object) {
    for (const auto& kv : obj_) {
      if (kv.first == key) return kv.second;
    }
  }
  return NullValue();
}

Json& Json::operator[](const std::string& key) {
  if (type_ != Type::Object) {
    type_ = Type::Object;
    obj_.clear();
  }
  for (auto& kv : obj_) {
    if (kv.first == key) return kv.second;
  }
  obj_.emplace_back(key, Json());
  return obj_.back().second;
}

void Json::Set(const std::string& key, Json value) { (*this)[key] = std::move(value); }

bool Json::Erase(const std::string& key) {
  if (type_ != Type::Object) return false;
  for (auto it = obj_.begin(); it != obj_.end(); ++it) {
    if (it->first == key) {
      obj_.erase(it);
      return true;
    }
  }
  return false;
}

std::vector<std::string> Json::Keys() const {
  std::vector<std::string> out;
  if (type_ == Type::Object) {
    for (const auto& kv : obj_) out.push_back(kv.first);
  }
  return out;
}

size_t Json::Size() const {
  if (type_ == Type::Array) return arr_.size();
  if (type_ == Type::Object) return obj_.size();
  if (type_ == Type::String) return s_.size();
  return 0;
}

const Json& Json::At(size_t index) const {
  if (type_ == Type::Array && index < arr_.size()) return arr_[index];
  return NullValue();
}

Json& Json::operator[](size_t index) {
  if (type_ != Type::Array) {
    type_ = Type::Array;
    arr_.clear();
  }
  if (index >= arr_.size()) arr_.resize(index + 1);
  return arr_[index];
}

void Json::Push(Json value) {
  if (type_ != Type::Array) {
    type_ = Type::Array;
    arr_.clear();
  }
  arr_.push_back(std::move(value));
}

void Json::DumpTo(std::string& out, int indent, int depth) const {
  const bool pretty = indent > 0;
  auto newline = [&](int d) {
    if (!pretty) return;
    out.push_back('\n');
    out.append(static_cast<size_t>(d * indent), ' ');
  };
  switch (type_) {
    case Type::Null: out += "null"; break;
    case Type::Bool: out += b_ ? "true" : "false"; break;
    case Type::Number: {
      if (!std::isfinite(n_)) {
        out += "null";
      } else if (std::floor(n_) == n_ && std::fabs(n_) < 9.0e15) {
        out += std::to_string(static_cast<long long>(n_));
      } else {
        char buf[40];
        snprintf(buf, sizeof(buf), "%.15g", n_);
        out += buf;
      }
      break;
    }
    case Type::String: EscapeString(s_, out); break;
    case Type::Array: {
      if (arr_.empty()) {
        out += "[]";
        break;
      }
      out.push_back('[');
      for (size_t k = 0; k < arr_.size(); ++k) {
        if (k) out.push_back(',');
        newline(depth + 1);
        arr_[k].DumpTo(out, indent, depth + 1);
      }
      newline(depth);
      out.push_back(']');
      break;
    }
    case Type::Object: {
      if (obj_.empty()) {
        out += "{}";
        break;
      }
      out.push_back('{');
      for (size_t k = 0; k < obj_.size(); ++k) {
        if (k) out.push_back(',');
        newline(depth + 1);
        EscapeString(obj_[k].first, out);
        out += pretty ? ": " : ":";
        obj_[k].second.DumpTo(out, indent, depth + 1);
      }
      newline(depth);
      out.push_back('}');
      break;
    }
  }
}

std::string Json::Dump() const {
  std::string out;
  DumpTo(out, 0, 0);
  return out;
}

std::string Json::DumpPretty(int indent) const {
  std::string out;
  DumpTo(out, indent, 0);
  return out;
}

}  // namespace fp
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace fp {

// Small dependency-free JSON value with ordered object keys.
class Json {
 public:
  enum class Type { Null, Bool, Number, String, Array, Object };

  Json();
  Json(std::nullptr_t);
  Json(bool v);
  Json(int v);
  Json(double v);
  Json(const char* v);
  Json(const std::string& v);

  static Json MakeArray();
  static Json MakeObject();
  static bool Parse(const std::string& text, Json& out, std::string* err = nullptr);

  Type TypeOf() const { return type_; }
  bool IsNull() const { return type_ == Type::Null; }
  bool IsBool() const { return type_ == Type::Bool; }
  bool IsNumber() const { return type_ == Type::Number; }
  bool IsString() const { return type_ == Type::String; }
  bool IsArray() const { return type_ == Type::Array; }
  bool IsObject() const { return type_ == Type::Object; }

  bool AsBool(bool def = false) const;
  double AsDouble(double def = 0.0) const;
  int AsInt(int def = 0) const;
  std::string AsString(const std::string& def = std::string()) const;

  bool Has(const std::string& key) const;
  const Json& At(const std::string& key) const;
  Json& operator[](const std::string& key);
  void Set(const std::string& key, Json value);
  bool Erase(const std::string& key);
  std::vector<std::string> Keys() const;

  size_t Size() const;
  const Json& At(size_t index) const;
  Json& operator[](size_t index);
  void Push(Json value);

  std::string Dump() const;
  std::string DumpPretty(int indent = 2) const;

 private:
  void DumpTo(std::string& out, int indent, int depth) const;

  Type type_ = Type::Null;
  bool b_ = false;
  double n_ = 0.0;
  std::string s_;
  std::vector<Json> arr_;
  std::vector<std::pair<std::string, Json>> obj_;
};

}  // namespace fp
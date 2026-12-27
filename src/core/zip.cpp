#include "core/zip.h"

#include <cstdint>
#include <vector>

#include <zlib.h>

#include "core/common.h"

namespace fp {

namespace {

uint16_t Rd16(const unsigned char* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t Rd32(const unsigned char* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

bool SafeEntryName(const std::string& raw, std::string& out) {
  std::string name = ReplaceAll(raw, "\\", "/");
  if (name.empty()) return false;
  if (name[0] == '/') return false;
  if (name.size() >= 2 && name[1] == ':') return false;
  out.clear();
  for (const auto& seg : Split(name, '/')) {
    if (seg.empty()) continue;
    if (seg == ".") continue;
    if (seg == "..") return false;
    if (seg.find(':') != std::string::npos) return false;
    if (!out.empty()) out += "/";
    out += seg;
  }
  return !out.empty();
}

}  // namespace

bool ZipExtract(const std::string& zipBytes, const std::string& destDir, std::string& err,
                size_t maxTotalBytes) {
  const auto* data = reinterpret_cast<const unsigned char*>(zipBytes.data());
  const size_t size = zipBytes.size();
  if (size < 22) {
    err = "zip: file too small";
    return false;
  }
  // Locate End Of Central Directory record.
  size_t eocd = std::string::npos;
  size_t minPos = size > 65557 ? size - 65557 : 0;
  for (size_t i = size - 22 + 1; i-- > minPos;) {
    if (Rd32(data + i) == 0x06054b50u) {
      uint16_t commentLen = Rd16(data + i + 20);
      if (i + 22 + commentLen == size) {
        eocd = i;
        break;
      }
    }
  }
  if (eocd == std::string::npos) {
    err = "zip: end record not found";
    return false;
  }
  uint16_t count = Rd16(data + eocd + 10);
  uint32_t cdSize = Rd32(data + eocd + 12);
  uint32_t cdOffset = Rd32(data + eocd + 16);
  if (count > 4096) {
    err = "zip: too many entries";
    return false;
  }
  if (static_cast<size_t>(cdOffset) + cdSize > size) {
    err = "zip: corrupt central directory";
    return false;
  }

  size_t total = 0;
  size_t pos = cdOffset;
  if (!EnsureDir(destDir)) {
    err = "zip: cannot create destination";
    return false;
  }
  for (uint16_t n = 0; n < count; ++n) {
    if (pos + 46 > size || Rd32(data + pos) != 0x02014b50u) {
      err = "zip: corrupt entry header";
      return false;
    }
    uint16_t method = Rd16(data + pos + 10);
    uint32_t compSize = Rd32(data + pos + 20);
    uint32_t uncompSize = Rd32(data + pos + 24);
    uint16_t nameLen = Rd16(data + pos + 28);
    uint16_t extraLen = Rd16(data + pos + 30);
    uint16_t commentLen = Rd16(data + pos + 32);
    uint32_t localOffset = Rd32(data + pos + 42);
    if (pos + 46 + nameLen > size) {
      err = "zip: corrupt entry name";
      return false;
    }
    std::string rawName(reinterpret_cast<const char*>(data + pos + 46), nameLen);
    pos += 46 + nameLen + extraLen + commentLen;

    std::string name;
    if (!SafeEntryName(rawName, name)) {
      err = "zip: unsafe entry name: " + rawName;  // absolute path, drive letter or ".."
      return false;
    }
    bool isDir = !rawName.empty() && (rawName.back() == '/' || rawName.back() == '\\');
    if (isDir) {
      EnsureDir(JoinPath(destDir, name));
      continue;
    }
    if (static_cast<size_t>(uncompSize) > maxTotalBytes || total + uncompSize > maxTotalBytes) {
      err = "zip: archive too large";
      return false;
    }
    if (static_cast<size_t>(localOffset) + 30 > size || Rd32(data + localOffset) != 0x04034b50u) {
      err = "zip: corrupt local header";
      return false;
    }
    uint16_t lNameLen = Rd16(data + localOffset + 26);
    uint16_t lExtraLen = Rd16(data + localOffset + 28);
    size_t dataStart = static_cast<size_t>(localOffset) + 30 + lNameLen + lExtraLen;
    if (dataStart + compSize > size) {
      err = "zip: entry data out of range";
      return false;
    }

    std::string content;
    if (method == 0) {
      content.assign(reinterpret_cast<const char*>(data + dataStart), compSize);
    } else if (method == 8) {
      content.resize(uncompSize);
      z_stream zs{};
      if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
        err = "zip: inflate init failed";
        return false;
      }
      zs.next_in = const_cast<Bytef*>(data + dataStart);
      zs.avail_in = compSize;
      zs.next_out = reinterpret_cast<Bytef*>(&content[0]);
      zs.avail_out = uncompSize;
      int rc = inflate(&zs, Z_FINISH);
      size_t produced = zs.total_out;
      inflateEnd(&zs);
      if (rc != Z_STREAM_END && !(rc == Z_OK && produced == uncompSize)) {
        err = "zip: inflate failed";
        return false;
      }
      content.resize(produced);
    } else {
      err = "zip: unsupported compression method";
      return false;
    }
    total += content.size();
    std::string outPath = JoinPath(destDir, name);
    if (!WriteFileBytes(outPath, content)) {
      err = "zip: cannot write " + name;
      return false;
    }
  }
  return true;
}

}  // namespace fp
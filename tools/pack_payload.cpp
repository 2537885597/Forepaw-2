// Stage a directory and pack it into a deterministic .zip (deflate via zlib).
// Usage: pack_payload.exe <stagedDir> <out.zip>
// All files are stored with UTF-8 forward-slash relative names at the archive root.

#include <windows.h>
#include <zlib.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/common.h"

using namespace fp;

namespace {

void Put16(std::string& s, uint16_t v) {
  s.push_back(static_cast<char>(v & 0xFF));
  s.push_back(static_cast<char>((v >> 8) & 0xFF));
}
void Put32(std::string& s, uint32_t v) {
  s.push_back(static_cast<char>(v & 0xFF));
  s.push_back(static_cast<char>((v >> 8) & 0xFF));
  s.push_back(static_cast<char>((v >> 16) & 0xFF));
  s.push_back(static_cast<char>((v >> 24) & 0xFF));
}

bool CollectFiles(const std::wstring& dir, const std::wstring& rel, std::vector<std::pair<std::wstring, std::string>>& out) {
  WIN32_FIND_DATAW fd{};
  HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return false;
  do {
    const std::wstring name = fd.cFileName;
    if (name == L"." || name == L"..") continue;
    const std::wstring full = dir + L"\\" + name;
    const std::wstring r = rel.empty() ? name : rel + L"\\" + name;
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      CollectFiles(full, r, out);
    } else {
      out.emplace_back(full, Narrow(r));
    }
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: pack_payload.exe <stagedDir> <out.zip>\n");
    return 2;
  }
  const std::wstring root = Widen(argv[1]);
  const std::string outPath = argv[2];
  std::vector<std::pair<std::wstring, std::string>> files;
  if (!CollectFiles(root, L"", files) || files.empty()) {
    std::fprintf(stderr, "no files under staged dir\n");
    return 1;
  }

  std::string zip;
  struct Central {
    std::string name;
    uint32_t crc;
    uint32_t csize;
    uint32_t usize;
    uint32_t offset;
    uint16_t method;
    uint16_t dosTime;
    uint16_t dosDate;
  };
  std::vector<Central> centrals;

  SYSTEMTIME st{};
  GetLocalTime(&st);
  const uint16_t dosTime = static_cast<uint16_t>((st.wHour << 11) | (st.wMinute << 5) | (st.wSecond / 2));
  const uint16_t dosDate = static_cast<uint16_t>(((st.wYear - 1980) << 9) | (st.wMonth << 5) | st.wDay);

  for (const auto& f : files) {
    std::string arc = f.second;
    for (auto& c : arc) {
      if (c == '\\') c = '/';
    }
    std::string data;
    if (!ReadFileBytes(Narrow(f.first), data)) {
      std::fprintf(stderr, "cannot read %s\n", f.second.c_str());
      return 1;
    }
    const uint32_t crc = static_cast<uint32_t>(crc32(0L, reinterpret_cast<const Bytef*>(data.data()), static_cast<uInt>(data.size())));
    std::string comp;
    bool deflated = false;
    if (!data.empty()) {
      z_stream zs{};
      if (deflateInit2(&zs, 9, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) == Z_OK) {
        comp.resize(data.size() + 64);
        zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
        zs.avail_in = static_cast<uInt>(data.size());
        zs.next_out = reinterpret_cast<Bytef*>(&comp[0]);
        zs.avail_out = static_cast<uInt>(comp.size());
        const int rc = deflate(&zs, Z_FINISH);
        const uLong total = zs.total_out;
        deflateEnd(&zs);
        if (rc == Z_STREAM_END && total < data.size()) {
          comp.resize(total);
          deflated = true;
        } else {
          comp.clear();
        }
      }
    }
    const uint16_t method = deflated ? 8 : 0;
    const std::string& payload = deflated ? comp : data;
    const uint32_t offset = static_cast<uint32_t>(zip.size());

    Put32(zip, 0x04034b50u);
    Put16(zip, 20);
    Put16(zip, 0x0800);  // UTF-8 names
    Put16(zip, method);
    Put16(zip, dosTime);
    Put16(zip, dosDate);
    Put32(zip, crc);
    Put32(zip, static_cast<uint32_t>(payload.size()));
    Put32(zip, static_cast<uint32_t>(data.size()));
    Put16(zip, static_cast<uint16_t>(arc.size()));
    Put16(zip, 0);
    zip += arc;
    zip += payload;

    Central c;
    c.name = arc;
    c.crc = crc;
    c.csize = static_cast<uint32_t>(payload.size());
    c.usize = static_cast<uint32_t>(data.size());
    c.offset = offset;
    c.method = method;
    c.dosTime = dosTime;
    c.dosDate = dosDate;
    centrals.push_back(std::move(c));
  }

  const uint32_t cdStart = static_cast<uint32_t>(zip.size());
  for (const auto& c : centrals) {
    Put32(zip, 0x02014b50u);
    Put16(zip, 0x0314);  // made by: unix, 2.0
    Put16(zip, 20);
    Put16(zip, 0x0800);
    Put16(zip, c.method);
    Put16(zip, c.dosTime);
    Put16(zip, c.dosDate);
    Put32(zip, c.crc);
    Put32(zip, c.csize);
    Put32(zip, c.usize);
    Put16(zip, static_cast<uint16_t>(c.name.size()));
    Put16(zip, 0);
    Put16(zip, 0);
    Put16(zip, 0);
    Put16(zip, 0);
    Put32(zip, 0x81A40000u);  // external attrs: -rw-r--r--
    Put32(zip, c.offset);
    zip += c.name;
  }
  const uint32_t cdSize = static_cast<uint32_t>(zip.size()) - cdStart;
  Put32(zip, 0x06054b50u);
  Put16(zip, 0);
  Put16(zip, 0);
  Put16(zip, static_cast<uint16_t>(centrals.size()));
  Put16(zip, static_cast<uint16_t>(centrals.size()));
  Put32(zip, cdSize);
  Put32(zip, cdStart);
  Put16(zip, 0);

  if (!WriteFileBytes(outPath, zip)) {
    std::fprintf(stderr, "cannot write %s\n", outPath.c_str());
    return 1;
  }
  std::printf("packed %zu files -> %s (%zu bytes)\n", centrals.size(), outPath.c_str(), zip.size());
  return 0;
}
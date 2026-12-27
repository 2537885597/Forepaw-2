#pragma once

#include <string>

namespace fp {

// Extracts a .zip archive (stored or deflate entries) into destDir.
// Rejects absolute paths, drive letters and ".." traversal. Returns false + err on failure.
bool ZipExtract(const std::string& zipBytes, const std::string& destDir, std::string& err,
                size_t maxTotalBytes = 64u * 1024 * 1024);

}  // namespace fp
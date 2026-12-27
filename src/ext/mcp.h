#pragma once

#include <functional>
#include <string>

#include "core/json.h"

namespace fp {

// Executes one Forepaw-2 command on behalf of the HTTP API / MCP tool layer.
// op: "status" | "action" | "say" | "companion" | "coat" | "coats" | "config" |
//     "pause" | "resume" | "events" | "plugins" | "reload" | "pet" | "quit"
// Returns true on success; on failure `err` explains why.
using OpExecutor = std::function<bool(const std::string& op, const Json& args, Json& result, std::string& err)>;

// Handles one JSON-RPC 2.0 message for the Model Context Protocol (Streamable HTTP /
// newline-delimited stdio). Returns the response object, or a null Json for notifications.
Json McpHandle(const Json& request, const OpExecutor& exec);

Json McpError(const Json& id, int code, const std::string& message);

// `Forepaw-2.exe --mcp`: bridges newline-delimited MCP JSON-RPC on stdin/stdout to the
// running Forepaw-2 instance (falls back to a static offline responder when not running).
int RunMcpStdioBridge();

}  // namespace fp
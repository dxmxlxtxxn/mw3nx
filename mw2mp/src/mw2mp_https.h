// HTTPS over the console's own ssl service (no TLS library in the game): the performance reports and the update
// check. Plain types only: the .cpp includes switch.h, whose typedefs collide with rex's headers.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace mw2mp::https {

struct Reply {
  int status = 0;        // the HTTP status, 0 when no answer came
  std::string location;  // a redirect's Location header
  uint64_t length = 0;   // Content-Length, 0 when not given
  std::string body;      // the body (up to max_body), when no on_body is given
  std::string error;     // what went wrong, for the log
};

// Receives the body as it arrives; false stops the transfer.
using BodySink = std::function<bool(const char* data, size_t size)>;

// One request (HTTP/1.0: no chunked bodies, the server closes the connection). `request` is everything after the
// request line's path: method and path are given, the Host, User-Agent and Connection headers are added.
// Blocking, with a socket timeout of `timeout_s` per wait. True when an HTTP answer came (any status).
bool Request(const std::string& host, const std::string& method, const std::string& path,
             const std::string& extra_headers, const std::string& body, Reply* reply, size_t max_body,
             const BodySink& on_body = {}, int timeout_s = 6);

// "https://host/path" -> host and path. False for anything else.
bool SplitUrl(const std::string& url, std::string* host, std::string* path);

// A background thread made with libnx (as the game's own), at the lowest priority on any core, with a name for the
// profiler. False when the console refuses it: the caller goes on without it.
bool StartBackgroundThread(void (*entry)(void*), void* arg, size_t stack_size, const char* name);

}  // namespace mw2mp::https

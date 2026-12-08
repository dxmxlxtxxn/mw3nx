// HTTPS over the console's ssl service (mw2mp_https.h). The handshake and the encryption run in that system process,
// not in the game. Its own file with switch.h only: switch.h's typedefs collide with rex's headers.

#include "mw2mp_https.h"

#if defined(__SWITCH__)
#include <switch.h>

#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>
#endif

extern "C" void RexSwitchPerfSetThreadName(uint32_t handle, const char* name);

namespace mw2mp::https {

bool SplitUrl(const std::string& url, std::string* host, std::string* path) {
  constexpr const char* kScheme = "https://";
  if (url.compare(0, 8, kScheme) != 0) {
    return false;
  }
  const size_t slash = url.find('/', 8);
  *host = url.substr(8, slash == std::string::npos ? std::string::npos : slash - 8);
  *path = slash == std::string::npos ? "/" : url.substr(slash);
  return !host->empty() && host->find_first_of(":@ ") == std::string::npos;
}

#if !defined(__SWITCH__)

bool Request(const std::string&, const std::string&, const std::string&, const std::string&, const std::string&,
             Reply* reply, size_t, const BodySink&, int) {
  reply->error = "not on the console";
  return false;
}

bool StartBackgroundThread(void (*)(void*), void*, size_t, const char*) { return false; }

#else

namespace {

std::mutex g_ssl_mutex;
bool g_ssl = false;

bool SslReady() {
  std::lock_guard<std::mutex> lock(g_ssl_mutex);
  if (!g_ssl) {
    g_ssl = R_SUCCEEDED(sslInitialize(2));
  }
  return g_ssl;
}

// Header value, case-insensitive name, from the raw header block.
std::string Header(const std::string& head, const char* name) {
  const size_t n = std::strlen(name);
  size_t at = 0;
  while ((at = head.find("\r\n", at)) != std::string::npos) {
    at += 2;
    if (head.size() > at + n && strncasecmp(head.c_str() + at, name, n) == 0 && head[at + n] == ':') {
      size_t v = at + n + 1;
      while (v < head.size() && head[v] == ' ') ++v;
      const size_t end = head.find("\r\n", v);
      return head.substr(v, end == std::string::npos ? std::string::npos : end - v);
    }
  }
  return {};
}

struct ThreadStart {
  void (*entry)(void*);
  void* arg;
  char name[32];
};

void ThreadTrampoline(void* p) {
  ThreadStart start = *static_cast<ThreadStart*>(p);
  delete static_cast<ThreadStart*>(p);
  RexSwitchPerfSetThreadName(threadGetCurHandle(), start.name);
  start.entry(start.arg);
}

}  // namespace

bool StartBackgroundThread(void (*entry)(void*), void* arg, size_t stack_size, const char* name) {
  auto* start = new ThreadStart{entry, arg, {}};
  std::snprintf(start->name, sizeof(start->name), "%s", name);
  auto* thread = new Thread;  // lives as long as the thread (for the life of the program)
  if (R_FAILED(threadCreate(thread, ThreadTrampoline, start, nullptr, stack_size, 0x3F, -2))) {
    delete start;
    delete thread;
    return false;
  }
  if (R_FAILED(threadStart(thread))) {
    threadClose(thread);
    delete start;
    delete thread;
    return false;
  }
  return true;
}

bool Request(const std::string& host, const std::string& method, const std::string& path,
             const std::string& extra_headers, const std::string& body, Reply* reply, size_t max_body,
             const BodySink& on_body, int timeout_s) {
  *reply = Reply{};
  if (!SslReady()) {
    reply->error = "the ssl service is not available";
    return false;
  }
  addrinfo hints{}, *found = nullptr;
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host.c_str(), "443", &hints, &found) != 0 || !found) {
    reply->error = "no address for " + host + " (offline?)";
    return false;
  }
  const int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    freeaddrinfo(found);
    reply->error = "no socket";
    return false;
  }
  timeval tv{timeout_s, 0};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  const bool connected = connect(fd, found->ai_addr, found->ai_addrlen) == 0;
  freeaddrinfo(found);
  if (!connected) {
    close(fd);
    reply->error = "no connection to " + host;
    return false;
  }

  bool answered = false;
  SslContext ctx{};
  SslConnection conn{};
  if (R_FAILED(sslCreateContext(&ctx, SslVersion_Auto))) {
    close(fd);
    reply->error = "no ssl context";
    return false;
  }
  if (R_FAILED(sslContextCreateConnection(&ctx, &conn))) {
    close(fd);
    sslContextClose(&ctx);
    reply->error = "no ssl connection";
    return false;
  }
  // The socket now belongs to the ssl service (closed with the connection).
  if (socketSslConnectionSetSocketDescriptor(&conn, fd) == -1 && errno != ENOENT) {
    close(fd);
    reply->error = "the ssl service did not take the socket";
  } else {
    sslConnectionSetHostName(&conn, host.c_str(), host.size());
    sslConnectionSetIoMode(&conn, SslIoMode_Blocking);
    const Result hs = sslConnectionDoHandshake(&conn, nullptr, nullptr, nullptr, 0);
    if (R_FAILED(hs)) {
      char text[64];
      std::snprintf(text, sizeof(text), "TLS handshake with %s failed: 0x%x", host.c_str(), hs);
      reply->error = text;
    } else {
      std::string request = method + " " + path + " HTTP/1.0\r\nHost: " + host +
                            "\r\nUser-Agent: mw3nx\r\nConnection: close\r\n" + extra_headers;
      if (!body.empty() || method == "POST") {
        request += "Content-Length: " + std::to_string(body.size()) + "\r\n";
      }
      request += "\r\n" + body;
      u32 written = 0;
      size_t sent = 0;
      while (sent < request.size() &&
             R_SUCCEEDED(sslConnectionWrite(&conn, request.data() + sent, request.size() - sent, &written)) &&
             written > 0) {
        sent += written;
      }
      if (sent != request.size()) {
        reply->error = "the request was not sent";
      } else {
        std::vector<char> buf(64 * 1024);
        std::string head;
        bool in_body = false;
        bool stop = false;
        while (!stop) {
          u32 got = 0;
          if (R_FAILED(sslConnectionRead(&conn, buf.data(), buf.size(), &got)) || got == 0) {
            break;  // the server closed the connection: the end of the body
          }
          const char* data = buf.data();
          size_t size = got;
          if (!in_body) {
            head.append(data, size);
            const size_t end = head.find("\r\n\r\n");
            if (end == std::string::npos) {
              if (head.size() > 32 * 1024) break;
              continue;
            }
            in_body = true;
            answered = head.compare(0, 7, "HTTP/1.") == 0 && head.size() > 12;
            if (!answered) break;
            reply->status = std::atoi(head.c_str() + 9);
            reply->location = Header(head, "location");
            reply->length = std::strtoull(Header(head, "content-length").c_str(), nullptr, 10);
            const std::string rest = head.substr(end + 4);
            head.resize(end + 2);
            if (rest.empty()) continue;
            if (on_body) {
              stop = !on_body(rest.data(), rest.size());
            } else {
              reply->body.append(rest, 0, max_body);
            }
            continue;
          }
          if (on_body) {
            stop = !on_body(data, size);
          } else if (reply->body.size() < max_body) {
            reply->body.append(data, std::min(size, max_body - reply->body.size()));
          }
        }
        if (!answered && reply->error.empty()) {
          reply->error = "no HTTP answer from " + host;
        }
      }
    }
  }
  sslConnectionClose(&conn);
  sslContextClose(&ctx);
  return answered;
}

#endif

}  // namespace mw2mp::https

// The phone server without its port: the functions that answer a request, on a connection to this process over 127.0.0.1.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>

#include <ws2tcpip.h>

#include <condition_variable>
#include <mutex>
#include <thread>

#include "unit.hpp"

// What the server would do to this PC is only written down here. Its port is opened on 127.0.0.1 alone.
namespace testos {
using namespace ::os;

struct {
  std::mutex mu;
  std::condition_variable changed;
  std::vector<std::string> log;
  bool answered = true;
} fake;

void note(const std::string& what) {
  std::lock_guard<std::mutex> lock(fake.mu);
  fake.log.push_back(what);
  fake.changed.notify_all();
}
void prepare_firewall(int, const std::vector<LanAddr>&) {
  note("firewall");
  std::unique_lock<std::mutex> lock(fake.mu);
  fake.changed.wait(lock, [] { return fake.answered; });
}
void open_target(const std::string&) {
  note("browser");
}
std::FILE* open_read(const fs::path& p) {
  if (p.filename() == "error.webm") throw std::runtime_error("made-up error");
  return ::os::open_read(p);
}
std::vector<LanAddr> lan_ipv4() {
  return {};
}
sock_t bind_tcp(int port, std::string& err) {
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(u_short(port));
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  BOOL one = TRUE;
  setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&one), sizeof one);
  if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0) return sock_t(s);
  err = "in use";
  closesocket(s);
  return BAD_SOCK;
}
}
#define os testos
#include "../src/server.cpp"

namespace {

// Two ends of one connection. The port is chosen by Windows and only reachable from this PC.
struct Pair {
  SOCKET client = INVALID_SOCKET, server = INVALID_SOCKET;
  Pair() {
    expect(os::net_init(), "sockets");
    SOCKET l = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int n = sizeof a;
    bool ok = bind(l, reinterpret_cast<sockaddr*>(&a), n) == 0 && listen(l, 1) == 0 && getsockname(l, reinterpret_cast<sockaddr*>(&a), &n) == 0;
    client = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    ok = ok && connect(client, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0;
    server = accept(l, nullptr, nullptr);
    closesocket(l);
    DWORD wait = 5000;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&wait), sizeof wait);
    expect(ok && server != INVALID_SOCKET, "a connection");
  }
  ~Pair() {
    closesocket(client);
    closesocket(server);
  }
  Pair(const Pair&) = delete;
  Pair& operator=(const Pair&) = delete;
};

// A folder like a scanned collection, and the state that run_server would make for it.
void use_folder(const fs::path& dir) {
  g_root = dir;
  g_canonRoot = fs::canonical(dir);
  g_token = "abcdefgh";
  g_wrongTokens.byIp.clear();
  fs::create_directories(dir / THUMB_DIR);
  write_atomic(dir / OUTPUT_HTML, "<html>page</html>");
  write_atomic(dir / "film.webm", "0123456789");
}

// The whole answer to one request, up to the end of the connection.
std::string ask(const std::string& path, const std::string& headers = "", const std::string& method = "GET") {
  Pair p;
  std::string req = method + " /" + g_token + "/" + path + " HTTP/1.1\r\nHost: x\r\nConnection: close\r\n" + headers + "\r\n";
  send(p.client, req.data(), int(req.size()), 0);
  serve_conn(os::sock_t(p.server));
  shutdown(p.server, SD_BOTH);
  std::string out;
  char buf[4096];
  for (int n; (n = recv(p.client, buf, sizeof buf, 0)) > 0;) out.append(buf, std::size_t(n));
  return out;
}

bool has(const std::string& s, std::string_view part) {
  return s.find(part) != std::string::npos;
}

}

static UnitTest answers("server: page, video part, unknown file and wrong address", [](const fs::path& dir) {
  use_folder(dir);
  std::string page = ask("");
  expect(page.starts_with("HTTP/1.1 200 OK\r\n") && page.ends_with("\r\n\r\n<html>page</html>"), "the page");
  std::string part = ask("film.webm", "Range: bytes=2-4\r\n");
  expect(part.starts_with("HTTP/1.1 206 ") && has(part, "Content-Range: bytes 2-4/10\r\n") && part.ends_with("\r\n\r\n234"), "a part of the video");
  expect(ask("film.webm", "Range: bytes=10-\r\n").starts_with("HTTP/1.1 416 "), "a part after the end");
  expect(ask(".thumbnails/options.json").starts_with("HTTP/1.1 404 "), "a private file");
  expect(ask("../film.webm").starts_with("HTTP/1.1 404 "), "a path out of the folder");
  std::string head = ask("film.webm", "", "HEAD");
  expect(head.starts_with("HTTP/1.1 200 ") && head.ends_with("\r\n\r\n"), "HEAD sends no content");
});

static std::string header(const std::string& answer, const std::string& name) {
  std::size_t p = answer.find("\r\n" + name + ": ");
  return p == std::string::npos ? std::string() : answer.substr(p + name.size() + 4, answer.find("\r\n", p + 2) - p - name.size() - 4);
}

static UnitTest notModified("server: the phone keeps pages and previews, and gets a changed one again", [](const fs::path& dir) {
  use_folder(dir);
  const std::string dat = ".thumbnails/0123456789abcdef.dat";
  write_atomic(dir / dat, "RIFF0000WEBP1");
  write_atomic(dir / ".thumbnails/0123456789abcdef.orig.vtt", "WEBVTT\n");
  for (const std::string& path : {std::string(), dat, std::string(".thumbnails/0123456789abcdef.orig.vtt")}) {
    std::string first = ask(path), tag = header(first, "ETag");
    expect(first.starts_with("HTTP/1.1 200 ") && tag.size() > 4 && header(first, "Cache-Control") == "no-cache", "a tag for " + path);
    for (const std::string& list : {tag, "W/" + tag, "\"x\", " + tag + " ", std::string("*")}) {
      std::string again = ask(path, "If-None-Match: " + list + "\r\n");
      expect(again.starts_with("HTTP/1.1 304 ") && header(again, "ETag") == tag, "304 for " + list);
      expect(again.ends_with("\r\n\r\n") && !has(again, "Content-Length"), "304 has no content");
    }
    expect(ask(path, "If-None-Match: \"x\"\r\n").starts_with("HTTP/1.1 200 "), "another tag gets the file");
  }
  std::string tag = header(ask(dat), "ETag");
  Sleep(20);
  write_atomic(dir / dat, "RIFF0000WEBP2");
  std::string changed = ask(dat, "If-None-Match: " + tag + "\r\n");
  expect(changed.starts_with("HTTP/1.1 200 ") && changed.ends_with("WEBP2") && header(changed, "ETag") != tag, "a new preview of the same size");
  tag = header(changed, "ETag");
  expect(ask(dat, "Range: bytes=0-3\r\nIf-Range: " + tag + "\r\n").starts_with("HTTP/1.1 206 "), "a part of the same file");
  expect(ask(dat, "Range: bytes=0-3\r\nIf-Range: \"old\"\r\n").starts_with("HTTP/1.1 200 "), "the whole file when it changed");
  std::string video = ask("film.webm", "If-None-Match: *\r\n");
  expect(video.starts_with("HTTP/1.1 200 ") && header(video, "ETag").empty() && header(video, "Cache-Control").empty(), "videos are as before");
});

static UnitTest keepAlive("server: a 304 and the next answer on the same connection", [](const fs::path& dir) {
  use_folder(dir);
  std::string tag = header(ask(""), "ETag");
  Pair p;
  std::string one = "GET /" + g_token + "/ HTTP/1.1\r\nIf-None-Match: " + tag + "\r\n\r\n";
  std::string req = one + "GET /" + g_token + "/film.webm HTTP/1.1\r\nConnection: close\r\n\r\n";
  send(p.client, req.data(), int(req.size()), 0);
  serve_conn(os::sock_t(p.server));
  shutdown(p.server, SD_BOTH);
  std::string out;
  char buf[4096];
  for (int n; (n = recv(p.client, buf, sizeof buf, 0)) > 0;) out.append(buf, std::size_t(n));
  expect(out.starts_with("HTTP/1.1 304 ") && has(out, "\r\n\r\nHTTP/1.1 200 OK\r\n") && out.ends_with("0123456789"), "both answers, one after the other");
});

namespace {

using testos::fake;

bool wait_log(std::size_t n) {
  std::unique_lock<std::mutex> lock(fake.mu);
  return fake.changed.wait_for(lock, std::chrono::seconds(5), [&] { return fake.log.size() >= n; });
}

void answer(bool yes) {
  std::lock_guard<std::mutex> lock(fake.mu);
  fake.answered = yes;
  fake.changed.notify_all();
}

// The server itself on a free port of 127.0.0.1, until stop() or the end of the test.
struct Running {
  int port = 0, rc = -1;
  std::atomic<bool> ended{false};
  std::thread thread;
  explicit Running(const fs::path& dir) {
    std::string err;
    os::net_init();
    SOCKET s = SOCKET(os::bind_tcp(0, err));
    sockaddr_in a{};
    int n = sizeof a;
    getsockname(s, reinterpret_cast<sockaddr*>(&a), &n);
    port = ntohs(a.sin_port);
    closesocket(s);
    thread = std::thread([this, dir] {
      rc = serve(dir, port);
      ended = true;
    });
  }
  bool stop() {
    ULONGLONG start = GetTickCount64();
    serve_stop();
    while (!ended && GetTickCount64() - start < 1000) Sleep(10);
    return ended && GetTickCount64() - start < 1000;
  }
  ~Running() {
    answer(true);
    serve_stop();
    thread.join();
  }
  SOCKET connect_to() {
    SOCKET c = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(u_short(port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    DWORD wait = 5000;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&wait), sizeof wait);
    for (int i = 0; i < 20; i++)
      if (connect(c, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0) return c;
    throw std::runtime_error("the server does not listen");
  }
  // The answer up to the end of the page, or what came of it within `ms`.
  static std::string read(SOCKET c, DWORD ms = 5000) {
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
    std::string out;
    char buf[4096];
    for (int n; !out.ends_with("</html>") && (n = recv(c, buf, sizeof buf, 0)) > 0;) out.append(buf, std::size_t(n));
    return out;
  }
  // Asks for the page.
  static std::string get(SOCKET c, DWORD ms = 5000) {
    std::string req = "GET /" + g_token + "/ HTTP/1.1\r\n\r\n";
    send(c, req.data(), int(req.size()), 0);
    return read(c, ms);
  }
};

}

static UnitTest portFirst("server: a port that is in use is told before the firewall is asked about", [](const fs::path& dir) {
  use_folder(dir);
  os::net_init();
  std::string err;
  SOCKET other = SOCKET(os::bind_tcp(0, err));
  sockaddr_in a{};
  int n = sizeof a;
  getsockname(other, reinterpret_cast<sockaddr*>(&a), &n);
  expect_same(serve(dir, ntohs(a.sin_port)), 1, "the exit code");
  closesocket(other);
  expect(fake.log.empty(), "no question and no browser");
});

static UnitTest stopWhileAsked("server: Stop does not wait for the answer about the firewall", [](const fs::path& dir) {
  use_folder(dir);
  answer(false);
  {
    Running first(dir);
    expect(wait_log(1), "the question");
    expect(first.stop(), "the server ends while the question is open");
    expect_same(first.rc, 0, "its exit code");
    Running second(dir);
    Sleep(200);
    expect_same(fake.log.size(), 1u, "a new start does not ask a second time while the first question is open");
    expect(!second.ended, "the new server waits");
    answer(true);
    expect(wait_log(3), "then it asks and opens the page");
    expect(fake.log == std::vector<std::string>{"firewall", "firewall", "browser"}, "in this order");
    SOCKET c = second.connect_to();
    expect(Running::get(c).starts_with("HTTP/1.1 200 "), "the page");
    expect(second.stop(), "the running server stops with an open connection");
    closesocket(c);
  }
});

static UnitTest limit("server: at most 64 connections at a time, the next one waits for its turn", [](const fs::path& dir) {
  use_folder(dir);
  Running r(dir);
  std::vector<SOCKET> open;
  for (std::size_t i = 0; i < MAX_CLIENTS; i++) {
    open.push_back(r.connect_to());
    expect(Running::get(open.back()).starts_with("HTTP/1.1 200 "), "an answer for connection " + std::to_string(i + 1));
  }
  SOCKET next = r.connect_to();
  expect(Running::get(next, 500).empty(), "no answer for one more");
  {
    std::lock_guard<std::mutex> lock(g_run.mu);
    expect_same(g_run.clients.size(), MAX_CLIENTS, "connections");
  }
  expect(Running::get(open[0]).starts_with("HTTP/1.1 200 "), "the others still work");
  closesocket(open[0]);
  open[0] = next;
  expect(Running::read(next).starts_with("HTTP/1.1 200 "), "its answer comes when one is free");
  SOCKET waiting = r.connect_to();
  expect(r.stop(), "the full server stops at once");
  for (SOCKET s : open) closesocket(s);
  closesocket(waiting);
});

static UnitTest slow("server: a request that never comes to its end loses its connection", [](const fs::path& dir) {
  use_folder(dir);
  g_requestTime = std::chrono::milliseconds(400);
  Running r(dir);
  SOCKET c = r.connect_to();
  auto start = std::chrono::steady_clock::now();
  bool closed = false;
  for (int i = 0; i < 100 && !closed; i++) {
    send(c, "G", 1, 0);
    DWORD wait = 50;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&wait), sizeof wait);
    char b;
    closed = recv(c, &b, 1, 0) == 0 || WSAGetLastError() == WSAECONNRESET || WSAGetLastError() == WSAECONNABORTED;
  }
  auto took = std::chrono::steady_clock::now() - start;
  expect(closed && took > std::chrono::milliseconds(300) && took < std::chrono::seconds(3), "the end after the time limit");
  closesocket(c);
  SOCKET good = r.connect_to();
  expect(Running::get(good).starts_with("HTTP/1.1 200 "), "others are answered");
  closesocket(good);
});

static UnitTest oneFails("server: an error in one connection does not end the others", [](const fs::path& dir) {
  use_folder(dir);
  write_atomic(dir / "error.webm", "x");
  Running r(dir);
  SOCKET good = r.connect_to(), bad = r.connect_to();
  expect(Running::get(good).starts_with("HTTP/1.1 200 "), "an answer before");
  std::string req = "GET /" + g_token + "/error.webm HTTP/1.1\r\n\r\n";
  send(bad, req.data(), int(req.size()), 0);
  expect(Running::read(bad).empty(), "the connection with the error ends");
  expect(Running::get(good).starts_with("HTTP/1.1 200 "), "the other one still works");
  expect(r.stop(), "the server stops");
  closesocket(good);
  closesocket(bad);
});

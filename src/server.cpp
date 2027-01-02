#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <limits>
#include <mutex>
#include <thread>

#include "core.hpp"

namespace {

constexpr std::size_t CHUNK = 64 * 1024;
constexpr int MAX_WRONG_TOKENS = 10;
constexpr std::chrono::seconds WRONG_TOKEN_WINDOW{60};
constexpr std::chrono::milliseconds ACCEPT_RETRY_DELAY{100};
// Each connection has a thread. A browser uses about 6, so this is enough for ten devices; more of them wait until one is free.
constexpr std::size_t MAX_CLIENTS = 64;
// A request that takes longer to arrive ends its connection, so that nobody can hold all of them without asking for anything.
std::chrono::milliseconds g_requestTime{30000};

fs::path g_root;
fs::path g_canonRoot;
std::string g_token;

struct {
  std::mutex mu;
  bool loaded = false;
  fs::file_time_type mtime{};
  std::uintmax_t size = 0;
  std::map<std::string, std::string> mime;
} g_manifest;

struct {
  std::mutex mu;
  // Notified for everything below.
  std::condition_variable changed;
  bool stop = false, askingFirewall = false;
  int port = 0;
  std::vector<os::sock_t> clients;
} g_run;

struct WrongTokens {
  std::chrono::steady_clock::time_point since;
  int count = 0;
};

struct {
  std::mutex mu;
  std::map<std::uint32_t, WrongTokens> byIp;
} g_wrongTokens;

std::string stealth_mime(const std::string& rel) {
  fs::path p = g_root / THUMB_DIR / "manifest.json";
  std::error_code ec;
  fs::file_time_type mt = fs::last_write_time(p, ec);
  if (ec) return {};
  std::uintmax_t sz = fs::file_size(p, ec);
  std::lock_guard<std::mutex> lock(g_manifest.mu);
  if (!g_manifest.loaded || g_manifest.mtime != mt || g_manifest.size != sz) {
    g_manifest.mime.clear();
    try {
      Manifest m = read_manifest(g_root);
      for (const auto& [k, e] : m.files) g_manifest.mime[k] = e.mime;
      for (const auto& [k, e] : m.artistFiles) g_manifest.mime[k] = e.mime;
    } catch (const std::exception& e) {
      warn(std::string("manifest.json is unreadable: ") + e.what());
    }
    g_manifest.loaded = true;
    g_manifest.mtime = mt;
    g_manifest.size = sz;
  }
  auto it = g_manifest.mime.find(rel);
  return it != g_manifest.mime.end() && known_mime(it->second) ? it->second : std::string();
}

std::string allowed_type(const std::string& rel) {
  if (rel == OUTPUT_HTML) return "text/html; charset=utf-8";
  std::string top = lower_ascii(rel.substr(0, rel.find('/')));
  if (top == THUMB_DIR && rel.size() == 12 + 16 + 4 && is_hex16(rel.substr(12, 16)) && rel.compare(28, 4, ".dat") == 0)
    return "image/webp";
  std::string hash, code;
  if (top == THUMB_DIR && rel.size() > 12 && rel.find('/', 12) == std::string::npos && sub_track_name(std::string_view(rel).substr(12), hash, code))
    return "text/vtt; charset=utf-8";
  if (top == THUMB_DIR && rel.compare(top.size(), std::string::npos, std::string("/") + SUB_TEXT) == 0) return "text/javascript; charset=utf-8";
  if (top == "src" || rel.front() == '.' || rel.find("/.") != std::string::npos) return {};
  std::string mime = stealth_mime(rel);
  if (!mime.empty()) return mime;
  const MediaType* mt = media_type(ext_lower(rel));
  if (mt && ((mt->opt & D_VIDEO) || (mt->opt == D_ARTIST && ieq(top, ARTIST_DIR)))) return mt->mime;
  return {};
}

bool url_decode(std::string_view in, std::string& out) {
  auto hexv = [](char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
  };
  for (std::size_t i = 0; i < in.size(); i++) {
    if (in[i] != '%') {
      out += in[i];
      continue;
    }
    if (i + 2 >= in.size() || hexv(in[i + 1]) < 0 || hexv(in[i + 2]) < 0) return false;
    out += char(hexv(in[i + 1]) * 16 + hexv(in[i + 2]));
    i += 2;
  }
  for (std::size_t i = 0; i < out.size();) {
    unsigned char c = (unsigned char)out[i];
    std::size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (n == 0 || i + n > out.size()) return false;
    for (std::size_t k = 1; k < n; k++)
      if (((unsigned char)out[i + k] & 0xC0) != 0x80) return false;
    i += n;
  }
  return true;
}

std::string resolve(const std::string& rel, fs::path& full) {
  if (rel.empty() || rel.find_first_of(std::string("\\:\0", 3)) != std::string::npos) return {};
  std::size_t start = 0;
  for (;;) {
    std::size_t slash = rel.find('/', start);
    std::string_view seg = std::string_view(rel).substr(start, slash == std::string::npos ? std::string::npos : slash - start);
    if (seg.empty() || seg == "." || seg == "..") return {};
    if (slash == std::string::npos) break;
    start = slash + 1;
  }
  std::error_code ec;
  full = fs::canonical(g_root / u8p(rel), ec);
  if (ec || !fs::is_regular_file(full, ec)) return {};
  fs::path r = full.lexically_relative(g_canonRoot);
  if (r.empty() || r.is_absolute() || *r.begin() == "..") return {};
  return u8s(r);
}

struct Range {
  int status;
  std::uint64_t start;
  std::uint64_t len;
};

bool parse_u64(std::string_view s, std::uint64_t& v) {
  v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    std::uint64_t d = std::uint64_t(c - '0');
    v = v > (std::numeric_limits<std::uint64_t>::max() - d) / 10 ? std::numeric_limits<std::uint64_t>::max() : v * 10 + d;
  }
  return true;
}

Range parse_range(std::string_view h, std::uint64_t size) {
  Range full{200, 0, size};
  while (!h.empty() && (h.front() == ' ' || h.front() == '\t')) h.remove_prefix(1);
  while (!h.empty() && (h.back() == ' ' || h.back() == '\t')) h.remove_suffix(1);
  if (h.substr(0, 6) != "bytes=" || h.find(',') != std::string_view::npos) return full;
  h.remove_prefix(6);
  std::size_t dash = h.find('-');
  if (dash == std::string_view::npos) return full;
  std::string_view a = h.substr(0, dash), b = h.substr(dash + 1);
  std::uint64_t first, last;
  if (!parse_u64(a, first) || !parse_u64(b, last) || (a.empty() && b.empty())) return full;
  if (a.empty()) {
    if (last == 0 || size == 0) return {416, 0, 0};
    std::uint64_t start = last >= size ? 0 : size - last;
    return {206, start, size - start};
  }
  if (!b.empty() && last < first) return full;
  if (first >= size) return {416, 0, 0};
  std::uint64_t end = b.empty() || last >= size ? size - 1 : last;
  return {206, first, end - first + 1};
}

bool send_str(os::sock_t s, const std::string& data) {
  return os::send_all(s, data.data(), data.size());
}

bool send_simple(os::sock_t s, const char* status, const std::string& extra, const std::string& body, bool withBody) {
  return send_str(s, std::string("HTTP/1.1 ") + status + "\r\n" + extra + "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" +
                         (withBody ? body : std::string()));
}

bool is_wrong_token(const std::string& path) {
  std::string first = path.substr(0, path.find('/', 1));
  return first.size() == g_token.size() + 1 && first.compare(1, std::string::npos, g_token) != 0 &&
         std::all_of(first.begin() + 1, first.end(), [](char c) { return c >= 'a' && c <= 'z'; });
}

bool ip_blocked(std::uint32_t ip, bool wrongToken) {
  auto now = std::chrono::steady_clock::now();
  std::lock_guard<std::mutex> lock(g_wrongTokens.mu);
  std::erase_if(g_wrongTokens.byIp, [&](const auto& kv) { return now - kv.second.since >= WRONG_TOKEN_WINDOW; });
  auto it = g_wrongTokens.byIp.find(ip);
  if (it != g_wrongTokens.byIp.end() && it->second.count >= MAX_WRONG_TOKENS) return true;
  if (wrongToken) g_wrongTokens.byIp.try_emplace(ip, WrongTokens{now}).first->second.count++;
  return false;
}

// The header lines that change the answer.
struct Request {
  std::string target, range, ifRange, ifNoneMatch;
};

bool lists_tag(std::string_view list, std::string_view tag) {
  while (!list.empty()) {
    std::size_t comma = list.find(',');
    std::string_view one = list.substr(0, comma);
    while (!one.empty() && (one.front() == ' ' || one.front() == '\t')) one.remove_prefix(1);
    while (!one.empty() && (one.back() == ' ' || one.back() == '\t')) one.remove_suffix(1);
    if (one.starts_with("W/")) one.remove_prefix(2);
    if (one == "*" || one == tag) return true;
    list.remove_prefix(comma == std::string_view::npos ? list.size() : comma + 1);
  }
  return false;
}

bool respond(os::sock_t s, std::uint32_t ip, const Request& req, bool withBody) {
  std::string path = req.target.substr(0, req.target.find_first_of("?#"));
  if (ip_blocked(ip, is_wrong_token(path)))
    return send_simple(s, "429 Too Many Requests", "Retry-After: " + std::to_string(WRONG_TOKEN_WINDOW.count()) + "\r\n", "", withBody);
  std::string prefix = "/" + g_token + "/";
  if (path == prefix.substr(0, prefix.size() - 1)) return send_simple(s, "301 Moved Permanently", "Location: " + prefix + "\r\n", "", withBody);
  if (path.compare(0, prefix.size(), prefix) == 0) path.erase(0, prefix.size() - 1);
  else path.clear();
  std::string decoded;
  fs::path full;
  std::string rel, ctype;
  if (path == "/") rel = resolve(OUTPUT_HTML, full);
  else if (path.size() > 1 && path[0] == '/' && url_decode(std::string_view(path).substr(1), decoded)) rel = resolve(decoded, full);
  if (!rel.empty()) ctype = allowed_type(rel);
  // Pages, pictures and subtitles are kept by the phone, which then only asks whether they changed. Videos are as before.
  bool kept = !ctype.empty() && !ctype.starts_with("video/") && !ctype.starts_with("audio/");
  // Read before the file is opened: when it is replaced in between, the tag fits neither file and the next request gets the new one.
  std::int64_t time = kept ? os::mtime_ticks(full) : 0;
  std::FILE* f = ctype.empty() ? nullptr : os::open_read(full);
  if (!f) return send_simple(s, "404 Not Found", "Content-Type: text/plain; charset=utf-8\r\n", "404 Not Found", withBody);
  std::uint64_t size = os::open_size(f);
  std::string tag = "\"" + std::to_string(size) + "-" + std::to_string(time) + "\"";
  std::string keep = kept ? "ETag: " + tag + "\r\nCache-Control: no-cache\r\n" : std::string();
  if (kept && lists_tag(req.ifNoneMatch, tag)) {
    std::fclose(f);
    return send_str(s, "HTTP/1.1 304 Not Modified\r\n" + keep + "\r\n");
  }

  Range r = parse_range(kept && !req.ifRange.empty() && req.ifRange != tag ? std::string() : req.range, size);
  std::string h = r.status == 206 ? "HTTP/1.1 206 Partial Content\r\n" : r.status == 416 ? "HTTP/1.1 416 Range Not Satisfiable\r\n" : "HTTP/1.1 200 OK\r\n";
  h += "Content-Length: " + std::to_string(r.len) + "\r\nAccept-Ranges: bytes\r\n";
  if (r.status == 416) {
    std::fclose(f);
    return send_str(s, h + "Content-Range: bytes */" + std::to_string(size) + "\r\n\r\n");
  }
  h += "Content-Type: " + ctype + "\r\n";
  if (r.status == 206)
    h += "Content-Range: bytes " + std::to_string(r.start) + "-" + std::to_string(r.start + r.len - 1) + "/" + std::to_string(size) + "\r\n";
  h += keep + "\r\n";
  bool ok = send_str(s, h);
  if (ok && withBody && r.len > 0) {
    std::vector<char> buf(CHUNK);
    std::uint64_t remaining = r.len;
    ok = os::seek(f, r.start);
    while (ok && remaining > 0) {
      std::size_t want = remaining < CHUNK ? std::size_t(remaining) : CHUNK;
      std::size_t got = std::fread(buf.data(), 1, want, f);
      if (got == 0) ok = false;
      else ok = os::send_all(s, buf.data(), got);
      remaining -= got;
    }
  }
  std::fclose(f);
  return ok;
}

void serve_conn(os::sock_t s) {
  std::uint32_t ip = os::peer_ipv4(s);
  std::string buf;
  char tmp[8192];
  for (;;) {
    std::size_t end;
    auto start = std::chrono::steady_clock::now();
    while ((end = buf.find("\r\n\r\n")) == std::string::npos) {
      if (buf.size() > 32 * 1024 || std::chrono::steady_clock::now() - start > g_requestTime) return;
      long n = os::recv_some(s, tmp, sizeof tmp);
      if (n <= 0) return;
      buf.append(tmp, std::size_t(n));
    }
    std::string head = buf.substr(0, end);
    buf.erase(0, end + 4);
    std::size_t eol = head.find("\r\n");
    std::string line = head.substr(0, eol);
    std::size_t sp1 = line.find(' '), sp2 = line.rfind(' ');
    if (sp1 == std::string::npos || sp2 == sp1) break;
    std::string method = line.substr(0, sp1), version = line.substr(sp2 + 1), connection;
    Request req{line.substr(sp1 + 1, sp2 - sp1 - 1), {}, {}, {}};
    bool hasBody = false;
    for (std::size_t p = eol; p != std::string::npos && p < head.size();) {
      std::size_t next = head.find("\r\n", p + 2);
      std::string hl = head.substr(p + 2, next == std::string::npos ? std::string::npos : next - p - 2);
      p = next;
      std::size_t colon = hl.find(':');
      if (colon == std::string::npos) continue;
      std::string name = lower_ascii(hl.substr(0, colon));
      std::string value = hl.substr(colon + 1);
      while (!value.empty() && value.front() == ' ') value.erase(0, 1);
      if (name == "range") req.range = value;
      else if (name == "if-range") req.ifRange = value;
      else if (name == "if-none-match") req.ifNoneMatch = value;
      else if (name == "connection") connection = lower_ascii(value);
      else if ((name == "content-length" && value != "0") || name == "transfer-encoding") hasBody = true;
    }
    bool keep = version == "HTTP/1.1" ? connection != "close" : connection == "keep-alive";
    bool ok;
    if (method == "GET" || method == "HEAD") {
      ok = respond(s, ip, req, method == "GET");
    } else {
      ok = send_simple(s, "501 Not Implemented", "Connection: close\r\n", "", true);
      keep = false;
    }
    if (!ok || !keep || hasBody) return;
  }
}

void release(os::sock_t s) {
  {
    std::lock_guard<std::mutex> lock(g_run.mu);
    g_run.clients.erase(std::find(g_run.clients.begin(), g_run.clients.end(), s));
    g_run.changed.notify_all();
  }
  os::close_sock(s);
}

void handle(os::sock_t s) {
  // It ends this connection and not the server.
  try {
    serve_conn(s);
  } catch (const std::exception& e) {
    warn(std::string("A connection was closed: ") + e.what());
  }
  release(s);
}

// The question of Windows about the firewall stays open until somebody answers it, so it has its own thread and Stop does not wait
// for it. Returns false when the server was stopped meanwhile.
bool firewall_done(int port, const std::vector<os::LanAddr>& lan) {
  std::unique_lock<std::mutex> lock(g_run.mu);
  // The question of a server that was stopped can still be open.
  g_run.changed.wait(lock, [] { return g_run.stop || !g_run.askingFirewall; });
  if (g_run.stop) return false;
  g_run.askingFirewall = true;
  std::thread([port, lan] {
    os::prepare_firewall(port, lan);
    std::lock_guard<std::mutex> done(g_run.mu);
    g_run.askingFirewall = false;
    g_run.changed.notify_all();
  }).detach();
  g_run.changed.wait(lock, [] { return g_run.stop || !g_run.askingFirewall; });
  return !g_run.stop;
}

int run_server(const fs::path& root, int port) {
  g_root = root;
  std::error_code ec;
  g_canonRoot = fs::canonical(root, ec);
  if (ec) {
    std::printf("[ERROR] Cannot open the collection folder: %s\n", ec.message().c_str());
    return 1;
  }
  if (!fs::exists(root / OUTPUT_HTML, ec)) {
    warn(std::string("\"") + OUTPUT_HTML + "\" does not exist yet. Run \"localreel scan\" first.");
  }
  // First, so that nobody is asked about the firewall for a port that another program has.
  std::string err;
  if (!os::net_init()) {
    std::printf("[ERROR] Socket initialization failed.\n");
    return 1;
  }
  os::sock_t ls = os::bind_tcp(port, err);
  if (ls == os::BAD_SOCK) {
    std::printf("[ERROR] Cannot open port %d: %s\n", port, err.c_str());
    return 1;
  }
  g_token = server_token(root);
  std::string local = "http://localhost:" + std::to_string(port) + "/" + g_token + "/";
  std::vector<os::LanAddr> lan = os::lan_ipv4();
  std::printf("========================================================\n");
  std::printf("  LOCALREEL - LOCAL PHONE SERVER\n");
  std::printf("========================================================\n");
  std::printf("Folder    : %s\n", u8s(root).c_str());
  std::printf("Port      : %d\n", port);
  std::printf("PC URL    : %s\n", local.c_str());
  if (lan.empty()) std::printf("Phone URL : [no LAN IPv4 detected - check the Wi-Fi / LAN connection]\n");
  for (const auto& a : lan) std::printf("Phone URL : http://%s:%d/%s/  (%s)\n", a.ip.c_str(), port, g_token.c_str(), a.iface.c_str());
  std::printf("\nNotes:\n");
  std::printf("- The phone must be on the same Wi-Fi / network as the PC.\n");
  std::printf("- The URL contains an access token; anyone with the full URL can open the catalog.\n");
  std::printf("  Delete \"token\" from %s/options.json to issue a new one.\n", THUMB_DIR);
  std::printf("- Only the catalog page, videos, .dat sprites, .vtt subtitles and their search text, Artist-main photos and registered disguised files are served.\n");
  std::printf("- Stop the server with Ctrl+C (CLI) or the Stop Server button (GUI).\n");
  std::printf("========================================================\n\n");
  std::fflush(stdout);
  if (!firewall_done(port, lan)) {
    os::close_sock(ls);
    std::printf("[INFO] Server stopped.\n");
    return 0;
  }
  if (!os::listen_tcp(ls, err)) {
    os::close_sock(ls);
    std::printf("[ERROR] Cannot open port %d: %s\n", port, err.c_str());
    return 1;
  }
  bool stop;
  {
    std::lock_guard<std::mutex> lock(g_run.mu);
    g_run.port = port;
    stop = g_run.stop;
  }
  if (!stop) {
    std::printf("[INFO] Server running on port %d (Range/206 supported).\n", port);
    std::fflush(stdout);
    os::open_target(local);
  }
  while (!stop) {
    {
      std::unique_lock<std::mutex> lock(g_run.mu);
      g_run.changed.wait(lock, [] { return g_run.stop || g_run.clients.size() < MAX_CLIENTS; });
      if (g_run.stop) break;
    }
    os::sock_t c = os::accept_conn(ls);
    std::unique_lock<std::mutex> lock(g_run.mu);
    stop = g_run.stop;
    if (stop) {
      lock.unlock();
      if (c != os::BAD_SOCK) os::close_sock(c);
      break;
    }
    if (c == os::BAD_SOCK) {
      lock.unlock();
      std::this_thread::sleep_for(ACCEPT_RETRY_DELAY);
      continue;
    }
    g_run.clients.push_back(c);
    lock.unlock();
    if (!os::spawn_detached(handle, c)) release(c);
  }
  os::close_sock(ls);
  {
    std::unique_lock<std::mutex> lock(g_run.mu);
    g_run.changed.wait(lock, [] { return g_run.clients.empty(); });
  }
  std::printf("[INFO] Server stopped.\n");
  return 0;
}

}

int serve(const fs::path& root, int port) {
  int rc = run_server(root, port);
  std::lock_guard<std::mutex> lock(g_run.mu);
  g_run.stop = false;
  g_run.port = 0;
  return rc;
}

void serve_stop() {
  int port;
  {
    std::lock_guard<std::mutex> lock(g_run.mu);
    g_run.stop = true;
    port = g_run.port;
  }
  // First, while the port still listens: a connection to a closed one takes Windows 2 s to refuse.
  if (port) os::wake_listener(port);
  std::lock_guard<std::mutex> lock(g_run.mu);
  for (os::sock_t c : g_run.clients) os::shutdown_sock(c);
  g_run.changed.notify_all();
}

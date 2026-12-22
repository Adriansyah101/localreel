#include <chrono>
#include <cstdio>
#include <cstring>
#include <exception>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <unistd.h>
#endif

#include "core.hpp"

#ifdef LOCALREEL_UPDATES

namespace {

constexpr const char* API_URL = "https://api.github.com/repos/Adriansyah101/localreel/releases/latest";
constexpr const char* USER_AGENT = "LocalReel-Updater";
constexpr std::uint64_t MAX_BYTES = 16ull << 20;
constexpr int MAX_REDIRECTS = 3;
constexpr const char* SUMS_NAME = "SHA256SUMS.txt";
constexpr const char* STAGE_DIR = "update";
constexpr const char* SKIP_FILE = "update_skip.txt";
constexpr const char* HOSTS[] = {"github.com", "api.github.com", "objects.githubusercontent.com",
                                 "release-assets.githubusercontent.com"};
#ifdef _WIN32
constexpr const char* BIN_NAME = "localreel.exe";
constexpr bool KEEP_OLD = true;
#else
constexpr const char* BIN_NAME = "localreel";
constexpr bool KEEP_OLD = false;
#endif

constexpr bool parse_semver(std::string_view s, unsigned (&v)[3]) {
  if (!s.empty() && s[0] == 'v') s.remove_prefix(1);
  for (int k = 0; k < 3; k++) {
    std::size_t i = 0;
    unsigned n = 0;
    for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; i++) {
      n = n * 10 + unsigned(s[i] - '0');
      if (n > 65535) return false;
    }
    if (i == 0 || (i > 1 && s[0] == '0')) return false;
    v[k] = n;
    s.remove_prefix(i);
    if (k < 2) {
      if (s.empty() || s[0] != '.') return false;
      s.remove_prefix(1);
    }
  }
  return s.empty();
}

constexpr bool version_matches_numbers() {
  unsigned v[3]{};
  return parse_semver(LOCALREEL_VERSION, v) && v[0] == LOCALREEL_VERSION_MAJOR && v[1] == LOCALREEL_VERSION_MINOR &&
         v[2] == LOCALREEL_VERSION_PATCH;
}
static_assert(version_matches_numbers(), "LOCALREEL_VERSION does not match the numbers in version.hpp");

int compare_semver(const unsigned (&a)[3], const unsigned (&b)[3]) {
  for (int k = 0; k < 3; k++)
    if (a[k] != b[k]) return a[k] < b[k] ? -1 : 1;
  return 0;
}

bool allowed_url(std::string_view u) {
  constexpr std::string_view scheme = "https://";
  if (u.substr(0, scheme.size()) != scheme) return false;
  for (char c : u)
    if (static_cast<unsigned char>(c) <= ' ' || c == '\\' || c == 0x7f) return false;
  std::string_view rest = u.substr(scheme.size());
  std::string_view host = rest.substr(0, rest.find_first_of("/?#"));
  if (host.find('@') != std::string_view::npos) return false;
  for (const char* h : HOSTS)
    if (host == h) return true;
  return false;
}

// Json keeps no value for true/false, so the flag is read from the text; a key seen twice is refused.
bool json_flag(std::string_view raw, std::string_view key, bool& value) {
  std::string pat = "\"" + std::string(key) + "\"";
  int found = 0;
  for (std::size_t p = raw.find(pat); p != std::string_view::npos; p = raw.find(pat, p + 1)) {
    std::size_t i = p + pat.size();
    while (i < raw.size() && (raw[i] == ' ' || raw[i] == '\t' || raw[i] == '\r' || raw[i] == '\n')) i++;
    if (i >= raw.size() || raw[i] != ':') continue;
    i++;
    while (i < raw.size() && (raw[i] == ' ' || raw[i] == '\t' || raw[i] == '\r' || raw[i] == '\n')) i++;
    if (raw.compare(i, 4, "true") == 0) value = true;
    else if (raw.compare(i, 5, "false") == 0) value = false;
    else return false;
    found++;
  }
  return found == 1;
}

std::string parse_head(std::string_view body, const Json& j, UpdateRelease& r) {
  if (j.kind != Json::Obj) return "the answer from GitHub is not valid";
  const Json* d = j.get("draft");
  const Json* p = j.get("prerelease");
  bool draft = true, pre = true;
  if (!d || d->kind != Json::Bool || !p || p->kind != Json::Bool || !json_flag(body, "draft", draft) ||
      !json_flag(body, "prerelease", pre))
    return "the release information from GitHub is incomplete";
  if (draft || pre) return "the newest release on GitHub is not a final release";
  std::string tag = j.str("tag_name");
  if (!parse_semver(tag, r.ver)) return "the release number '" + tag + "' is not in the form 1.2.3";
  r.version = std::to_string(r.ver[0]) + "." + std::to_string(r.ver[1]) + "." + std::to_string(r.ver[2]);
  return {};
}

std::string parse_assets(const Json& j, UpdateRelease& r) {
  const Json* assets = j.get("assets");
  if (!assets || assets->kind != Json::Arr) return "the release has no files";
  r.bin = {BIN_NAME, {}, 0};
  r.html = {TEMPLATE_HTML, {}, 0};
  r.sums = {SUMS_NAME, {}, 0};
  for (UpdateAsset* want : {&r.bin, &r.html, &r.sums}) {
    int count = 0;
    for (const Json& a : assets->a) {
      if (a.str("name") != want->name) continue;
      count++;
      const Json* size = a.get("size");
      want->url = a.str("browser_download_url");
      if (!size || size->kind != Json::Num || size->n < 1 || size->n > double(MAX_BYTES) || size->n != double(std::uint64_t(size->n)))
        return want->name + " in the release has a size outside 1 byte to 16 MiB";
      want->size = std::uint64_t(size->n);
      if (!allowed_url(want->url)) return want->name + " in the release has an unexpected download address";
    }
    if (count == 0)
      return want == &r.sums ? std::string("the release has no SHA256SUMS.txt, so its files cannot be checked")
                             : "the release has no " + want->name;
    if (count > 1) return "the release lists " + want->name + " more than once";
  }
  return {};
}

std::string parse_sums(std::string_view text, const std::vector<std::string>& names, std::vector<std::string>& hashes) {
  hashes.assign(names.size(), std::string());
  std::vector<int> seen(names.size(), 0);
  int lineNo = 0;
  for (std::size_t pos = 0; pos < text.size();) {
    std::size_t end = text.find('\n', pos);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(pos, end - pos);
    pos = end + 1;
    lineNo++;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty()) continue;
    std::string damaged = "line " + std::to_string(lineNo) + " of SHA256SUMS.txt is damaged";
    if (line.size() < 66) return damaged;
    std::string hex;
    for (std::size_t i = 0; i < 64; i++) {
      char c = line[i];
      if (c >= 'A' && c <= 'F') c = char(c - 'A' + 'a');
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return damaged;
      hex += c;
    }
    std::size_t sp = 64;
    while (sp < line.size() && line[sp] == ' ') sp++;
    if (sp == 64 || sp > 66 || sp == line.size()) return damaged;
    std::string_view name = line.substr(sp);
    for (std::size_t i = 0; i < names.size(); i++) {
      if (name != names[i]) continue;
      if (seen[i]++) return names[i] + " is listed twice in SHA256SUMS.txt";
      hashes[i] = hex;
    }
  }
  for (std::size_t i = 0; i < names.size(); i++)
    if (!seen[i]) return names[i] + " is missing from SHA256SUMS.txt";
  return {};
}

enum class Net { Ok, Offline, Limited, Failed };

Net fetch(const fs::path& curl, std::string url, int maxSec, const fs::path& dir, const std::string& outName, std::string& body,
          std::string& problem) {
  std::string limit = std::to_string(MAX_BYTES), connect = std::to_string(maxSec < 15 ? maxSec : 15);
  for (int hop = 0;; hop++) {
    if (!allowed_url(url)) {
      problem = "GitHub sent an unexpected address";
      return Net::Failed;
    }
    std::vector<std::string> a{u8s(curl), "-s", "--proto", "=https", "--max-redirs", "0", "--connect-timeout", connect,
                               "--max-time", std::to_string(maxSec), "--max-filesize", limit, "-A", USER_AGENT, "-w",
                               "\\n%{http_code} %{redirect_url}"};
    if (!outName.empty()) a.insert(a.end(), {"-o", outName});
    a.push_back(url);
    os::RunResult r = os::run(a, os::Capture::Stdout, dir);
    if (r.code == 63) {
      problem = "a file from GitHub is larger than 16 MiB";
      return Net::Failed;
    }
    if (r.code != 0) {
      problem = "no connection to GitHub (curl exit code " + std::to_string(r.code) + ")";
      return Net::Offline;
    }
    std::size_t nl = r.out.rfind('\n');
    std::size_t sp = nl == std::string::npos ? std::string::npos : r.out.find(' ', nl);
    if (sp == std::string::npos) {
      problem = "the answer from GitHub is unreadable";
      return Net::Failed;
    }
    std::string code = r.out.substr(nl + 1, sp - nl - 1), next = r.out.substr(sp + 1);
    body = r.out.substr(0, nl);
    if (code == "200") return Net::Ok;
    if (code == "301" || code == "302" || code == "303" || code == "307" || code == "308") {
      if (hop == MAX_REDIRECTS) {
        problem = "GitHub redirected more than " + std::to_string(MAX_REDIRECTS) + " times";
        return Net::Failed;
      }
      url = next;
      continue;
    }
    if (code == "403" || code == "429") {
      problem = "GitHub refused the request (HTTP " + code + ")";
      return Net::Limited;
    }
    problem = "GitHub answered with HTTP " + code;
    return Net::Failed;
  }
}

fs::path self_path() {
#ifdef _WIN32
  std::wstring buf(32768, L'\0');
  DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
  if (n == 0 || n >= buf.size()) return {};
  buf.resize(n);
  return buf;
#else
  std::error_code ec;
  fs::path p = fs::read_symlink("/proc/self/exe", ec);
  return ec ? fs::path() : p;
#endif
}

fs::path old_path(const fs::path& p) {
  fs::path o = p;
  o += ".old";
  return o;
}

bool move_file(const fs::path& from, const fs::path& to, std::string& err) {
#ifdef _WIN32
  for (int attempt = 1;; attempt++) {
    if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) return true;
    DWORD e = GetLastError();
    if (attempt == 3 || (e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED && e != ERROR_LOCK_VIOLATION)) {
      err = std::error_code(int(e), std::system_category()).message();
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
  }
#else
  std::error_code ec;
  if (fs::exists(to, ec) || ec) {
    err = ec ? ec.message() : "the destination already exists";
    return false;
  }
  if (std::rename(from.c_str(), to.c_str()) == 0) return true;
  err = std::strerror(errno);
  return false;
#endif
}

struct Move {
  fs::path staged, target;
};

bool swap_in(const std::vector<Move>& moves, bool keepOld) {
  std::vector<std::pair<fs::path, fs::path>> done;
  std::string err;
  bool ok = true;
  for (const Move& m : moves) {
    std::error_code ec;
    bool had = fs::exists(m.target, ec);
    if (ec) {
      err = ec.message();
      ok = false;
    } else if (had && !move_file(m.target, old_path(m.target), err)) {
      ok = false;
    } else {
      if (had) done.push_back({m.target, old_path(m.target)});
      if (move_file(m.staged, m.target, err)) done.push_back({m.staged, m.target});
      else ok = false;
    }
    if (!ok) {
      std::printf("[ERROR] Cannot replace %s: %s\n", u8s(m.target.filename()).c_str(), err.c_str());
      break;
    }
  }
  if (!ok) {
    for (auto it = done.rbegin(); it != done.rend(); ++it) {
      std::string e;
      if (!move_file(it->second, it->first, e))
        std::printf("[ERROR] Cannot put back %s (%s). Rename %s to %s yourself.\n", u8s(it->first.filename()).c_str(), e.c_str(),
                    u8s(it->second.filename()).c_str(), u8s(it->first.filename()).c_str());
    }
    return false;
  }
  if (!keepOld)
    for (const Move& m : moves) {
      std::error_code ec;
      fs::remove(old_path(m.target), ec);
      if (ec) warn("Cannot remove " + u8s(old_path(m.target).filename()) + " (" + ec.message() + "); delete it yourself.");
    }
  return true;
}

struct Stage {
  fs::path dir;
  ~Stage() {
    std::error_code ec;
    fs::remove_all(dir, ec);
    if (ec) warn("Cannot remove the temporary update folder " + u8s(dir) + " (" + ec.message() + ").");
  }
};

std::string trimmed(std::string s) {
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
  return s;
}

bool install(const fs::path& curl, const fs::path& root, const UpdateRelease& r) {
  fs::path self = self_path();
  if (self.empty()) {
    std::printf("[ERROR] Cannot find the LocalReel program file.\n");
    return false;
  }
#ifndef _WIN32
  if (access(root.c_str(), W_OK) != 0) {
    std::printf("[ERROR] This folder cannot be changed by your account, so LocalReel cannot update itself. Download "
                "version %s from %s and replace %s and %s yourself.\n",
                r.version.c_str(), RELEASES_URL, BIN_NAME, TEMPLATE_HTML);
    return false;
  }
#endif
  fs::path thumbs = root / THUMB_DIR;
  fs::create_directories(thumbs);
  os::FileLock lock(thumbs / SUB_LOCK);
  if (lock.busy) {
    std::printf("[ERROR] A scan, restore or subtitle job is running in this folder. Wait for it to finish, then update.\n");
    return false;
  }
  if (!lock.held()) {
    std::printf("[ERROR] Cannot create the lock file in %s, so LocalReel cannot update itself.\n", THUMB_DIR);
    return false;
  }
  Stage stage{thumbs / STAGE_DIR};
  fs::remove_all(stage.dir);
  fs::create_directory(stage.dir);
  for (const UpdateAsset* a : {&r.sums, &r.bin, &r.html}) {
    std::printf("[INFO] Downloading %s (%llu KB)...\n", a->name.c_str(), (unsigned long long)((a->size + 1023) / 1024));
    std::fflush(stdout);
    std::string body, problem;
    if (fetch(curl, a->url, 300, stage.dir, a->name, body, problem) != Net::Ok) {
      std::printf("[ERROR] Download failed: %s.\n", problem.c_str());
      return false;
    }
    std::error_code ec;
    std::uintmax_t got = fs::file_size(stage.dir / a->name, ec);
    if (ec || got > MAX_BYTES || got != a->size) {
      std::printf("[ERROR] %s does not have the size that GitHub announced.\n", a->name.c_str());
      return false;
    }
  }
  std::printf("[INFO] Checking SHA-256...\n");
  std::fflush(stdout);
  std::vector<std::string> hashes;
  std::string problem = parse_sums(read_file(stage.dir / SUMS_NAME), {r.bin.name, r.html.name}, hashes);
  if (!problem.empty()) {
    std::printf("[ERROR] %s.\n", problem.c_str());
    return false;
  }
  fs::path newBin = stage.dir / r.bin.name, newHtml = stage.dir / r.html.name;
  if (sha256_file_hex(newBin) != hashes[0] || sha256_file_hex(newHtml) != hashes[1]) {
    std::printf("[ERROR] The downloaded files do not match SHA256SUMS.txt.\n");
    return false;
  }
#ifndef _WIN32
  fs::permissions(newBin, fs::perms(0755), fs::perm_options::replace);
#endif
  os::RunResult probe = os::run({u8s(newBin), "--version"}, os::Capture::Stdout);
  if (probe.code != 0 || trimmed(probe.out) != "LocalReel " + r.version) {
    std::printf("[ERROR] The downloaded program does not start on this computer or reports another version.\n");
    return false;
  }
  fs::path html = root / TEMPLATE_HTML;
  for (const fs::path& o : {old_path(self), old_path(html)}) {
    std::error_code ec;
    fs::remove(o, ec);
    if (ec) {
      std::printf("[ERROR] %s from an earlier update is still in use. Close every LocalReel window, then try again.\n",
                  u8s(o.filename()).c_str());
      return false;
    }
  }
  std::printf("[INFO] Installing version %s...\n", r.version.c_str());
  std::fflush(stdout);
  return swap_in({{newBin, self}, {newHtml, html}}, KEEP_OLD);
}

UpdateCheck check(const fs::path& curl, int maxSec, UpdateRelease& r, std::string& detail) {
  detail.clear();
  std::string body;
  Net n = fetch(curl, API_URL, maxSec, {}, {}, body, detail);
  if (n == Net::Offline) return UpdateCheck::Offline;
  if (n == Net::Limited) return UpdateCheck::Limited;
  if (n == Net::Failed) return UpdateCheck::Failed;
  Json j;
  detail = json_parse(body, j) ? parse_head(body, j, r) : "the answer from GitHub is not valid";
  if (!detail.empty()) return UpdateCheck::Failed;
  unsigned cur[3]{};
  parse_semver(LOCALREEL_VERSION, cur);
  if (compare_semver(r.ver, cur) <= 0) return UpdateCheck::Current;
  detail = parse_assets(j, r);
  return detail.empty() ? UpdateCheck::Newer : UpdateCheck::Failed;
}

}

UpdateCheck update_check(int maxSec, UpdateRelease& r, std::string& detail) {
  fs::path curl = os::system_program("curl");
  if (curl.empty()) {
    detail = "curl was not found on this computer";
    return UpdateCheck::Failed;
  }
  return check(curl, maxSec, r, detail);
}

std::string update_problem(UpdateCheck c, const std::string& detail) {
  if (c == UpdateCheck::Offline) return "Could not reach GitHub. Check the internet connection and try again.";
  if (c == UpdateCheck::Limited)
    return "GitHub refused the check, usually because this network checked too often. Try again in an hour.";
  return "Could not check for updates: " + detail + ". The newest version is also at " + RELEASES_URL + ".";
}

bool update_install(const fs::path& root, const UpdateRelease& r) {
  fs::path curl = os::system_program("curl");
  if (curl.empty()) {
    std::printf("[ERROR] curl was not found on this computer. Download version %s from %s instead.\n", r.version.c_str(),
                RELEASES_URL);
    return false;
  }
  try {
    return install(curl, root, r);
  } catch (const std::exception& e) {
    std::printf("[ERROR] %s\n", e.what());
    return false;
  }
}

bool update_cleanup(const fs::path& root) {
  std::error_code ec;
  fs::path stage = root / THUMB_DIR / STAGE_DIR;
  if (fs::exists(stage, ec)) {
    fs::remove_all(stage, ec);
    if (ec) warn("Cannot remove the leftover update folder " + u8s(stage) + " (" + ec.message() + ").");
  }
  fs::path self = self_path();
  if (self.empty()) return false;
  bool found = false;
  for (const fs::path& o : {old_path(self), old_path(root / TEMPLATE_HTML)}) {
    if (!fs::exists(o, ec)) continue;
    found = true;
    for (int attempt = 1;; attempt++) {
      fs::remove(o, ec);
      if (!ec || attempt == 10) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    if (ec)
      std::printf("[INFO] %s is still in use by another LocalReel window; it is removed the next time LocalReel starts.\n",
                  u8s(o.filename()).c_str());
  }
  if (found) std::printf("[INFO] Updated to v%s. Run Scan & Open Catalog once to use the new catalog page.\n", LOCALREEL_VERSION);
  std::fflush(stdout);
  return found;
}

std::string update_skipped(const fs::path& root) {
  fs::path p = root / THUMB_DIR / SKIP_FILE;
  std::error_code ec;
  if (!fs::exists(p, ec)) return {};
  return trimmed(read_file(p));
}

void update_skip(const fs::path& root, const std::string& version) {
  fs::create_directories(root / THUMB_DIR);
  write_atomic(root / THUMB_DIR / SKIP_FILE, version + "\n");
}

#ifndef _WIN32
int update_menu(const fs::path& root) {
  std::printf("[INFO] Checking for updates...\n");
  std::fflush(stdout);
  UpdateRelease r;
  std::string detail;
  UpdateCheck c = update_check(15, r, detail);
  if (c == UpdateCheck::Current) {
    std::printf("[INFO] LocalReel %s is the newest version.\n", LOCALREEL_VERSION);
    return 0;
  }
  if (c != UpdateCheck::Newer) {
    std::printf("[ERROR] %s\n", update_problem(c, detail).c_str());
    return 1;
  }
  std::printf("[INFO] LocalReel %s is available (this is %s). Your videos, lists and subtitles are not changed.\n",
              r.version.c_str(), LOCALREEL_VERSION);
  std::printf("Update now? [y/N]: ");
  std::fflush(stdout);
  char line[16];
  if (!std::fgets(line, sizeof line, stdin) || (line[0] != 'y' && line[0] != 'Y')) {
    std::printf("[INFO] Not updated.\n");
    return 0;
  }
  if (!update_install(root, r)) {
    std::printf("[ERROR] Update failed; see the messages above.\n");
    return 1;
  }
  std::printf("[DONE] Updated to v%s. Start LocalReel again, then run Scan & Open Catalog once to use the new catalog page.\n",
              r.version.c_str());
  return 0;
}
#endif

#endif

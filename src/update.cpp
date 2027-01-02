#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <exception>
#include <stdexcept>
#include <thread>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "core.hpp"

namespace {

constexpr const char* API_URL = "https://api.github.com/repos/Adriansyah101/localreel/releases/latest";
constexpr const char* WHISPER_API_URL = "https://api.github.com/repos/ggml-org/whisper.cpp/releases/latest";
constexpr const char* USER_AGENT = "LocalReel-Updater";
constexpr std::uint64_t MAX_BYTES = 16ull << 20;
constexpr int MAX_REDIRECTS = 3;
constexpr const char* SUMS_NAME = "SHA256SUMS.txt";
constexpr const char* STAGE_DIR = "update";
constexpr const char* SKIP_FILE = "update_skip.txt";
constexpr const char* HOSTS[] = {"github.com", "api.github.com", "objects.githubusercontent.com",
                                 "release-assets.githubusercontent.com"};
constexpr const char* BIN_NAME = "localreel.exe";
constexpr const char* WHISPER_FILE = "whisper_check.json";
constexpr std::string_view WHISPER_VERSION_PREFIX = "whisper.cpp version: ";
constexpr DWORD VERSION_LIMIT_MS = 10000;
constexpr std::int64_t RECHECK_SEC = 24 * 3600, RETRY_SEC = 3600;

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
  std::wstring buf(32768, L'\0');
  DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
  if (n == 0 || n >= buf.size()) return {};
  buf.resize(n);
  return buf;
}

fs::path old_path(const fs::path& p) {
  fs::path o = p;
  o += ".old";
  return o;
}

bool move_file(const fs::path& from, const fs::path& to, std::string& err) {
  for (int attempt = 1;; attempt++) {
    if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) return true;
    DWORD e = GetLastError();
    if (attempt == 3 || (e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED && e != ERROR_LOCK_VIOLATION)) {
      err = std::error_code(int(e), std::system_category()).message();
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
  }
}

struct Move {
  fs::path staged, target;
};

bool swap_in(const std::vector<Move>& moves) {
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
  return swap_in({{newBin, self}, {newHtml, html}});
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

struct Handle {
  HANDLE h = nullptr;
  Handle() = default;
  Handle(const Handle&) = delete;
  Handle& operator=(const Handle&) = delete;
  ~Handle() {
    if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h);
  }
};

struct StartAttributes {
  std::vector<char> buf;
  LPPROC_THREAD_ATTRIBUTE_LIST list = nullptr;
  bool ok = false;
  StartAttributes(HANDLE (&inherited)[2], HANDLE& job) {
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 2, 0, &size);
    buf.resize(size);
    auto* l = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buf.data());
    if (!InitializeProcThreadAttributeList(l, 2, 0, &size)) return;
    list = l;
    ok = UpdateProcThreadAttribute(l, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, sizeof inherited, nullptr, nullptr) &&
         UpdateProcThreadAttribute(l, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &job, sizeof job, nullptr, nullptr);
  }
  StartAttributes(const StartAttributes&) = delete;
  StartAttributes& operator=(const StartAttributes&) = delete;
  ~StartAttributes() {
    if (list) DeleteProcThreadAttributeList(list);
  }
};

// os::run waits without a limit. Closing the job, also when LocalReel exits, ends whisper-cli and anything it started.
std::string version_output(const fs::path& cli, std::string& out) {
  SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
  Handle rd, wr, nul, job, process, thread;
  nul.h = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
  job.h = CreateJobObjectW(nullptr, nullptr);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
  li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (nul.h == INVALID_HANDLE_VALUE || !job.h || !SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &li, sizeof li) ||
      !CreatePipe(&rd.h, &wr.h, &sa, 0) || !SetHandleInformation(rd.h, HANDLE_FLAG_INHERIT, 0))
    return "whisper-cli could not be prepared: " + os::last_error().message();
  HANDLE inherited[2] = {nul.h, wr.h};
  StartAttributes attrs(inherited, job.h);
  if (!attrs.ok) return "whisper-cli could not be prepared: " + os::last_error().message();
  STARTUPINFOEXW si{};
  si.StartupInfo.cb = sizeof si;
  si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  si.StartupInfo.hStdInput = nul.h;
  si.StartupInfo.hStdOutput = wr.h;
  si.StartupInfo.hStdError = nul.h;
  si.lpAttributeList = attrs.list;
  std::wstring cmd = L"\"" + cli.wstring() + L"\" --version";
  PROCESS_INFORMATION pi{};
  // The child takes over the error mode; without it a missing DLL would open a system message at every start of the GUI.
  UINT mode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  BOOL ok = CreateProcessW(cli.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr,
                           nullptr, &si.StartupInfo, &pi);
  std::error_code ec = os::last_error();
  SetErrorMode(mode);
  if (!ok) return "whisper-cli could not be started: " + ec.message();
  process.h = pi.hProcess;
  thread.h = pi.hThread;
  if (WaitForSingleObject(process.h, VERSION_LIMIT_MS) != WAIT_OBJECT_0)
    return "whisper-cli --version gave no answer within " + std::to_string(VERSION_LIMIT_MS / 1000) + " s and was stopped";
  DWORD code = 1, ready = 0, got = 0;
  GetExitCodeProcess(process.h, &code);
  if (code != 0) {
    char hex[16];
    std::snprintf(hex, sizeof hex, "0x%08lX", code);
    return std::string("whisper-cli --version ended with exit code ") + hex;
  }
  // Only what is already in the pipe: a program started elsewhere at the same moment can still hold its other end open.
  char buf[256];
  if (PeekNamedPipe(rd.h, nullptr, 0, nullptr, &ready, nullptr) && ready && ReadFile(rd.h, buf, sizeof buf, &got, nullptr)) out.assign(buf, got);
  return {};
}

bool parse_whisper_version(std::string_view s, WhisperVersion& v) {
  if (s.ends_with('\n')) s.remove_suffix(1);
  if (s.ends_with('\r')) s.remove_suffix(1);
  if (!s.starts_with(WHISPER_VERSION_PREFIX)) return false;
  s.remove_prefix(WHISPER_VERSION_PREFIX.size());
  std::string text(s);
  bool dev = s.ends_with("-dev");
  if (dev) s.remove_suffix(4);
  if (s.starts_with('v') || !parse_semver(s, v.ver)) return false;
  v.known = true;
  v.dev = dev;
  v.text = std::move(text);
  return true;
}

struct WhisperRecord {
  std::string latest, skip;
  std::int64_t checked = 0, failed = 0;
};

WhisperRecord read_whisper_record(const fs::path& root) {
  WhisperRecord r;
  fs::path p = root / THUMB_DIR / WHISPER_FILE;
  if (!fs::exists(p)) return r;
  Json j;
  bool ok = json_parse(read_file(p), j) && j.kind == Json::Obj;
  unsigned ver[3]{};
  auto version = [&](const char* key) {
    std::string s = j.str(key);
    ok = ok && (s.empty() || parse_semver(s, ver));
    return s;
  };
  auto when = [&](const char* key) {
    const Json* t = j.get(key);
    ok = ok && t && t->kind == Json::Num && t->n >= 0 && t->n < 1e12;
    return ok ? std::int64_t(t->n) : 0;
  };
  r.latest = version("latest");
  r.checked = when("checked");
  r.failed = when("failed");
  r.skip = version("skip");
  if (!ok || (r.checked && r.latest.empty()))
    throw std::runtime_error(std::string(THUMB_DIR) + "/" + WHISPER_FILE + " is damaged and is not used");
  return r;
}

void write_whisper_record(const fs::path& root, const WhisperRecord& r) {
  std::string o = "{\n  \"latest\": ";
  json_str(o, r.latest);
  o += ",\n  \"checked\": " + std::to_string(r.checked) + ",\n  \"failed\": " + std::to_string(r.failed) + ",\n  \"skip\": ";
  json_str(o, r.skip);
  fs::create_directories(root / THUMB_DIR);
  write_atomic(root / THUMB_DIR / WHISPER_FILE, o + "\n}\n");
}

std::string store_whisper_record(const fs::path& root, const WhisperRecord& r) {
  try {
    write_whisper_record(root, r);
  } catch (const std::exception& e) {
    return e.what();
  }
  return {};
}

// A time in the future means that the clock was changed, so it does not hold back a check.
bool within(std::int64_t then, std::int64_t now, std::int64_t span) {
  return then > 0 && then <= now && now - then < span;
}

WhisperCheck compare_whisper(const WhisperVersion& local, const std::string& latest) {
  if (!local.known) return WhisperCheck::LocalUnknown;
  unsigned v[3]{};
  parse_semver(latest, v);
  int c = compare_semver(local.ver, v);
  return c < 0 ? WhisperCheck::Newer : c > 0 ? WhisperCheck::Ahead : local.dev ? WhisperCheck::DevBuild : WhisperCheck::Current;
}

// The tag of the newest final release, or a problem. Only numbers and dots count as a version, such as v1.9.6 or 9.1.
std::string latest_tag(const std::string& body, std::string& problem) {
  Json j;
  bool draft = true, pre = true;
  if (!json_parse(body, j) || j.kind != Json::Obj || !json_flag(body, "draft", draft) || !json_flag(body, "prerelease", pre)) {
    problem = "the answer from GitHub is not valid";
    return {};
  }
  std::string tag = j.str("tag_name"), number = version_number(tag);
  if (draft || pre || number.empty() || (tag != number && tag != "v" + number)) {
    problem = "the newest release has no version number";
    return {};
  }
  return number;
}

bool fetch_whisper_latest(int maxSec, WhisperUpdate& u) {
  u.result = WhisperCheck::Failed;
  fs::path curl = os::system_program("curl");
  if (curl.empty()) {
    u.detail = "curl was not found on this computer";
    return false;
  }
  std::string body;
  Net n = fetch(curl, WHISPER_API_URL, maxSec, {}, {}, body, u.detail);
  if (n == Net::Offline) u.result = WhisperCheck::Offline;
  if (n == Net::Limited) u.result = WhisperCheck::Limited;
  if (n != Net::Ok) return false;
  Json j;
  UpdateRelease r;
  u.detail = json_parse(body, j) ? parse_head(body, j, r) : "the answer from GitHub is not valid";
  if (u.detail.empty()) {
    u.latest = r.version;
    return true;
  }
  std::string tag = j.str("tag_name");
  if (!tag.empty() && !parse_semver(tag, r.ver)) u.result = WhisperCheck::BadTag;
  return false;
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

WhisperVersion whisper_version(const fs::path& cli) {
  WhisperVersion v;
  std::string out;
  v.problem = version_output(cli, out);
  if (v.problem.empty() && !parse_whisper_version(out, v)) v.problem = "whisper-cli --version did not answer with a version number";
  return v;
}

WhisperUpdate whisper_check(const fs::path& root, bool automatic) {
  WhisperUpdate u;
  fs::path cli = os::find_program(root / WHISPER_DIR, "whisper-cli");
  if (cli.empty()) return u;
  u.local = whisper_version(cli);
  if (automatic && !u.local.known) {
    u.result = WhisperCheck::LocalUnknown;
    return u;
  }
  WhisperRecord rec;
  try {
    rec = read_whisper_record(root);
  } catch (const std::exception& e) {
    u.warning = e.what();
  }
  u.skipped = rec.skip;
  std::int64_t now = std::time(nullptr);
  bool known = automatic && within(rec.checked, now, RECHECK_SEC);
  if (!known && automatic && within(rec.failed, now, RETRY_SEC)) {
    u.result = WhisperCheck::Deferred;
  } else if (!known) {
    // Counts as failed until a good answer is stored, so the next start also waits when this check is cut off or its result is lost.
    rec.failed = now;
    std::string problem = store_whisper_record(root, rec);
    if (automatic && !problem.empty()) {
      u.result = WhisperCheck::Deferred;
      u.warning = "The automatic Whisper check was skipped and GitHub was not asked, because its time could not be saved: " + problem;
    } else {
      known = fetch_whisper_latest(automatic ? 5 : 15, u);
      if (known) {
        rec = {u.latest, rec.skip, now, 0};
        problem = store_whisper_record(root, rec);
      }
      if (!problem.empty()) u.warning = "The result of the Whisper check could not be saved: " + problem;
    }
  }
  // A release that was newer at the last good check still is, so a failed check does not hide it.
  if (known || (automatic && !rec.latest.empty() && compare_whisper(u.local, rec.latest) == WhisperCheck::Newer)) {
    u.latest = rec.latest;
    u.result = compare_whisper(u.local, u.latest);
  }
  if (!automatic || u.result == WhisperCheck::Newer) u.files = sub_whisper_files(cli);
  return u;
}

bool whisper_compared(WhisperCheck c) {
  return c == WhisperCheck::Newer || c == WhisperCheck::Current || c == WhisperCheck::Ahead || c == WhisperCheck::DevBuild;
}

std::string whisper_advice() {
  return std::string("LocalReel was tested with whisper.cpp ") + WHISPER_TESTED +
         " and never replaces Whisper by itself; another version may give other results. To update by hand, first back up the folder that "
         "holds whisper-cli.exe. Then replace whisper-cli.exe and all its DLLs together, with the files of one ZIP. The models stay.";
}

std::string whisper_report(const WhisperUpdate& u) {
  if (u.result == WhisperCheck::Missing) return "[INFO] Whisper: whisper-cli was not found, so there is no version to check.\n";
  std::string s = u.local.known ? "[INFO] Whisper: the library that whisper-cli loaded reports version " + u.local.text + ".\n"
                                : "[WARN] Whisper: version Unknown (" + u.local.problem + ").\n";
  if (!u.files.empty()) s += "[INFO] " + u.files + "\n";
  std::string unknown = " It is not known whether a newer Whisper exists. The releases are at " + std::string(WHISPER_RELEASES_URL) + "\n";
  switch (u.result) {
    case WhisperCheck::Newer:
      return s + "[INFO] whisper.cpp " + u.latest + " is available: " + WHISPER_RELEASES_URL + "\n[INFO] " + whisper_advice() + "\n";
    case WhisperCheck::Current:
      return s + "[INFO] That is the newest whisper.cpp release.\n";
    case WhisperCheck::Ahead:
      return s + "[INFO] The newest whisper.cpp release is " + u.latest + ", which is older.\n";
    case WhisperCheck::DevBuild:
      return s + "[INFO] The newest whisper.cpp release is " + u.latest +
             ". A development build with the same number can be older or newer than it.\n";
    case WhisperCheck::LocalUnknown:
      return s + "[WARN] The newest whisper.cpp release is " + u.latest +
             ", but it cannot be compared with an unknown version. The releases are at " + WHISPER_RELEASES_URL + "\n";
    case WhisperCheck::Offline:
      return s + "[ERROR] Whisper check: could not reach GitHub." + unknown;
    case WhisperCheck::Limited:
      return s + "[ERROR] Whisper check: " + u.detail + ", usually because this network asked too often. Try again in an hour." + unknown;
    default:
      return s + "[ERROR] Whisper check: " + u.detail + "." + unknown;
  }
}

void whisper_skip(const fs::path& root, const std::string& version) {
  WhisperRecord r = read_whisper_record(root);
  r.skip = version;
  write_whisper_record(root, r);
}

const PartInfo PART_LIST[N_PARTS] = {
    {"whisper.cpp", WHISPER_RELEASES_URL, "ggml-org/whisper.cpp", nullptr},
    {"Whisper model", "https://huggingface.co/ggerganov/whisper.cpp", nullptr, "models have no version number"},
    {"CUDA libraries", WHISPER_RELEASES_URL, nullptr, "they come with whisper.cpp"},
    {"FFmpeg and ffprobe", "https://github.com/GyanD/codexffmpeg/releases", "GyanD/codexffmpeg", nullptr},
    {"Ollama (optional)", "https://github.com/ollama/ollama/releases", "ollama/ollama", nullptr},
};

// The number at the start: 9.1 of "9.1-essentials_build", also behind v or n. A build date such as 2026-01-02-git is not a version.
std::string version_number(std::string_view text) {
  if (!text.empty() && (text[0] == 'v' || text[0] == 'n')) text.remove_prefix(1);
  std::size_t n = std::min(text.find_first_not_of("0123456789."), text.size());
  std::string_view v = text.substr(0, n);
  bool ends = n == text.size() || text[n] == '-' || text[n] == '+' || text[n] == ' ';
  if (!ends || v.size() > 32 || v.find('.') == std::string_view::npos || v.starts_with('.') || v.ends_with('.') ||
      v.find("..") != std::string_view::npos)
    return {};
  return std::string(v);
}

std::optional<int> compare_versions(std::string_view a, std::string_view b) {
  if (version_number(a) != a || version_number(b) != b || a.empty() || b.empty()) return std::nullopt;
  while (!a.empty() || !b.empty()) {
    unsigned long long n[2]{};
    std::string_view* v[2] = {&a, &b};
    for (int k = 0; k < 2; k++) {
      std::size_t end = std::min(v[k]->find('.'), v[k]->size());
      if (end > 9) return std::nullopt;
      for (char c : v[k]->substr(0, end)) n[k] = n[k] * 10 + unsigned(c - '0');
      v[k]->remove_prefix(std::min(end + 1, v[k]->size()));
    }
    if (n[0] != n[1]) return n[0] < n[1] ? -1 : 1;
  }
  return 0;
}

LatestVersions latest_versions() {
  LatestVersions l;
  fs::path curl = os::system_program("curl");
  for (int i = 0; i < N_PARTS; i++) {
    if (!PART_LIST[i].repo) continue;
    if (curl.empty()) {
      l.problem[i] = "curl was not found on this computer";
      continue;
    }
    if (l.offline) {
      l.problem[i] = "no connection to GitHub";
      continue;
    }
    std::string body;
    Net n = fetch(curl, std::string("https://api.github.com/repos/") + PART_LIST[i].repo + "/releases/latest", 15, {}, {}, body, l.problem[i]);
    l.offline = n == Net::Offline;
    if (l.offline) l.problem[i] = "no connection to GitHub";
    if (n == Net::Limited) l.problem[i] = "GitHub refused, usually because this network asked too often; try again in an hour";
    if (n == Net::Ok) l.version[i] = latest_tag(body, l.problem[i]);
  }
  return l;
}

std::string part_latest_text(int part, const PartStatus& have, const LatestVersions& l) {
  if (!PART_LIST[part].repo) return std::string("not checked, ") + PART_LIST[part].noLatest;
  const std::string& v = l.version[part];
  if (v.empty()) return "not known (" + l.problem[part] + ")";
  std::optional<int> c = compare_versions(have.version, v);
  if (!c) return v;
  return v + (*c < 0 ? ", newer than yours and not tested with LocalReel" : *c > 0 ? ", older than yours" : ", the same as yours");
}

std::string parts_advice() {
  return std::string("LocalReel installs nothing from here. Setup always uses whisper.cpp ") + WHISPER_TESTED +
         " and checks each download by SHA-256; a newer version is not tested with LocalReel.";
}

int list_parts(const fs::path& root, bool latest) {
  std::vector<PartStatus> have = part_status(root, sub_status(root));
  LatestVersions l;
  if (latest) l = latest_versions();
  bool known = true;
  for (int i = 0; i < N_PARTS; i++) {
    std::printf("%-18s : %s\n", PART_LIST[i].name, have[std::size_t(i)].text.c_str());
    if (latest) std::printf("%-18s   newest: %s\n", "", part_latest_text(i, have[std::size_t(i)], l).c_str());
    if (latest) std::printf("%-18s   %s\n", "", PART_LIST[i].page);
    known = known && (!latest || !PART_LIST[i].repo || !l.version[i].empty());
  }
  if (l.offline) std::printf("[ERROR] GitHub could not be reached, so the newest versions are not known. Everything else keeps working without internet.\n");
  std::printf("[INFO] %s\n", parts_advice().c_str());
  return known ? 0 : 1;
}

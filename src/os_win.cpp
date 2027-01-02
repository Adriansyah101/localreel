#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netfw.h>
#include <netlistmgr.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <io.h>
#include <mutex>
#include <share.h>

#include "core.hpp"

namespace {

std::wstring wide(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  std::wstring w(std::size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
  return w;
}

std::string narrow(const wchar_t* w, int len = -1) {
  if (!w) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w, len, nullptr, 0, nullptr, nullptr);
  if (n <= 0) return {};
  std::string s(std::size_t(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w, len, s.data(), n, nullptr, nullptr);
  if (len == -1) s.pop_back();
  return s;
}

void append_quoted(std::wstring& cmd, const std::wstring& arg) {
  if (!arg.empty() && arg.find_first_of(L" \t\"") == std::wstring::npos) {
    cmd += arg;
    return;
  }
  cmd += L'"';
  std::size_t bs = 0;
  for (wchar_t c : arg) {
    if (c == L'\\') {
      bs++;
      continue;
    }
    cmd.append(c == L'"' ? bs * 2 + 1 : bs, L'\\');
    bs = 0;
    cmd += c;
  }
  cmd.append(bs * 2, L'\\');
  cmd += L'"';
}

template <class T>
struct Com {
  T* p = nullptr;
  ~Com() {
    if (p) p->Release();
  }
  T* operator->() const { return p; }
};

struct Bstr {
  BSTR b = nullptr;
  ~Bstr() { SysFreeString(b); }
  std::wstring str() const { return b ? std::wstring(b, SysStringLen(b)) : std::wstring(); }
};

int rule_state(const std::wstring& name, int port) {
  Com<INetFwPolicy2> pol;
  if (FAILED(CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER, __uuidof(INetFwPolicy2), (void**)&pol.p))) return -1;
  Com<INetFwRules> rules;
  Com<IUnknown> unk;
  Com<IEnumVARIANT> en;
  if (FAILED(pol->get_Rules(&rules.p)) || FAILED(rules->get__NewEnum(&unk.p)) ||
      FAILED(unk->QueryInterface(__uuidof(IEnumVARIANT), (void**)&en.p)))
    return -1;
  int found = 0;
  bool allOk = true;
  VARIANT v;
  VariantInit(&v);
  while (en->Next(1, &v, nullptr) == S_OK) {
    Com<INetFwRule> r;
    if (v.vt == VT_DISPATCH && v.pdispVal && SUCCEEDED(v.pdispVal->QueryInterface(__uuidof(INetFwRule), (void**)&r.p))) {
      Bstr rn;
      if (SUCCEEDED(r->get_Name(&rn.b)) && rn.str() == name) {
        found++;
        VARIANT_BOOL enabled = VARIANT_FALSE;
        NET_FW_RULE_DIRECTION dir = NET_FW_RULE_DIR_OUT;
        NET_FW_ACTION act = NET_FW_ACTION_BLOCK;
        long profiles = 0, proto = 0;
        Bstr addr, ports;
        r->get_Enabled(&enabled);
        r->get_Direction(&dir);
        r->get_Action(&act);
        r->get_Profiles(&profiles);
        r->get_Protocol(&proto);
        r->get_RemoteAddresses(&addr.b);
        r->get_LocalPorts(&ports.b);
        if (enabled != VARIANT_TRUE || dir != NET_FW_RULE_DIR_IN || act != NET_FW_ACTION_ALLOW ||
            profiles != NET_FW_PROFILE2_PRIVATE || proto != NET_FW_IP_PROTOCOL_TCP ||
            _wcsicmp(addr.str().c_str(), L"LocalSubnet") != 0 || ports.str() != std::to_wstring(port))
          allOk = false;
      }
    }
    VariantClear(&v);
  }
  return found > 0 && allOk ? 1 : 0;
}

std::wstring adapter_alias(const GUID& id) {
  wchar_t g[64];
  StringFromGUID2(id, g, 64);
  ULONG len = 0;
  GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_UNICAST | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, nullptr, &len);
  std::vector<unsigned char> buf(len ? len : 1);
  auto* aa = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
  if (GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_UNICAST | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, aa, &len) != NO_ERROR)
    return {};
  for (; aa; aa = aa->Next)
    if (_wcsicmp(wide(aa->AdapterName).c_str(), g) == 0) return aa->FriendlyName;
  return {};
}

void warn_public_networks() {
  Com<INetworkListManager> nlm;
  if (FAILED(CoCreateInstance(__uuidof(NetworkListManager), nullptr, CLSCTX_ALL, __uuidof(INetworkListManager), (void**)&nlm.p))) return;
  Com<IEnumNetworks> nets;
  if (FAILED(nlm->GetNetworks(NLM_ENUM_NETWORK_CONNECTED, &nets.p))) return;
  for (;;) {
    Com<INetwork> net;
    if (nets->Next(1, &net.p, nullptr) != S_OK) break;
    NLM_NETWORK_CATEGORY cat;
    if (FAILED(net->GetCategory(&cat)) || cat != NLM_NETWORK_CATEGORY_PUBLIC) continue;
    Bstr name;
    net->GetName(&name.b);
    Com<IEnumNetworkConnections> conns;
    if (FAILED(net->GetNetworkConnections(&conns.p))) continue;
    for (;;) {
      Com<INetworkConnection> c;
      if (conns->Next(1, &c.p, nullptr) != S_OK) break;
      GUID id;
      if (FAILED(c->GetAdapterId(&id))) continue;
      std::string alias = narrow(adapter_alias(id).c_str());
      warn("Network '" + narrow(name.str().c_str()) + "' (" + alias + ") is Public; the Private-profile firewall rule does not apply there.");
      std::printf("  Switch it to Private (admin PowerShell): Set-NetConnectionProfile -InterfaceAlias '%s' -NetworkCategory Private\n", alias.c_str());
    }
  }
}

}

fs::path u8p(std::string_view s) {
  return fs::path(wide(std::string(s)));
}

std::string u8s(const fs::path& p) {
  std::wstring w = p.generic_wstring();
  return narrow(w.c_str(), int(w.size()));
}

namespace os {

void init_console() {
  SetConsoleOutputCP(CP_UTF8);
  SetConsoleCP(CP_UTF8);
  if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_PIPE) std::setvbuf(stdout, nullptr, _IONBF, 0);
}

std::vector<std::string> args(int, char**) {
  int n = 0;
  wchar_t** w = CommandLineToArgvW(GetCommandLineW(), &n);
  std::vector<std::string> out;
  for (int i = 1; i < n; i++) out.push_back(narrow(w[i]));
  LocalFree(w);
  return out;
}

fs::path exe_dir() {
  std::wstring buf(MAX_PATH, L'\0');
  for (;;) {
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
    if (n < buf.size()) {
      buf.resize(n);
      break;
    }
    buf.resize(buf.size() * 2);
  }
  return fs::path(buf).parent_path();
}

fs::path temp_dir() {
  return fs::temp_directory_path();
}

std::string unique_suffix() {
  LARGE_INTEGER t;
  QueryPerformanceCounter(&t);
  return std::to_string(GetCurrentProcessId()) + "-" + std::to_string(t.QuadPart);
}

std::string local_time() {
  std::time_t t = std::time(nullptr);
  std::tm tm{};
  localtime_s(&tm, &t);
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm);
  return buf;
}

std::int64_t mtime_ticks(const fs::path& p) {
  WIN32_FILE_ATTRIBUTE_DATA d;
  if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return 0;
  std::uint64_t ft = (std::uint64_t(d.ftLastWriteTime.dwHighDateTime) << 32) | d.ftLastWriteTime.dwLowDateTime;
  return std::int64_t(ft + 504911232000000000ULL);
}

fs::path find_program(const fs::path& root, const std::string& name) {
  std::wstring file = wide(name) + L".exe";
  std::error_code ec;
  if (!root.empty() && fs::is_regular_file(root / file, ec)) return root / file;
  DWORD n = GetEnvironmentVariableW(L"PATH", nullptr, 0);
  std::wstring path(n, L'\0');
  path.resize(GetEnvironmentVariableW(L"PATH", path.data(), n));
  std::size_t start = 0;
  while (start <= path.size()) {
    std::size_t semi = path.find(L';', start);
    std::wstring dir = path.substr(start, semi == std::wstring::npos ? std::wstring::npos : semi - start);
    dir.erase(std::remove(dir.begin(), dir.end(), L'"'), dir.end());
    if (fs::path(dir).is_absolute() && fs::is_regular_file(fs::path(dir) / file, ec)) return fs::path(dir) / file;
    if (semi == std::wstring::npos) break;
    start = semi + 1;
  }
  return {};
}

fs::path system_program(const std::string& name) {
  wchar_t sys[MAX_PATH];
  UINT n = GetSystemDirectoryW(sys, MAX_PATH);
  std::error_code ec;
  if (n == 0 || n >= MAX_PATH) return {};
  fs::path p = fs::path(sys) / (wide(name) + L".exe");
  return fs::is_regular_file(p, ec) ? p : fs::path();
}

bool xlsx_extract(const fs::path& dir) {
  wchar_t sys[MAX_PATH];
  UINT n = GetSystemDirectoryW(sys, MAX_PATH);
  if (n == 0 || n >= MAX_PATH) return false;
  return run({u8s(fs::path(sys) / L"tar.exe"), "-xf", "book.xlsx"}, Capture::None, dir).code == 0;
}

namespace {
// A program that hangs in a driver may not even end when Windows is told to end it, so nothing here waits without a limit.
bool read_until(HANDLE process, HANDLE rd, unsigned timeoutMs, std::string& out) {
  ULONGLONG end = GetTickCount64() + timeoutMs;
  for (;;) {
    bool ended = WaitForSingleObject(process, 20) == WAIT_OBJECT_0;
    char buf[8192];
    DWORD n = 0;
    while (rd && PeekNamedPipe(rd, nullptr, 0, nullptr, &n, nullptr) && n && ReadFile(rd, buf, sizeof buf, &n, nullptr)) out.append(buf, n);
    if (ended) return true;
    if (GetTickCount64() < end) continue;
    TerminateProcess(process, 1);
    WaitForSingleObject(process, 1000);
    return false;
  }
}
}

RunResult run(const std::vector<std::string>& argv, Capture cap, const fs::path& cwd, unsigned timeoutMs,
              const std::function<void(std::string_view)>& live) {
  RunResult res;
  std::wstring cmd;
  for (std::size_t i = 0; i < argv.size(); i++) {
    if (i) cmd += L' ';
    append_quoted(cmd, wide(argv[i]));
  }
  SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
  HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
  HANDLE rd = nullptr, wr = nullptr;
  // A program inherits every handle that is inheritable when it starts. Without this it could also get the pipe of a program that
  // another thread starts, and that pipe would then not end before both programs have ended.
  static std::mutex starting;
  std::unique_lock<std::mutex> lock(starting);
  if (cap != Capture::None) {
    if (!CreatePipe(&rd, &wr, &sa, 0)) {
      CloseHandle(nul);
      return res;
    }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
  }
  STARTUPINFOW si{};
  si.cb = sizeof si;
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdInput = nul;
  si.hStdOutput = cap != Capture::None ? wr : nul;
  si.hStdError = cap == Capture::All ? wr : nul;
  PROCESS_INFORMATION pi{};
  std::wstring app = wide(argv[0]);
  std::wstring dir = cwd.empty() ? std::wstring() : cwd.wstring();
  DWORD flags = GetConsoleWindow() ? 0 : CREATE_NO_WINDOW;
  BOOL ok = CreateProcessW(app.c_str(), cmd.data(), nullptr, nullptr, TRUE, flags, nullptr,
                           dir.empty() ? nullptr : dir.c_str(), &si, &pi);
  if (wr) CloseHandle(wr);
  CloseHandle(nul);
  lock.unlock();
  if (!ok) {
    if (rd) CloseHandle(rd);
    return res;
  }
  if (timeoutMs) {
    res.timedOut = !read_until(pi.hProcess, rd, timeoutMs, res.out);
  } else {
    if (rd) {
      char buf[8192];
      DWORD got;
      while (ReadFile(rd, buf, sizeof buf, &got, nullptr) && got > 0) {
        res.out.append(buf, got);
        if (live) live({buf, got});
      }
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
  }
  if (rd) CloseHandle(rd);
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  if (!res.timedOut) res.code = int(code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return res;
}

void open_target(const std::string& target) {
  if ((INT_PTR)ShellExecuteW(nullptr, L"open", wide(target).c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32)
    std::printf("Open manually: %s\n", target.c_str());
}

std::FILE* open_read(const fs::path& p) {
  HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return nullptr;
  int fd = _open_osfhandle(reinterpret_cast<std::intptr_t>(h), _O_RDONLY | _O_BINARY);
  if (fd < 0) {
    CloseHandle(h);
    return nullptr;
  }
  std::FILE* f = _fdopen(fd, "rb");
  if (!f) _close(fd);
  return f;
}

namespace {
constexpr DWORD RETRY_MS = 50;

bool in_use(DWORD e) {
  return e == ERROR_ACCESS_DENIED || e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION;
}

// Replaces a file that others have open, if they allow it (open_read does). MoveFileEx refuses that even then. Only NTFS can do it.
bool replace_open_file(const fs::path& from, const fs::path& to) {
  HANDLE h = CreateFileW(from.c_str(), DELETE | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                         FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  std::error_code ec;
  std::wstring name = fs::absolute(to, ec).wstring();
  std::replace(name.begin(), name.end(), L'/', L'\\');
  std::vector<std::uint64_t> buf((sizeof(FILE_RENAME_INFO) + name.size() * sizeof(wchar_t)) / sizeof(std::uint64_t) + 1);
  auto* info = reinterpret_cast<FILE_RENAME_INFO*>(buf.data());
  info->Flags = FILE_RENAME_FLAG_REPLACE_IF_EXISTS | FILE_RENAME_FLAG_POSIX_SEMANTICS;
  info->FileNameLength = DWORD(name.size() * sizeof(wchar_t));
  std::memcpy(info->FileName, name.c_str(), info->FileNameLength);
  bool ok = !ec && SetFileInformationByHandle(h, FileRenameInfoEx, info, DWORD(buf.size() * sizeof(std::uint64_t)));
  CloseHandle(h);
  return ok;
}
}

std::error_code move_file(const fs::path& from, const fs::path& to, bool replace, int& waitMs) {
  for (;;) {
    if (MoveFileExW(from.c_str(), to.c_str(), replace ? MOVEFILE_REPLACE_EXISTING : 0)) return {};
    std::error_code ec = last_error();
    if (!in_use(DWORD(ec.value()))) return ec;
    if (replace && replace_open_file(from, to)) return {};
    if (waitMs <= 0) return ec;
    Sleep(RETRY_MS);
    waitMs -= int(RETRY_MS);
  }
}

bool can_replace(const fs::path& p, int waitMs) {
  for (;; waitMs -= int(RETRY_MS)) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE | DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0,
                           nullptr);
    if (h != INVALID_HANDLE_VALUE) {
      CloseHandle(h);
      return true;
    }
    if (!in_use(GetLastError())) return true;
    if (waitMs <= 0) return false;
    Sleep(RETRY_MS);
  }
}

std::FILE* open_write(const fs::path& p) {
  return _wfsopen(p.c_str(), L"wb", _SH_DENYNO);
}

bool flush_to_disk(std::FILE* f) {
  return std::fflush(f) == 0 && _commit(_fileno(f)) == 0;
}

// FlushFileBuffers accepts a folder handle only with write access and backup semantics.
bool sync_dir(const fs::path& dir) {
  HANDLE h = CreateFileW(dir.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                         FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  bool ok = FlushFileBuffers(h) != 0;
  CloseHandle(h);
  return ok;
}

std::error_code last_error() {
  return {int(GetLastError()), std::system_category()};
}

namespace {
// A note is an NTFS alternate data stream. Windows keeps it with the file or folder when that is renamed or moved on the drive.
HANDLE open_note(const fs::path& p, DWORD access, DWORD disposition) {
  return CreateFileW((p.wstring() + L":localreel").c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, disposition,
                     FILE_FLAG_BACKUP_SEMANTICS, nullptr);
}

// Times that are set through a handle are not changed by what is done with that handle afterwards.
HANDLE open_note_keeping_times(const fs::path& p, DWORD access, DWORD disposition) {
  WIN32_FILE_ATTRIBUTE_DATA d;
  if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return INVALID_HANDLE_VALUE;
  HANDLE h = open_note(p, access | FILE_WRITE_ATTRIBUTES, disposition);
  if (h == INVALID_HANDLE_VALUE || SetFileTime(h, nullptr, &d.ftLastAccessTime, &d.ftLastWriteTime)) return h;
  DWORD e = GetLastError();
  CloseHandle(h);
  SetLastError(e);
  return INVALID_HANDLE_VALUE;
}
}

bool notes_supported(const fs::path& dir) {
  wchar_t volume[MAX_PATH + 1];
  DWORD flags = 0;
  return GetVolumePathNameW(dir.c_str(), volume, MAX_PATH + 1) &&
         GetVolumeInformationW(volume, nullptr, 0, nullptr, nullptr, &flags, nullptr, 0) && (flags & FILE_NAMED_STREAMS);
}

std::string read_note(const fs::path& p) {
  HANDLE h = open_note(p, GENERIC_READ, OPEN_EXISTING);
  if (h == INVALID_HANDLE_VALUE) return {};
  // No path is that long, so a longer note is not from this program.
  LARGE_INTEGER size{};
  if (!GetFileSizeEx(h, &size) || size.QuadPart > 256 * 1024) size.QuadPart = 0;
  std::string s(std::size_t(size.QuadPart), '\0');
  DWORD n = 0;
  if (!ReadFile(h, s.data(), DWORD(s.size()), &n, nullptr)) n = 0;
  CloseHandle(h);
  s.resize(n);
  return s;
}

std::size_t note_size(const fs::path& p) {
  HANDLE h = CreateFileW(p.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                         FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  if (h == INVALID_HANDLE_VALUE) return 0;
  alignas(FILE_STREAM_INFO) char buf[4096];
  bool ok = GetFileInformationByHandleEx(h, FileStreamInfo, buf, sizeof buf) != 0;
  CloseHandle(h);
  constexpr std::wstring_view NAME = L":localreel:$DATA";
  for (const char* at = buf; ok;) {
    const auto* s = reinterpret_cast<const FILE_STREAM_INFO*>(at);
    if (std::wstring_view(s->StreamName, s->StreamNameLength / sizeof(wchar_t)) == NAME) return std::size_t(s->StreamSize.QuadPart);
    if (!s->NextEntryOffset) break;
    at += s->NextEntryOffset;
  }
  return 0;
}

std::error_code write_note(const fs::path& p, const std::string& text) {
  HANDLE h = open_note_keeping_times(p, GENERIC_WRITE, OPEN_ALWAYS);
  if (h == INVALID_HANDLE_VALUE) return last_error();
  DWORD n = 0;
  bool ok = WriteFile(h, text.data(), DWORD(text.size()), &n, nullptr) && n == text.size() && SetEndOfFile(h);
  std::error_code ec = ok ? std::error_code() : last_error();
  CloseHandle(h);
  return ec;
}

void remove_note(const fs::path& p) {
  HANDLE h = open_note_keeping_times(p, DELETE, OPEN_EXISTING);
  if (h == INVALID_HANDLE_VALUE) return;
  FILE_DISPOSITION_INFO gone{TRUE};
  SetFileInformationByHandle(h, FileDispositionInfo, &gone, sizeof gone);
  CloseHandle(h);
}

bool seek(std::FILE* f, std::uint64_t off) {
  return _fseeki64(f, std::int64_t(off), SEEK_SET) == 0;
}

std::uint64_t open_size(std::FILE* f) {
  std::int64_t n = _filelengthi64(_fileno(f));
  return n > 0 ? std::uint64_t(n) : 0;
}

FileLock::FileLock(const fs::path& p) {
  HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  if (h == INVALID_HANDLE_VALUE) busy = GetLastError() == ERROR_SHARING_VIOLATION;
  else handle = reinterpret_cast<std::intptr_t>(h);
}

FileLock::~FileLock() {
  if (held()) CloseHandle(reinterpret_cast<HANDLE>(handle));
}

std::uint32_t file_version(const fs::path& p) {
  HMODULE m = LoadLibraryExW(p.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
  if (!m) return 0;
  std::uint32_t version = 0;
  // 16 is RT_VERSION, which has no wide form without UNICODE.
  HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(VS_VERSION_INFO), MAKEINTRESOURCEW(16));
  HGLOBAL h = r ? LoadResource(m, r) : nullptr;
  const char* data = h ? static_cast<const char*>(LockResource(h)) : nullptr;
  DWORD size = r ? SizeofResource(m, r) : 0;
  // The fixed part begins with its own signature, on a multiple of 4.
  for (DWORD i = 0; data && i + sizeof(VS_FIXEDFILEINFO) <= size; i += 4) {
    VS_FIXEDFILEINFO info;
    std::memcpy(&info, data + i, sizeof info);
    if (info.dwSignature != VS_FFI_SIGNATURE) continue;
    version = info.dwFileVersionLS;
    break;
  }
  FreeLibrary(m);
  return version;
}
HwInfo hardware() {
  HwInfo hw;
  MEMORYSTATUSEX ms{};
  ms.dwLength = sizeof ms;
  if (GlobalMemoryStatusEx(&ms)) hw.ramMB = ms.ullTotalPhys / (1024 * 1024);
  SYSTEM_INFO si{};
  GetSystemInfo(&si);
  hw.threads = si.dwNumberOfProcessors;
  return hw;
}

std::vector<LanAddr> lan_ipv4() {
  std::vector<std::pair<ULONG, LanAddr>> found;
  ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
  ULONG len = 16 * 1024;
  std::vector<unsigned char> buf;
  ULONG rc;
  do {
    buf.resize(len);
    rc = GetAdaptersAddresses(AF_INET, flags, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &len);
  } while (rc == ERROR_BUFFER_OVERFLOW);
  if (rc != NO_ERROR) return {};
  for (auto* aa = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()); aa; aa = aa->Next) {
    if (aa->OperStatus != IfOperStatusUp || aa->IfType == IF_TYPE_SOFTWARE_LOOPBACK || !aa->FirstGatewayAddress) continue;
    for (auto* u = aa->FirstUnicastAddress; u; u = u->Next) {
      auto* sin = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
      char ip[INET_ADDRSTRLEN];
      if (!inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof ip) || std::string(ip).rfind("169.254.", 0) == 0) continue;
      found.push_back({aa->Ipv4Metric, LanAddr{ip, narrow(aa->FriendlyName), int(u->OnLinkPrefixLength)}});
    }
  }
  std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  std::vector<LanAddr> out;
  for (auto& f : found) out.push_back(std::move(f.second));
  return out;
}

void prepare_firewall(int port, const std::vector<LanAddr>&) {
  std::string name = "LocalReel_" + std::to_string(port);
  std::string del = "netsh advfirewall firewall delete rule name=" + name;
  std::string add = "netsh advfirewall firewall add rule name=" + name + " dir=in action=allow protocol=TCP localport=" +
                    std::to_string(port) + " profile=private remoteip=localsubnet";
  HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  int state = rule_state(wide(name), port);
  if (state == 1) {
    std::printf("[INFO] Firewall rule '%s' is already correct (TCP %d, Private profile, LocalSubnet).\n", name.c_str(), port);
  } else {
    std::printf("[INFO] Firewall rule '%s' is missing or not scoped to Private + LocalSubnet. Requesting admin rights (UAC)...\n", name.c_str());
    std::fflush(stdout);
    wchar_t sys[MAX_PATH];
    UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring cmdExe = std::wstring(sys, n) + L"\\cmd.exe";
    std::wstring params = wide("/c " + del + " >nul & " + add);
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = cmdExe.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_HIDE;
    if (ShellExecuteExW(&sei)) {
      if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, INFINITE);
        CloseHandle(sei.hProcess);
      }
    } else {
      warn("UAC elevation was cancelled or failed (code " + std::to_string(GetLastError()) + ").");
    }
    if (rule_state(wide(name), port) == 1) {
      std::printf("[INFO] Firewall rule '%s' created/updated (TCP %d, Private profile, LocalSubnet).\n", name.c_str(), port);
    } else {
      warn("Firewall rule not installed. The server keeps running, but the phone may not be able to connect.");
      std::printf("Run these commands in Command Prompt (Run as administrator):\n  %s\n  %s\n", del.c_str(), add.c_str());
    }
  }
  warn_public_networks();
  if (SUCCEEDED(hr)) CoUninitialize();
  std::printf("\n");
  std::fflush(stdout);
}

bool net_init() {
  WSADATA d;
  return WSAStartup(MAKEWORD(2, 2), &d) == 0;
}

namespace {
std::string port_error() {
  return "WSA code " + std::to_string(WSAGetLastError()) + " (the port may be in use)";
}
}

sock_t bind_tcp(int port, std::string& err) {
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == INVALID_SOCKET) {
    err = "socket() failed, code " + std::to_string(WSAGetLastError());
    return BAD_SOCK;
  }
  BOOL one = TRUE;
  setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&one), sizeof one);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(u_short(port));
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
    err = port_error();
    closesocket(s);
    return BAD_SOCK;
  }
  return sock_t(s);
}

bool listen_tcp(sock_t s, std::string& err) {
  if (listen(SOCKET(s), SOMAXCONN) == 0) return true;
  err = port_error();
  return false;
}

sock_t accept_conn(sock_t s) {
  SOCKET c = accept(SOCKET(s), nullptr, nullptr);
  if (c == INVALID_SOCKET) return BAD_SOCK;
  DWORD timeout = 30000;
  setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
  return sock_t(c);
}

std::uint32_t peer_ipv4(sock_t s) {
  sockaddr_in a{};
  int len = sizeof a;
  return getpeername(SOCKET(s), reinterpret_cast<sockaddr*>(&a), &len) == 0 ? a.sin_addr.s_addr : 0;
}

long recv_some(sock_t s, char* buf, std::size_t len) {
  return recv(SOCKET(s), buf, int(len), 0);
}

bool send_all(sock_t s, const char* buf, std::size_t len) {
  while (len > 0) {
    int n = send(SOCKET(s), buf, int(len), 0);
    if (n <= 0) return false;
    buf += n;
    len -= std::size_t(n);
  }
  return true;
}

void close_sock(sock_t s) {
  closesocket(SOCKET(s));
}

void shutdown_sock(sock_t s) {
  shutdown(SOCKET(s), SD_BOTH);
  // shutdown alone leaves a thread that waits for data there until the other side closes.
  CancelIoEx(reinterpret_cast<HANDLE>(s), nullptr);
}

void wake_listener(int port) {
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == INVALID_SOCKET) return;
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(u_short(port));
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a);
  closesocket(s);
}

sock_t connect_loopback(int port, int recvTimeoutSec) {
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == INVALID_SOCKET) return BAD_SOCK;
  DWORD timeout = DWORD(recvTimeoutSec) * 1000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(u_short(port));
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
    closesocket(s);
    return BAD_SOCK;
  }
  return sock_t(s);
}

namespace {
struct ThreadArg {
  void (*fn)(sock_t);
  sock_t arg;
};
DWORD WINAPI thread_main(LPVOID p) {
  ThreadArg a = *static_cast<ThreadArg*>(p);
  delete static_cast<ThreadArg*>(p);
  a.fn(a.arg);
  return 0;
}
}

bool spawn_detached(void (*fn)(sock_t), sock_t arg) {
  auto* a = new ThreadArg{fn, arg};
  HANDLE h = CreateThread(nullptr, 0, thread_main, a, 0, nullptr);
  if (!h) {
    delete a;
    return false;
  }
  CloseHandle(h);
  return true;
}

}

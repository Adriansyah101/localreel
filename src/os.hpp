#pragma once
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace os {

enum class Capture { None, Stdout, All };

struct RunResult {
  int code = -1;
  std::string out;
  bool timedOut = false;
};

struct LanAddr {
  std::string ip;
  std::string iface;
  int prefix = 0;
};

struct HwInfo {
  std::uint64_t ramMB = 0;
  unsigned threads = 0;
};

struct FileLock {
  explicit FileLock(const fs::path& p);
  ~FileLock();
  FileLock(const FileLock&) = delete;
  FileLock& operator=(const FileLock&) = delete;
  bool held() const { return handle != -1; }
  std::intptr_t handle = -1;
  bool busy = false;
};

using sock_t = std::intptr_t;
constexpr sock_t BAD_SOCK = -1;

void init_console();
std::vector<std::string> args(int argc, char** argv);
fs::path exe_dir();
fs::path temp_dir();
std::string unique_suffix();
std::string local_time();
std::int64_t mtime_ticks(const fs::path& p);
fs::path find_program(const fs::path& root, const std::string& name);
fs::path system_program(const std::string& name);
bool xlsx_extract(const fs::path& dir);
// With a timeout the program is ended after that time. Without one, `live` gets each part of the output as soon as it is there.
RunResult run(const std::vector<std::string>& argv, Capture cap, const fs::path& cwd = {}, unsigned timeoutMs = 0,
              const std::function<void(std::string_view)>& live = {});
void open_target(const std::string& target);
// Other programs can rename or replace the file while it is open.
std::FILE* open_read(const fs::path& p);
// Renames a file or folder. One that another program has open just now is tried again while `waitMs` lasts; the time spent is taken from it.
std::error_code move_file(const fs::path& from, const fs::path& to, bool replace, int& waitMs);
// Whether move_file could replace this file now. True when there is none.
bool can_replace(const fs::path& p, int waitMs);
std::FILE* open_write(const fs::path& p);
bool flush_to_disk(std::FILE* f);
bool sync_dir(const fs::path& dir);
bool notes_supported(const fs::path& dir);
std::string read_note(const fs::path& p);
// 0 when there is no note.
std::size_t note_size(const fs::path& p);
std::error_code write_note(const fs::path& p, const std::string& text);
void remove_note(const fs::path& p);
std::error_code last_error();
bool seek(std::FILE* f, std::uint64_t off);
std::uint64_t open_size(std::FILE* f);
HwInfo hardware();
// The lower half of the version number in a program file or DLL, or 0. The file is not started.
std::uint32_t file_version(const fs::path& p);

std::vector<LanAddr> lan_ipv4();
void prepare_firewall(int port, const std::vector<LanAddr>& lan);

bool net_init();
// Takes the port, or fails when another program has it. Windows asks about the firewall only for a socket that listens.
sock_t bind_tcp(int port, std::string& err);
bool listen_tcp(sock_t s, std::string& err);
sock_t accept_conn(sock_t s);
std::uint32_t peer_ipv4(sock_t s);
long recv_some(sock_t s, char* buf, std::size_t len);
bool send_all(sock_t s, const char* buf, std::size_t len);
void close_sock(sock_t s);
// Also ends what other threads are waiting for on it.
void shutdown_sock(sock_t s);
void wake_listener(int port);
sock_t connect_loopback(int port, int recvTimeoutSec);
bool spawn_detached(void (*fn)(sock_t), sock_t arg);

}

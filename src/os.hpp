#pragma once
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace os {

enum class Capture { None, Stdout, All };

struct RunResult {
  int code = -1;
  std::string out;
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
RunResult run(const std::vector<std::string>& argv, Capture cap, const fs::path& cwd = {});
void open_target(const std::string& target);
std::FILE* open_read(const fs::path& p);
std::FILE* open_write(const fs::path& p);
bool flush_to_disk(std::FILE* f);
bool sync_dir(const fs::path& dir);
std::error_code last_error();
bool seek(std::FILE* f, std::uint64_t off);
HwInfo hardware();

std::vector<LanAddr> lan_ipv4();
void prepare_firewall(int port, const std::vector<LanAddr>& lan);

bool net_init();
sock_t listen_tcp(int port, std::string& err);
sock_t accept_conn(sock_t s);
std::uint32_t peer_ipv4(sock_t s);
long recv_some(sock_t s, char* buf, std::size_t len);
bool send_all(sock_t s, const char* buf, std::size_t len);
void close_sock(sock_t s);
void shutdown_sock(sock_t s);
void wake_listener(int port);
sock_t connect_loopback(int port, int recvTimeoutSec);
bool spawn_detached(void (*fn)(sock_t), sock_t arg);

}

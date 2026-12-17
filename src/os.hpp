#pragma once
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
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

using sock_t = std::intptr_t;
constexpr sock_t BAD_SOCK = -1;

void init_console();
std::vector<std::string> args(int argc, char** argv);
fs::path exe_dir();
fs::path temp_dir();
std::string unique_suffix();
std::string local_time();
// .NET DateTime.Ticks (UTC) so catalog_cache.json signatures from the old batch scanner still match.
std::int64_t mtime_ticks(const fs::path& p);
fs::path find_program(const fs::path& root, const std::string& name);
bool xlsx_extract(const fs::path& dir);
RunResult run(const std::vector<std::string>& argv, Capture cap, const fs::path& cwd = {});
void open_target(const std::string& target);
std::FILE* open_read(const fs::path& p);
std::FILE* open_write(const fs::path& p);
bool seek(std::FILE* f, std::uint64_t off);

std::vector<LanAddr> lan_ipv4();
void prepare_firewall(int port, const std::vector<LanAddr>& lan);

bool net_init();
sock_t listen_tcp(int port, std::string& err);
sock_t accept_conn(sock_t s);
long recv_some(sock_t s, char* buf, std::size_t len);
bool send_all(sock_t s, const char* buf, std::size_t len);
void close_sock(sock_t s);
void shutdown_sock(sock_t s);
void wake_listener(int port);
bool spawn_detached(void (*fn)(sock_t), sock_t arg);

}

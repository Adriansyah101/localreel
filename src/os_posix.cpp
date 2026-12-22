#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <set>

#include "core.hpp"

namespace {

bool executable(const fs::path& p) {
  std::error_code ec;
  return fs::is_regular_file(p, ec) && access(p.c_str(), X_OK) == 0;
}

}

fs::path u8p(std::string_view s) {
  return fs::path(std::string(s));
}

std::string u8s(const fs::path& p) {
  return p.generic_string();
}

namespace os {

void init_console() {
  signal(SIGPIPE, SIG_IGN);
}

std::vector<std::string> args(int argc, char** argv) {
  return std::vector<std::string>(argv + 1, argv + argc);
}

fs::path exe_dir() {
  std::error_code ec;
  fs::path p = fs::read_symlink("/proc/self/exe", ec);
  return ec ? fs::current_path() : p.parent_path();
}

fs::path temp_dir() {
  return fs::temp_directory_path();
}

std::string unique_suffix() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return std::to_string(getpid()) + "-" + std::to_string(ts.tv_sec) + std::to_string(ts.tv_nsec);
}

std::string local_time() {
  std::time_t t = std::time(nullptr);
  std::tm tm{};
  localtime_r(&t, &tm);
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm);
  return buf;
}

std::int64_t mtime_ticks(const fs::path& p) {
  struct stat st;
  if (stat(p.c_str(), &st) != 0) return 0;
  return std::int64_t(st.st_mtim.tv_sec) * 10000000LL + st.st_mtim.tv_nsec / 100 + 621355968000000000LL;
}

fs::path find_program(const fs::path& root, const std::string& name) {
  if (!root.empty() && executable(root / name)) return root / name;
  const char* path = std::getenv("PATH");
  std::string s = path ? path : "/usr/local/bin:/usr/bin:/bin";
  std::size_t start = 0;
  while (start <= s.size()) {
    std::size_t colon = s.find(':', start);
    std::string dir = s.substr(start, colon == std::string::npos ? std::string::npos : colon - start);
    if (fs::path(dir).is_absolute() && executable(fs::path(dir) / name)) return fs::path(dir) / name;
    if (colon == std::string::npos) break;
    start = colon + 1;
  }
  return {};
}

fs::path system_program(const std::string& name) {
  return find_program({}, name);
}

bool xlsx_extract(const fs::path& dir) {
  fs::path unzip = find_program({}, "unzip");
  if (!unzip.empty()) return run({unzip.string(), "-q", "-o", "book.xlsx"}, Capture::None, dir).code == 0;
  fs::path py = find_program({}, "python3");
  if (!py.empty()) return run({py.string(), "-I", "-m", "zipfile", "-e", "book.xlsx", "."}, Capture::None, dir).code == 0;
  warn("neither unzip nor python3 found; cannot read .xlsx.");
  return false;
}

RunResult run(const std::vector<std::string>& argv, Capture cap, const fs::path& cwd) {
  RunResult res;
  int fds[2] = {-1, -1};
  if (cap != Capture::None && pipe(fds) != 0) return res;
  pid_t pid = fork();
  if (pid == 0) {
    int nul = open("/dev/null", O_RDWR);
    dup2(nul, 0);
    dup2(cap != Capture::None ? fds[1] : nul, 1);
    dup2(cap == Capture::All ? fds[1] : nul, 2);
    if (fds[0] >= 0) {
      close(fds[0]);
      close(fds[1]);
    }
    if (!cwd.empty() && chdir(cwd.c_str()) != 0) _exit(127);
    std::vector<char*> av;
    for (const auto& a : argv) av.push_back(const_cast<char*>(a.c_str()));
    av.push_back(nullptr);
    execv(av[0], av.data());
    _exit(127);
  }
  if (fds[1] >= 0) close(fds[1]);
  if (pid < 0) {
    if (fds[0] >= 0) close(fds[0]);
    return res;
  }
  if (fds[0] >= 0) {
    char buf[8192];
    ssize_t n;
    while ((n = read(fds[0], buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR))
      if (n > 0) res.out.append(buf, std::size_t(n));
    close(fds[0]);
  }
  int status = 0;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
  res.code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  return res;
}

void open_target(const std::string& target) {
  fs::path xdg = find_program({}, "xdg-open");
  if (xdg.empty()) {
    std::printf("Open manually: %s\n", target.c_str());
    return;
  }
  pid_t pid = fork();
  if (pid == 0) {
    if (fork() == 0) {
      int nul = open("/dev/null", O_RDWR);
      dup2(nul, 0);
      dup2(nul, 1);
      dup2(nul, 2);
      execl(xdg.c_str(), xdg.c_str(), target.c_str(), static_cast<char*>(nullptr));
      _exit(127);
    }
    _exit(0);
  }
  if (pid > 0) waitpid(pid, nullptr, 0);
}

std::FILE* open_read(const fs::path& p) {
  return std::fopen(p.c_str(), "rb");
}

std::FILE* open_write(const fs::path& p) {
  return std::fopen(p.c_str(), "wb");
}

bool flush_to_disk(std::FILE* f) {
  return std::fflush(f) == 0 && fsync(fileno(f)) == 0;
}

bool seek(std::FILE* f, std::uint64_t off) {
  return fseeko(f, off_t(off), SEEK_SET) == 0;
}

FileLock::FileLock(const fs::path& p) {
  int fd = open(p.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
  if (fd < 0) return;
  if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
    handle = fd;
    return;
  }
  busy = errno == EWOULDBLOCK;
  close(fd);
}

FileLock::~FileLock() {
  if (held()) close(int(handle));
}

HwInfo hardware() {
  HwInfo hw;
  if (std::FILE* f = std::fopen("/proc/meminfo", "r")) {
    char line[256];
    unsigned long long kb;
    while (std::fgets(line, sizeof line, f))
      if (std::sscanf(line, "MemTotal: %llu kB", &kb) == 1) {
        hw.ramMB = kb / 1024;
        break;
      }
    std::fclose(f);
  }
  long n = sysconf(_SC_NPROCESSORS_ONLN);
  hw.threads = n > 0 ? unsigned(n) : 0;
  return hw;
}

std::vector<LanAddr> lan_ipv4() {
  std::set<std::string> gwIfaces;
  if (std::FILE* rt = std::fopen("/proc/net/route", "r")) {
    char line[512];
    while (std::fgets(line, sizeof line, rt)) {
      char iface[64];
      unsigned long dest, gw, flags;
      if (std::sscanf(line, "%63s %lx %lx %lx", iface, &dest, &gw, &flags) == 4 && dest == 0 && (flags & 0x3) == 0x3)
        gwIfaces.insert(iface);
    }
    std::fclose(rt);
  }
  std::vector<LanAddr> out;
  ifaddrs* ifs = nullptr;
  if (getifaddrs(&ifs) != 0) return out;
  for (ifaddrs* i = ifs; i; i = i->ifa_next) {
    if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || !gwIfaces.count(i->ifa_name)) continue;
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(i->ifa_addr)->sin_addr, ip, sizeof ip);
    int prefix = i->ifa_netmask ? __builtin_popcount(reinterpret_cast<sockaddr_in*>(i->ifa_netmask)->sin_addr.s_addr) : 32;
    out.push_back(LanAddr{ip, i->ifa_name, prefix});
  }
  freeifaddrs(ifs);
  return out;
}

void prepare_firewall(int port, const std::vector<LanAddr>& lan) {
  bool active = false;
  if (std::FILE* conf = std::fopen("/etc/ufw/ufw.conf", "r")) {
    char line[256];
    while (std::fgets(line, sizeof line, conf))
      if (std::strncmp(line, "ENABLED=yes", 11) == 0) active = true;
    std::fclose(conf);
  }
  if (!active) return;
  warn("ufw is active; it may block phone connections to port " + std::to_string(port) + ". Allow the LAN subnet with:");
  if (lan.empty()) std::printf("  sudo ufw allow from <LAN-subnet> to any port %d proto tcp\n", port);
  for (const auto& a : lan) {
    in_addr ip{};
    inet_pton(AF_INET, a.ip.c_str(), &ip);
    std::uint32_t mask = a.prefix == 0 ? 0 : htonl(0xFFFFFFFFu << (32 - a.prefix));
    ip.s_addr &= mask;
    char net[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &ip, net, sizeof net);
    std::printf("  sudo ufw allow from %s/%d to any port %d proto tcp\n", net, a.prefix, port);
  }
  std::printf("\n");
  std::fflush(stdout);
}

bool net_init() {
  return true;
}

sock_t listen_tcp(int port, std::string& err) {
  int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (s < 0) {
    err = std::strerror(errno);
    return BAD_SOCK;
  }
  int one = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(std::uint16_t(port));
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || listen(s, SOMAXCONN) != 0) {
    err = std::strerror(errno);
    close(s);
    return BAD_SOCK;
  }
  return s;
}

sock_t accept_conn(sock_t s) {
  int c = accept4(int(s), nullptr, nullptr, SOCK_CLOEXEC);
  if (c < 0) return BAD_SOCK;
  timeval tv{120, 0};
  setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  return c;
}

std::uint32_t peer_ipv4(sock_t s) {
  sockaddr_in a{};
  socklen_t len = sizeof a;
  return getpeername(int(s), reinterpret_cast<sockaddr*>(&a), &len) == 0 ? a.sin_addr.s_addr : 0;
}

long recv_some(sock_t s, char* buf, std::size_t len) {
  ssize_t n;
  while ((n = recv(int(s), buf, len, 0)) < 0 && errno == EINTR) {}
  return long(n);
}

bool send_all(sock_t s, const char* buf, std::size_t len) {
  while (len > 0) {
    ssize_t n = send(int(s), buf, len, MSG_NOSIGNAL);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    buf += n;
    len -= std::size_t(n);
  }
  return true;
}

void close_sock(sock_t s) {
  close(int(s));
}

void shutdown_sock(sock_t s) {
  shutdown(int(s), SHUT_RDWR);
}

void wake_listener(int port) {
  int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (s < 0) return;
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(std::uint16_t(port));
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a);
  close(s);
}

sock_t connect_loopback(int port, int recvTimeoutSec) {
  int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (s < 0) return BAD_SOCK;
  timeval tv{recvTimeoutSec, 0};
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(std::uint16_t(port));
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  int rc;
  while ((rc = connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a)) < 0 && errno == EINTR) {}
  if (rc != 0) {
    close(s);
    return BAD_SOCK;
  }
  return s;
}

namespace {
struct ThreadArg {
  void (*fn)(sock_t);
  sock_t arg;
};
void* thread_main(void* p) {
  ThreadArg a = *static_cast<ThreadArg*>(p);
  delete static_cast<ThreadArg*>(p);
  a.fn(a.arg);
  return nullptr;
}
}

bool spawn_detached(void (*fn)(sock_t), sock_t arg) {
  auto* a = new ThreadArg{fn, arg};
  pthread_t t;
  if (pthread_create(&t, nullptr, thread_main, a) != 0) {
    delete a;
    return false;
  }
  pthread_detach(t);
  return true;
}

}

#include <cstdio>
#include <stdexcept>

#include "core.hpp"

namespace {

void usage() {
  std::printf("Usage:\n");
  std::printf("  localreel scan [--disguise LIST]  Scan, disguise per options, build the catalog, open the browser\n");
  std::printf("  localreel serve [--port 8080]     Local HTTP server for phone access\n");
  std::printf("  localreel restore                 Restore original names of all disguised files and folders\n");
  std::printf("\nLIST: comma-separated mix of webm,mp4,other-video,audio,folders,artist, or none.\n");
  std::printf("Without --disguise the last options are used (.thumbnails/options.json), default webm,artist.\n");
}

int run_scan(const fs::path& root, bool restoreMode, const std::string* disguiseArg) {
  std::error_code ec;
  if (!fs::exists(root / TEMPLATE_HTML, ec)) {
    std::printf("[ERROR] %s not found in this folder.\n", TEMPLATE_HTML);
    return 1;
  }
  unsigned opts = 0;
  if (disguiseArg && !parse_disguise(*disguiseArg, opts)) {
    std::printf("[ERROR] Invalid --disguise option: %s\n", disguiseArg->c_str());
    usage();
    return 1;
  }
  fs::create_directories(root / THUMB_DIR);
  Manifest m = read_manifest(root);
  if (restoreMode) {
    restore(root, m);
  } else {
    if (disguiseArg) write_disguise_options(root, opts);
    else opts = read_disguise_options(root);
    std::printf("[INFO] Disguise options: %s\n", disguise_list(opts).c_str());
    disguise(root, m, opts);
  }
  generate_catalog(root, m);
  if (!restoreMode) os::open_target(u8s(root / OUTPUT_HTML));
  return 0;
}

int dispatch(const fs::path& root, const std::vector<std::string>& a) {
  if (a[0] == "restore" && a.size() == 1) return run_scan(root, true, nullptr);
  if (a[0] == "scan" && a.size() == 1) return run_scan(root, false, nullptr);
  if (a[0] == "scan" && a.size() == 3 && a[1] == "--disguise") return run_scan(root, false, &a[2]);
  if (a[0] == "serve" && (a.size() == 1 || (a.size() == 3 && a[1] == "--port"))) {
    double p = 8080;
    if (a.size() == 3 && (!parse_double(a[2], p) || p < 1 || p > 65535 || p != double(int(p)))) {
      std::printf("[ERROR] Invalid port: %s\n", a[2].c_str());
      return 1;
    }
    return serve(root, int(p));
  }
  std::string joined;
  for (const auto& s : a) joined += (joined.empty() ? "" : " ") + s;
  std::printf("[ERROR] Unknown arguments: %s\n", joined.c_str());
  usage();
  return 1;
}

#ifndef _WIN32
std::string menu_choice() {
  std::printf("========================================================\n");
  std::printf("  LOCALREEL\n");
  std::printf("========================================================\n");
  std::printf("  [1] Scan & Open Catalog\n");
  std::printf("  [2] Run Local Phone Server\n");
  std::printf("  [3] Restore Original Names\n");
  std::printf("========================================================\n");
  for (;;) {
    std::printf("Choose [1-3]: ");
    std::fflush(stdout);
    char line[64];
    if (!std::fgets(line, sizeof line, stdin)) return {};
    if (line[0] == '1') return "scan";
    if (line[0] == '2') return "serve";
    if (line[0] == '3') return "restore";
  }
}
#endif

}

int run_command(const fs::path& root, const std::vector<std::string>& args) {
  try {
    return dispatch(root, args);
  } catch (const std::exception& e) {
    std::printf("[ERROR] %s\n", e.what());
    return 1;
  }
}

int main(int argc, char** argv) {
  os::init_console();
  std::vector<std::string> a = os::args(argc, argv);
  if (!a.empty()) return run_command(os::exe_dir(), a);
#ifdef _WIN32
  return gui_main(os::exe_dir());
#else
  std::string c = menu_choice();
  if (c.empty()) return 1;
  int rc = run_command(os::exe_dir(), {c});
  std::printf("\nPress Enter to exit...");
  std::fflush(stdout);
  std::getchar();
  return rc;
#endif
}

#include <cstdio>
#include <cstring>
#include <stdexcept>

#include "core.hpp"

namespace {

std::string model_choices() {
  std::vector<std::string> names = sub_model_names();
  std::string out = names.front();
  for (std::size_t i = 1; i < names.size(); i++) out += (i + 1 < names.size() ? ", " : " or ") + names[i];
  return out;
}

void usage() {
  std::printf("Usage:\n");
  std::printf("  localreel scan [--disguise LIST]  Scan, disguise per options, build the catalog, open the browser\n");
  std::printf("  localreel serve [--port 8080]     Local HTTP server for phone access\n");
  std::printf("  localreel restore                 Restore original names of all disguised files and folders\n");
  std::printf("  localreel sub [--model MODEL] [--lang auto|CODE] [--translate CODE] [--ollama-model NAME] [--force]\n");
  std::printf("                                    Optional auto-subtitles with whisper-cli (capable PC only)\n");
  std::printf("  localreel sub --fix ID --from MM:SS --to MM:SS [--model MODEL] [--lang auto|CODE]\n");
  std::printf("                                    Transcribe up to %lld s of one video again and replace its subtitles there\n",
              FIX_MAX_MS / 1000);
  std::printf("  localreel sub --check             Show hardware and tool status for auto-subtitles\n");
  std::printf("  localreel sub --setup [--model MODEL] [--yes]\n");
  std::printf("                                    Download whisper-cli and a Whisper model into the whisper folder\n");
  std::printf("  localreel --version               Show the version\n");
  std::printf("\nLIST: comma-separated mix of webm,mp4,other-video,audio,folders,artist, or none.\n");
  std::printf("Without --disguise the last options are used (.thumbnails/options.json), default webm,artist.\n");
  std::printf("MODEL: %s. Without it sub uses the largest model file this PC can run\n"
              "       (large-v3 only when there is no other), and --setup downloads %s\n"
              "       when there is none.\n",
              model_choices().c_str(), sub_model_names().front().c_str());
  std::printf("ID: the 16-character name of the video's .thumbnails/ID.orig.vtt. Times may also be H:MM:SS.\n");
  std::printf("CODE: 2-3 letter ISO 639 code. --translate en uses Whisper; other codes need Ollama (default model %s,\n"
              "      or %s with more than %llu MB VRAM).\n",
              OLLAMA_SMALL_MODEL, OLLAMA_LARGE_MODEL, (unsigned long long)OLLAMA_SMALL_MAX_VRAM_MB);
}

int run_sub(const fs::path& root, const std::vector<std::string>& a) {
  SubOptions o;
  for (std::size_t i = 1; i < a.size(); i++) {
    const std::string& k = a[i];
    const std::string* val = i + 1 < a.size() ? &a[i + 1] : nullptr;
    if (k == "--check") {
      o.check = true;
    } else if (k == "--force") {
      o.force = true;
    } else if (k == "--lang" && val && (*val == "auto" || is_whisper_lang(*val))) {
      o.lang = a[++i];
    } else if (k == "--translate" && val && is_lang_code(*val)) {
      o.translate = a[++i];
    } else if (k == "--ollama-model" && val && !val->empty()) {
      o.ollamaModel = a[++i];
    } else if (k == "--setup") {
      o.setup = true;
    } else if (k == "--model" && val && is_sub_model(*val)) {
      o.model = a[++i];
    } else if (k == "--yes") {
      o.yes = true;
    } else if (k == "--fix" && val && is_hex16(*val)) {
      o.fix = a[++i];
    } else if (k == "--from" && val) {
      o.from = a[++i];
    } else if (k == "--to" && val) {
      o.to = a[++i];
    } else {
      if (k == "--model") std::printf("[ERROR] --model must be %s.\n", model_choices().c_str());
      else if (k == "--lang" && val) std::printf("[ERROR] --lang: Whisper does not know the language code '%s'.\n", val->c_str());
      else if (k == "--fix") std::printf("[ERROR] --fix needs the 16-character video ID (lowercase hex).\n");
      else std::printf("[ERROR] Invalid sub argument: %s\n", k.c_str());
      usage();
      return 1;
    }
  }
  bool fixing = !o.fix.empty() || !o.from.empty() || !o.to.empty();
  bool runOnly = o.check || o.force || o.lang != "auto" || !o.translate.empty() || !o.ollamaModel.empty() || fixing;
  if (o.setup ? runOnly : o.yes) {
    std::printf("[ERROR] --yes goes only with --setup, and --setup takes only --model and --yes.\n");
    usage();
    return 1;
  }
  if (fixing && (o.fix.empty() || o.check || o.force || !o.translate.empty() || !o.ollamaModel.empty())) {
    std::printf("[ERROR] --from and --to go only with --fix, and --fix takes only --from, --to, --model and --lang.\n");
    usage();
    return 1;
  }
  if (fixing) {
    std::string problem = fix_range_problem(o.from, o.to);
    if (!problem.empty()) {
      std::printf("[ERROR] %s\n", problem.c_str());
      return 1;
    }
  }
  return subtitles(root, o);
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
  os::FileLock lock(root / THUMB_DIR / SUB_LOCK);
  if (lock.busy) {
    std::printf("[ERROR] Another scan, restore or sub is running in this folder. Wait for it to finish or stop it, then start %s again.\n",
                restoreMode ? "restore" : "scan");
    return 1;
  }
  if (!lock.held()) warn("Cannot create the lock file; temporary files and orphan subtitles are not cleaned up.");
  Manifest m = read_manifest(root);
  if (restoreMode) {
    restore(root, m);
  } else {
    if (disguiseArg) write_disguise_options(root, opts);
    else opts = read_disguise_options(root);
    std::printf("[INFO] Disguise options: %s\n", disguise_list(opts).c_str());
    disguise(root, m, opts);
  }
  generate_catalog(root, m, lock.held());
  if (!restoreMode) os::open_target(u8s(root / OUTPUT_HTML));
  return 0;
}

int dispatch(const fs::path& root, const std::vector<std::string>& a) {
  if (a[0] == "restore" && a.size() == 1) return run_scan(root, true, nullptr);
  if (a[0] == "scan" && a.size() == 1) return run_scan(root, false, nullptr);
  if (a[0] == "scan" && a.size() == 3 && a[1] == "--disguise") return run_scan(root, false, &a[2]);
  if (a[0] == "sub") return run_sub(root, a);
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
#ifdef LOCALREEL_UPDATES
  std::printf("  [4] Check for Updates\n");
  const char* range = "1-4";
#else
  const char* range = "1-3";
#endif
  std::printf("========================================================\n");
  for (;;) {
    std::printf("Choose [%s]: ", range);
    std::fflush(stdout);
    char line[64];
    if (!std::fgets(line, sizeof line, stdin)) return {};
    if (line[0] == '1') return "scan";
    if (line[0] == '2') return "serve";
    if (line[0] == '3') return "restore";
#ifdef LOCALREEL_UPDATES
    if (line[0] == '4') return "update";
#endif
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
  if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
    std::printf("LocalReel %s\n", LOCALREEL_VERSION);
    return 0;
  }
  os::init_console();
  std::vector<std::string> a = os::args(argc, argv);
  if (!a.empty()) return run_command(os::exe_dir(), a);
#ifdef _WIN32
  return gui_main(os::exe_dir());
#else
#ifdef LOCALREEL_UPDATES
  update_cleanup(os::exe_dir());
#endif
  std::string c = menu_choice();
  if (c.empty()) return 1;
#ifdef LOCALREEL_UPDATES
  int rc = c == "update" ? update_menu(os::exe_dir()) : run_command(os::exe_dir(), {c});
#else
  int rc = run_command(os::exe_dir(), {c});
#endif
  std::printf("\nPress Enter to exit...");
  std::fflush(stdout);
  std::getchar();
  return rc;
#endif
}

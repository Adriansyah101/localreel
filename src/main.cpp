#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#include "core.hpp"

namespace {

using Args = std::vector<std::string>;
constexpr const char* PROFILE_FILE = "profiles.json";

std::string model_choices() {
  std::vector<std::string> names = sub_model_names();
  std::string out = names.front();
  for (std::size_t i = 1; i < names.size(); i++) out += (i + 1 < names.size() ? ", " : " or ") + names[i];
  return out;
}

void usage() {
  std::printf("Usage:\n");
  std::printf("  localreel scan [--disguise LIST] [--jobs 1|2]\n");
  std::printf("                                    Scan, disguise per options, build the catalog, open the browser. --jobs sets how many\n");
  std::printf("                                    videos get their preview at the same time (default %d)\n", SPRITE_JOBS);
  std::printf("  localreel scan --dry-run [--disguise LIST]\n");
  std::printf("                                    Only list what scan would rename; writes nothing and opens no browser\n");
  std::printf("  localreel serve [--port 8080]     Local HTTP server for phone access\n");
  std::printf("  localreel restore                 Restore original names of all disguised files and folders\n");
  std::printf("  localreel sub [--model MODEL] [--lang auto|CODE] [--translate CODE] [--ollama-model NAME] [--force]\n");
  std::printf("                [--auto-fallback] [--outdated] [--profile NAME]\n");
  std::printf("                                    Optional auto-subtitles with whisper-cli (capable PC only). When the GPU runs\n");
  std::printf("                                    out of memory, --auto-fallback changes to a lighter model without asking.\n");
  std::printf("                                    --outdated also makes outdated translations into the --translate language again\n");
  std::printf("  localreel sub --fix ID --from MM:SS --to MM:SS [--model MODEL] [--lang auto|CODE]\n");
  std::printf("                                    Transcribe up to %lld s of one video again and replace its subtitles there\n",
              FIX_MAX_MS / 1000);
  std::printf("  localreel sub --undo ID           Put back the subtitles from before the last --fix of that video\n");
  std::printf("  localreel sub --redo ID --lang auto|CODE [--model MODEL] [--translate CODE] [--ollama-model NAME] [--auto-fallback]\n");
  std::printf("                                    Transcribe one whole video again and pin CODE to it; auto removes the pin\n");
  std::printf("  localreel sub --languages         List every video with its ID, subtitle language, pinned language, translations and\n");
  std::printf("                                    the Whisper version of its subtitles compared with the local one\n");
  std::printf("  localreel sub --export srt|ass [--force]\n");
  std::printf("                                    Write every subtitle track to the subtitles-export folder. Files there that\n");
  std::printf("                                    differ are kept unless --force is given\n");
  std::printf("  localreel sub --save-profile NAME OPTIONS\n");
  std::printf("                                    Save --model, --lang, --translate, --ollama-model, --auto-fallback and --outdated\n");
  std::printf("                                    under a name for --profile NAME; options given next to --profile win\n");
  std::printf("  localreel sub --profiles          List the saved profiles. sub --delete-profile NAME deletes one\n");
  std::printf("  localreel sub --refilter [--dry-run]\n");
  std::printf("                                    Remove saved cues without a letter or digit; --dry-run only lists them\n");
  std::printf("  localreel sub --regenerate outdated|all [--model MODEL] [--lang auto|CODE] [--dry-run | --yes]\n");
  std::printf("                                    Back up the subtitles of an older Whisper version and make them again; all adds those\n");
  std::printf("                                    without a version. --dry-run only lists them, --yes skips the question\n");
  std::printf("                                    and ends with [PLAN] and a SHA-256 when the run can start. --yes --expect SHA-256 runs\n");
  std::printf("                                    only that plan: when anything in it changed, nothing is done and the exit code is 3\n");
  std::printf("  localreel sub --recover           Finish or undo changes of subtitles that were interrupted; transcribes nothing\n");
  std::printf("  localreel sub --restore-regen ID  Put back all subtitle files of that video from its newest backup\n");
  std::printf("  localreel sub --check             Show hardware and tool status for auto-subtitles\n");
  std::printf("  localreel sub --check-updates     Compare the installed Whisper with the newest whisper.cpp release; changes nothing\n");
  std::printf("  localreel sub --setup [--model MODEL] [--yes]\n");
  std::printf("                                    Download whisper-cli and a Whisper model into the whisper folder\n");
  std::printf("  localreel components [--latest]   Show the installed versions of Whisper, its model, the CUDA libraries, FFmpeg and Ollama.\n");
  std::printf("                                    --latest also asks GitHub for the newest ones; nothing is installed\n");
  std::printf("  localreel --version               Show the version\n");
  std::printf("\nLIST: comma-separated mix of webm,mp4,other-video,audio,folders,artist, or none.\n");
  std::printf("Without --disguise the last options are used (.thumbnails/options.json), default webm,artist.\n");
  std::printf("MODEL: %s. Without it sub uses the largest model file this PC can run\n"
              "       (large-v3 only when there is no other), and --setup downloads the one recommended\n"
              "       for this PC when there is none. %s\n",
              model_choices().c_str(), sub_translate_note("large-v3-turbo").c_str());
  std::printf("ID: the 16-character name of the video's .thumbnails/ID.orig.vtt. Times may also be H:MM:SS.\n");
  std::printf("CODE: 2-3 letter ISO 639 code. --translate en uses Whisper; other codes need Ollama (default model %s,\n"
              "      or %s with more than %llu MB VRAM).\n",
              OLLAMA_SMALL_MODEL, OLLAMA_LARGE_MODEL, (unsigned long long)OLLAMA_SMALL_MAX_VRAM_MB);
}

std::string joined(const Args& a) {
  std::string s;
  for (const std::string& x : a) s += (s.empty() ? "" : " ") + x;
  return s;
}

bool is_profile_name(const std::string& s) {
  return !s.empty() && s.size() <= 32 && s[0] != '-' && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") == std::string::npos;
}

// Only options that say how subtitles are made. --force in a profile would rebuild the whole collection each time it is used.
bool is_profile_args(const Args& a) {
  for (std::size_t i = 0; i < a.size(); i++) {
    if (a[i] == "--auto-fallback" || a[i] == "--outdated") continue;
    if ((a[i] != "--model" && a[i] != "--lang" && a[i] != "--translate" && a[i] != "--ollama-model") || ++i == a.size()) return false;
  }
  return !a.empty();
}

std::map<std::string, Args> read_profiles(const fs::path& root) {
  std::map<std::string, Args> out;
  fs::path p = root / THUMB_DIR / PROFILE_FILE;
  if (!fs::exists(p)) return out;
  Json j;
  bool ok = json_parse(read_file(p), j) && j.kind == Json::Obj;
  for (const auto& [name, list] : j.o) {
    Args& a = out[name];
    for (const Json& x : list.a) a.push_back(x.s);
    ok = ok && is_profile_name(name) && is_profile_args(a);
  }
  if (!ok) throw std::runtime_error(std::string(THUMB_DIR) + "/" + PROFILE_FILE + " is damaged. Correct it, or delete it to forget the saved profiles");
  return out;
}

void write_profiles(const fs::path& root, const std::map<std::string, Args>& profiles) {
  std::string o;
  for (const auto& [name, a] : profiles) {
    o += o.empty() ? "{\n  " : ",\n  ";
    json_str(o, name);
    o += ": [";
    for (std::size_t i = 0; i < a.size(); i++) {
      if (i) o += ", ";
      json_str(o, a[i]);
    }
    o += "]";
  }
  fs::create_directories(root / THUMB_DIR);
  write_atomic(root / THUMB_DIR / PROFILE_FILE, (o.empty() ? "{" : o) + "\n}\n");
}

int list_profiles(const fs::path& root) {
  std::map<std::string, Args> profiles = read_profiles(root);
  if (profiles.empty()) std::printf("[INFO] There are no saved profiles.\n");
  for (const auto& [name, a] : profiles) std::printf("%s: %s\n", name.c_str(), joined(a).c_str());
  return 0;
}

int no_profile(const std::string& name) {
  std::printf("[ERROR] There is no profile named %s. localreel sub --profiles lists the saved ones.\n", name.c_str());
  return 1;
}

int delete_profile(const fs::path& root, const std::string& name) {
  std::map<std::string, Args> profiles = read_profiles(root);
  if (!profiles.erase(name)) return no_profile(name);
  write_profiles(root, profiles);
  std::printf("[DONE] Deleted the profile %s.\n", name.c_str());
  return 0;
}

int save_profile(const fs::path& root, const std::string& name, const Args& options) {
  std::map<std::string, Args> profiles = read_profiles(root);
  bool replaced = profiles.count(name) != 0;
  profiles[name] = options;
  write_profiles(root, profiles);
  std::printf("[DONE] %s the profile %s: %s\n", replaced ? "Replaced" : "Saved", name.c_str(), joined(options).c_str());
  return 0;
}

int check_whisper(const fs::path& root) {
  WhisperUpdate u = whisper_check(root, false);
  std::printf("%s", whisper_report(u).c_str());
  if (!u.warning.empty()) warn(u.warning);
  return whisper_compared(u.result) ? 0 : 1;
}

int run_sub(const fs::path& root, Args a) {
  if (a.size() == 2 && a[1] == "--check-updates") return check_whisper(root);
  if (a.size() == 2 && a[1] == "--profiles") return list_profiles(root);
  if (a.size() == 3 && a[1] == "--delete-profile") return delete_profile(root, a[2]);
  std::string save;
  if (a.size() > 1 && a[1] == "--save-profile") {
    if (a.size() < 3 || !is_profile_name(a[2]) || !is_profile_args({a.begin() + 3, a.end()})) {
      std::printf("[ERROR] --save-profile needs a name (up to 32 of a-z, 0-9, - and _) and then one or more of --model, --lang, --translate, "
                  "--ollama-model, --auto-fallback and --outdated.\n");
      return 1;
    }
    save = a[2];
    a.erase(a.begin() + 1, a.begin() + 3);
  } else if (auto p = std::find(a.begin(), a.end(), "--profile"); p != a.end() && p + 1 != a.end()) {
    if (std::find(a.begin(), a.end(), "--regenerate") != a.end()) {
      std::printf("[ERROR] --regenerate does not go with --profile. Give --model and --lang themselves.\n");
      usage();
      return 1;
    }
    std::string name = p[1];
    std::map<std::string, Args> profiles = read_profiles(root);
    auto saved = profiles.find(name);
    if (saved == profiles.end()) return no_profile(name);
    std::printf("[INFO] Profile %s: %s\n", name.c_str(), joined(saved->second).c_str());
    a.erase(p, p + 2);
    // In front of the options that were typed, because the last one given wins.
    a.insert(a.begin() + 1, saved->second.begin(), saved->second.end());
  }
  SubOptions o;
  bool langGiven = false;
  for (std::size_t i = 1; i < a.size(); i++) {
    const std::string& k = a[i];
    const std::string* val = i + 1 < a.size() ? &a[i + 1] : nullptr;
    if (k == "--check") {
      o.check = true;
    } else if (k == "--force") {
      o.force = true;
    } else if (k == "--auto-fallback") {
      o.autoFallback = true;
    } else if (k == "--lang" && val && (*val == "auto" || is_whisper_lang(*val))) {
      o.lang = a[++i];
      langGiven = true;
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
    } else if (k == "--undo" && val && is_hex16(*val)) {
      o.undo = a[++i];
    } else if (k == "--restore-regen" && val && is_hex16(*val)) {
      o.restoreRegen = a[++i];
    } else if (k == "--expect" && val && is_sha256(*val)) {
      o.expect = a[++i];
    } else if (k == "--recover") {
      o.recover = true;
    } else if (k == "--redo" && val && is_hex16(*val)) {
      o.redo = a[++i];
    } else if (k == "--languages") {
      o.languages = true;
    } else if (k == "--refilter") {
      o.refilter = true;
    } else if (k == "--outdated") {
      o.outdated = true;
    } else if (k == "--regenerate" && val && (*val == "outdated" || *val == "all")) {
      o.regenerate = a[++i];
    } else if (k == "--export" && val && (*val == "srt" || *val == "ass")) {
      o.exportAs = a[++i];
    } else if (k == "--dry-run") {
      o.dryRun = true;
    } else if (k == "--from" && val) {
      o.from = a[++i];
    } else if (k == "--to" && val) {
      o.to = a[++i];
    } else {
      if (k == "--model") std::printf("[ERROR] --model must be %s.\n", model_choices().c_str());
      else if (k == "--lang" && val) std::printf("[ERROR] --lang: Whisper does not know the language code '%s'.\n", val->c_str());
      else if (k == "--fix" || k == "--undo" || k == "--redo" || k == "--restore-regen")
        std::printf("[ERROR] %s needs the 16-character video ID (lowercase hex).\n", k.c_str());
      else if (k == "--export") std::printf("[ERROR] --export needs srt or ass.\n");
      else if (k == "--expect") std::printf("[ERROR] --expect needs the 64 characters (lowercase hex) of a [PLAN] line.\n");
      else if (k == "--regenerate") std::printf("[ERROR] --regenerate needs outdated or all.\n");
      else std::printf("[ERROR] Invalid sub argument: %s\n", k.c_str());
      usage();
      return 1;
    }
  }
  if ((!o.undo.empty() || !o.restoreRegen.empty()) && a.size() != 3) {
    std::printf("[ERROR] %s takes only the video ID and no other option.\n", o.undo.empty() ? "--restore-regen" : "--undo");
    usage();
    return 1;
  }
  if ((o.languages || o.recover) && a.size() != 2) {
    std::printf("[ERROR] %s takes no other option.\n", o.recover ? "--recover" : "--languages");
    usage();
    return 1;
  }
  if (!o.regenerate.empty()) {
    SubOptions allowed;
    allowed.regenerate = o.regenerate;
    allowed.model = o.model;
    allowed.lang = o.lang;
    allowed.dryRun = o.dryRun;
    allowed.yes = o.yes && !o.dryRun;
    if (allowed.yes) allowed.expect = o.expect;
    if (o != allowed) {
      std::printf("[ERROR] --regenerate takes only outdated or all, --model, --lang, and either --dry-run or --yes. --expect goes only with "
                  "--yes.\n");
      usage();
      return 1;
    }
  }
  if (!o.expect.empty() && o.regenerate.empty()) {
    std::printf("[ERROR] --expect goes only with --regenerate and --yes.\n");
    usage();
    return 1;
  }
  if (o.refilter ? a.size() != (o.dryRun ? 3u : 2u) : o.dryRun && o.regenerate.empty()) {
    std::printf("[ERROR] --dry-run goes only with --refilter or --regenerate, and --refilter takes no other option.\n");
    usage();
    return 1;
  }
  if (!o.exportAs.empty() && a.size() != (o.force ? 4u : 3u)) {
    std::printf("[ERROR] --export takes only srt or ass, and --force.\n");
    usage();
    return 1;
  }
  if (o.outdated && (o.translate.empty() || !o.redo.empty() || !o.fix.empty())) {
    std::printf("[ERROR] --outdated needs --translate and does not go with --redo or --fix.\n");
    usage();
    return 1;
  }
  bool fixing = !o.fix.empty() || !o.from.empty() || !o.to.empty();
  bool runOnly = o.check || o.force || o.lang != "auto" || !o.translate.empty() || !o.ollamaModel.empty() || o.autoFallback || fixing ||
                 !o.redo.empty();
  if (o.setup ? runOnly : o.yes && o.regenerate.empty()) {
    std::printf("[ERROR] --yes goes only with --setup or --regenerate, and --setup takes only --model and --yes.\n");
    usage();
    return 1;
  }
  if (!o.redo.empty() && (!langGiven || o.check || o.force || fixing)) {
    std::printf("[ERROR] --redo needs --lang (a language code, or auto to detect it) and does not go with --check, --force or --fix.\n");
    usage();
    return 1;
  }
  if (fixing && (o.fix.empty() || o.check || o.force || o.autoFallback || !o.translate.empty() || !o.ollamaModel.empty())) {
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
  return save.empty() ? subtitles(root, o) : save_profile(root, save, {a.begin() + 1, a.end()});
}

struct ScanOptions {
  const std::string* disguise = nullptr;
  bool dryRun = false;
  int jobs = SPRITE_JOBS;
};

int folder_busy(const char* command) {
  std::printf("[ERROR] Another scan, restore or sub is running in this folder. Wait for it to finish or stop it, then start %s again.\n", command);
  return 1;
}

// Writes nothing, so it does not create the lock file either. One that cannot be opened belongs to a running command.
int dry_run(const fs::path& root, const ScanOptions& o, unsigned opts) {
  std::error_code ec;
  fs::path lock = root / THUMB_DIR / SUB_LOCK;
  if (fs::exists(lock, ec)) {
    std::FILE* f = os::open_read(lock);
    if (!f) return folder_busy("scan");
    std::fclose(f);
  }
  Manifest m = read_manifest(root);
  Tree t = collect_tree(root);
  sync_manifest(t, m);
  if (!check_names(root, t, m, "scan", true)) return 1;
  if (!o.disguise) opts = read_disguise_options(root);
  std::printf("[INFO] Disguise options: %s\n", disguise_list(opts).c_str());
  preview_disguise(root, t, m, opts);
  return 0;
}

int scan_or_restore(const fs::path& root, bool restoreMode, const ScanOptions& o, unsigned opts) {
  const char* command = restoreMode ? "restore" : "scan";
  os::FileLock lock(root / THUMB_DIR / SUB_LOCK);
  if (lock.busy) return folder_busy(command);
  // Asked before any file gets another name, because the page would then still point to the old ones.
  if (!os::can_replace(root / OUTPUT_HTML, FILE_WAIT_MS)) {
    std::printf("[ERROR] %s is open in another program or read-only, so it cannot be replaced. Nothing was changed.\n"
                "  Close that program or stop the phone server, then start %s again.\n", OUTPUT_HTML, command);
    return 1;
  }
  if (!lock.held()) warn("Cannot create the lock file; temporary files and orphan subtitles are not cleaned up.");
  Manifest m = read_manifest(root);
  Tree t = collect_tree(root);
  if (sync_manifest(t, m)) m.changed = true;
  if (!check_names(root, t, m, command)) return 1;
  if (restoreMode) {
    restore(root, t, m);
  } else {
    if (o.disguise) write_disguise_options(root, opts);
    else opts = read_disguise_options(root);
    std::printf("[INFO] Disguise options: %s\n", disguise_list(opts).c_str());
    disguise(root, t, m, opts);
  }
  generate_catalog(root, m, lock.held(), o.jobs);
  if (!restoreMode) os::open_target(u8s(root / OUTPUT_HTML));
  return 0;
}

int run_scan(const fs::path& root, bool restoreMode, const ScanOptions& o) {
  std::error_code ec;
  if (!fs::exists(root / TEMPLATE_HTML, ec)) {
    std::printf("[ERROR] %s not found in this folder.\n", TEMPLATE_HTML);
    return 1;
  }
  unsigned opts = 0;
  if (o.disguise && !parse_disguise(*o.disguise, opts)) {
    std::printf("[ERROR] Invalid --disguise option: %s\n", o.disguise->c_str());
    usage();
    return 1;
  }
  if (o.dryRun) return dry_run(root, o, opts);
  bool made = fs::create_directories(root / THUMB_DIR);
  int rc = scan_or_restore(root, restoreMode, o, opts);
  // A run that stopped before it did anything leaves no empty folder; remove() does not delete one with files in it.
  if (rc && made) fs::remove(root / THUMB_DIR, ec);
  return rc;
}

bool scan_options(const Args& a, ScanOptions& o) {
  bool jobsGiven = false;
  for (std::size_t i = 1; i < a.size(); i++) {
    bool value = i + 1 < a.size();
    if (a[i] == "--dry-run" && !o.dryRun) {
      o.dryRun = true;
    } else if (a[i] == "--disguise" && value && !o.disguise) {
      o.disguise = &a[++i];
    } else if (a[i] == "--jobs" && value && !jobsGiven && a[i + 1].size() == 1 && a[i + 1][0] >= '1' && a[i + 1][0] <= '0' + MAX_SPRITE_JOBS) {
      o.jobs = a[++i][0] - '0';
      jobsGiven = true;
    } else {
      return false;
    }
  }
  return !(o.dryRun && jobsGiven);
}

int dispatch(const fs::path& root, const std::vector<std::string>& a) {
  if (a[0] == "restore" && a.size() == 1) return run_scan(root, true, {});
  ScanOptions o;
  if (a[0] == "scan" && scan_options(a, o)) return run_scan(root, false, o);
  if (a[0] == "sub") return run_sub(root, a);
  if (a[0] == "components" && (a.size() == 1 || (a.size() == 2 && a[1] == "--latest"))) return list_parts(root, a.size() == 2);
  if (a[0] == "serve" && (a.size() == 1 || (a.size() == 3 && a[1] == "--port"))) {
    double p = 8080;
    if (a.size() == 3 && (!parse_double(a[2], p) || p < 1 || p > 65535 || p != double(int(p)))) {
      std::printf("[ERROR] Invalid port: %s\n", a[2].c_str());
      return 1;
    }
    return serve(root, int(p));
  }
  std::printf("[ERROR] Unknown arguments: %s\n", joined(a).c_str());
  usage();
  return 1;
}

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
  return gui_main(os::exe_dir());
}

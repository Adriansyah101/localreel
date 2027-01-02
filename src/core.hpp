#pragma once
#include <atomic>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "os.hpp"
#include "version.hpp"

inline constexpr const char* TEMPLATE_HTML = "localreel.html";
inline constexpr const char* OUTPUT_HTML = "localreel-active.html";
inline constexpr const char* EXCEL_FILES[] = {"video_list.xlsx", "daftar_video.xlsx"};
inline constexpr const char* THUMB_DIR = ".thumbnails";
inline constexpr const char* SUB_LOCK = "sub.lock";
inline constexpr const char* SUB_TEXT = "subtitles.js";
inline constexpr const char* STEALTH_EXT = ".bin";
inline constexpr const char* ARTIST_DIR = "Artist-main";
// Starts the message that the GUI also shows in a dialog.
inline constexpr const char* UNKNOWN_NAMES = "Original names unknown: ";
inline constexpr const char* WHISPER_DIR = "whisper";
inline constexpr const char* WHISPER_TESTED = "b5907";
inline constexpr const char* OLLAMA_SMALL_MODEL = "qwen2.5:3b";
inline constexpr const char* OLLAMA_LARGE_MODEL = "qwen2.5:7b";
inline constexpr std::uint64_t OLLAMA_SMALL_MAX_VRAM_MB = 4500;

fs::path u8p(std::string_view s);
std::string u8s(const fs::path& p);
std::string lower_ascii(std::string s);
bool ieq(std::string_view a, std::string_view b);
bool is_hex16(std::string_view s);
std::string ext_lower(std::string_view name);
bool in_artist_tree(std::string_view origRel);

enum : unsigned { D_WEBM = 1, D_MP4 = 2, D_OTHER_VIDEO = 4, D_AUDIO = 8, D_FOLDERS = 16, D_ARTIST = 32 };
inline constexpr unsigned D_VIDEO = D_WEBM | D_MP4 | D_OTHER_VIDEO;
inline constexpr unsigned D_DEFAULT = D_WEBM | D_ARTIST;
inline constexpr unsigned D_ALL = D_VIDEO | D_AUDIO | D_FOLDERS | D_ARTIST;
struct MediaType {
  const char* ext;
  const char* mime;
  unsigned opt;
};
const MediaType* media_type(std::string_view ext);
bool known_mime(std::string_view mime);
std::string clean_inline(std::string_view s);
void put_utf8(std::string& s, std::uint32_t cp);
std::string fmt_double(double v);
bool parse_double(std::string_view s, double& out);
std::string sha256_hex16(std::string_view s);
std::string sha256_hex(std::string_view s);
std::string sha256_file_hex(const fs::path& p);
std::string read_bytes(const fs::path& p);
std::string read_file(const fs::path& p);
// How long a file that another program has open is waited for.
inline constexpr int FILE_WAIT_MS = 3000;
void write_atomic(const fs::path& p, const std::string& data);
void warn(const std::string& msg);

struct Json {
  enum Kind { Null, Bool, Num, Str, Arr, Obj } kind = Null;
  double n = 0;
  std::string s;
  std::vector<Json> a;
  std::vector<std::pair<std::string, Json>> o;
  const Json* get(std::string_view key) const;
  std::string str(std::string_view key) const;
};
bool json_parse(std::string_view text, Json& out);
void json_str(std::string& out, std::string_view s);

struct CatalogItem {
  long long no = 0;
  std::string folder, title, origTitle, artist;
};
std::vector<CatalogItem> read_xlsx_catalog(const fs::path& xlsx);

struct FolderEntry {
  std::string origName, origRelPath;
};
struct FileEntry {
  std::string origName, origExt, origFolder, origRelPath, mime, thumbHash;
};
struct ArtistEntry {
  std::string origName, origExt, origRelPath, mime;
};
struct Manifest {
  std::map<std::string, FolderEntry> folders;
  std::map<std::string, FileEntry> files;
  std::map<std::string, ArtistEntry> artistFiles;
  bool changed = false;
  std::size_t missingFiles = 0, missingFolders = 0;
};

struct Tree {
  std::vector<std::string> files;
  std::vector<std::string> dirs;
  bool complete = true;
};

// With `stop` set it ends at the next file and leaves no folder open. The tree is then not complete.
Tree collect_tree(const fs::path& root, const std::atomic<bool>* stop = nullptr);
Manifest read_manifest(const fs::path& root);
void write_manifest(const fs::path& root, const Manifest& m);
bool sync_manifest(const Tree& t, Manifest& m);
bool check_names(const fs::path& root, const Tree& t, Manifest& m, const char* command, bool readOnly = false);
std::string orig_rel(const Manifest& m, std::string_view rel, bool isDir);
std::string orig_folder_label(const fs::path& root, const Manifest& m, std::string_view rel);
bool parse_disguise(std::string_view list, unsigned& opts);
std::string disguise_list(unsigned opts);
unsigned read_disguise_options(const fs::path& root);
void write_disguise_options(const fs::path& root, unsigned opts);
std::string server_token(const fs::path& root);
void disguise(const fs::path& root, const Tree& t, Manifest& m, unsigned opts);
void preview_disguise(const fs::path& root, const Tree& t, Manifest& m, unsigned opts);
void restore(const fs::path& root, const Tree& t, Manifest& m);

bool is_video_file(const Manifest& m, const std::string& rel);
// How many videos FFmpeg works on at the same time.
inline constexpr int SPRITE_JOBS = 2, MAX_SPRITE_JOBS = 2;
void generate_catalog(const fs::path& root, const Manifest& m, bool cleanUp, int jobs = SPRITE_JOBS);
void remove_sub_temp(const fs::path& thumbDir);
bool sub_track_name(std::string_view name, std::string& hash, std::string& code);
enum class SubSource { Fresh, Stale, Legacy, Unknown };
SubSource sub_source_state(const fs::path& thumbDir, const std::string& hash, const std::string& code);
std::string sub_track_lang(const std::string& data);

struct SubModel {
  std::string name, file;
  bool translates = false, supported = false, installed = false;
  // What a download of it takes.
  std::uint64_t bytes = 0;
};
struct SubStatus {
  os::HwInfo hw;
  std::string gpu, driver, gpuProblem;
  std::uint64_t vramMB = 0;
  std::int64_t vramFreeMB = -1;
  bool gpuOk = false, cpuOk = false;
  fs::path ffmpeg, whisper, model, englishModel;
  std::vector<SubModel> models;
};
struct SubOptions {
  std::string lang = "auto", translate, ollamaModel, model, fix, from, to, undo, redo, exportAs, regenerate, restoreRegen, expect;
  bool check = false, force = false, setup = false, yes = false, autoFallback = false, languages = false, refilter = false, dryRun = false,
       outdated = false, recover = false;
  bool operator==(const SubOptions&) const = default;
};
struct SubVideoName {
  std::string hash, name;
};
inline constexpr long long FIX_MAX_MS = 30000;
bool parse_clock(std::string_view s, long long& ms);
std::string fix_range_problem(std::string_view from, std::string_view to);
void move_fix_start(long long& fromMs, long long& toMs, long long earlierMs);
struct FixPaste {
  std::string problem, hash, ignored;
  long long fromMs = -1, toMs = -1;
};
FixPaste parse_fix_paste(std::string_view text);
std::vector<SubVideoName> sub_fixable_videos(const fs::path& root, const std::atomic<bool>* stop = nullptr);
struct SubCues {
  enum State { Unread, Failed, NoSpeech, Ready } state = Unread;
  std::string problem, lang, pin, pinProblem;
  std::vector<std::pair<long long, long long>> spans;
  std::size_t untimed = 0;
};
struct CueCrossing {
  std::size_t atStart = 0, atEnd = 0, cues = 0;
  bool hasSafe = false;
  long long safeFrom = 0, safeTo = 0;
};
SubCues sub_read_cues(const fs::path& root, const std::string& hash);
CueCrossing sub_cue_crossing(const SubCues& c, long long fromMs, long long toMs);
bool is_lang_code(std::string_view s);
bool is_whisper_lang(std::string_view code);
bool is_sha256(std::string_view s);
SubStatus sub_status(const fs::path& root);
bool is_sub_model(std::string_view name);
std::vector<std::string> sub_model_names();
std::string sub_recommended_model(const SubStatus& s);
std::string sub_translate_note(const std::string& model);
fs::path sub_run_model(const SubStatus& s, const std::string& model, const std::string& translate);
std::string sub_problem(const SubStatus& s, const std::string& model, const std::string& translate);
bool sub_setup_possible(const SubStatus& s, const std::string& model, const std::string& translate);
std::string sub_setup_summary(const SubStatus& s, const std::string& model);
struct SetupBytes {
  std::uint64_t whisper = 0, model = 0;
};
SetupBytes sub_setup_bytes(const SubStatus& s, const std::string& model);
std::string mb_text(std::uint64_t bytes);
std::string ollama_default_model(const SubStatus& s);
struct SubBackupInfo {
  std::string whisper, model, lang;
};
// Copies the tracks and the undo record of a video, checks the copies and returns the ID of the backup. Throws when it is not complete.
std::string sub_backup(const fs::path& root, const std::string& hash, const SubBackupInfo& info, const os::FileLock& lock);
int subtitles(const fs::path& root, const SubOptions& o);
int serve(const fs::path& root, int port);
void serve_stop();

inline constexpr const char* RELEASES_URL = "https://github.com/Adriansyah101/localreel/releases";
struct UpdateAsset {
  std::string name, url;
  std::uint64_t size = 0;
};
struct UpdateRelease {
  unsigned ver[3]{};
  std::string version;
  UpdateAsset bin, html, sums;
};
enum class UpdateCheck { Newer, Current, Offline, Limited, Failed };
UpdateCheck update_check(int maxSec, UpdateRelease& r, std::string& detail);
std::string update_problem(UpdateCheck c, const std::string& detail);
bool update_install(const fs::path& root, const UpdateRelease& r);
bool update_cleanup(const fs::path& root);
std::string update_skipped(const fs::path& root);
void update_skip(const fs::path& root, const std::string& version);

inline constexpr const char* WHISPER_RELEASES_URL = "https://github.com/ggml-org/whisper.cpp/releases";
struct WhisperVersion {
  unsigned ver[3]{};
  bool known = false, dev = false;
  std::string text = "Unknown", problem;
};
enum class WhisperCheck { Missing, Newer, Current, Ahead, DevBuild, LocalUnknown, BadTag, Offline, Limited, Failed, Deferred };
struct WhisperUpdate {
  WhisperCheck result = WhisperCheck::Missing;
  WhisperVersion local;
  std::string latest, detail, files, skipped, warning;
};
WhisperVersion whisper_version(const fs::path& cli);
std::string sub_whisper_files(const fs::path& cli);
WhisperUpdate whisper_check(const fs::path& root, bool automatic);
bool whisper_compared(WhisperCheck c);
std::string whisper_advice();
std::string whisper_report(const WhisperUpdate& u);
void whisper_skip(const fs::path& root, const std::string& version);

// The programs and files that LocalReel uses but does not contain.
enum { PART_WHISPER, PART_MODEL, PART_CUDA, PART_FFMPEG, PART_OLLAMA, N_PARTS };
struct PartInfo {
  const char* name;
  const char* page;
  // The repository that `releases/latest` is asked for, or null with the reason why there is no newest version to ask for.
  const char* repo;
  const char* noLatest;
};
extern const PartInfo PART_LIST[N_PARTS];
struct PartStatus {
  enum State { Missing, Incomplete, Found, NotNeeded } state = Missing;
  // `version` holds only the number, for comparing; it is empty when the program gives none.
  std::string version, text;
};
std::vector<PartStatus> part_status(const fs::path& root, const SubStatus& s);
struct LatestVersions {
  std::string version[N_PARTS], problem[N_PARTS];
  bool offline = false;
};
LatestVersions latest_versions();
// -1, 0 or 1 like a comparison, or nothing when one of the two is not a version number.
std::optional<int> compare_versions(std::string_view a, std::string_view b);
std::string version_number(std::string_view text);
std::string part_latest_text(int part, const PartStatus& have, const LatestVersions& l);
std::string parts_advice();
int list_parts(const fs::path& root, bool latest);

int run_command(const fs::path& root, const std::vector<std::string>& args);
int gui_main(const fs::path& root);

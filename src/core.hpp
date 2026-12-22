#pragma once
#include <cstdint>
#include <map>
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
inline constexpr const char* STEALTH_EXT = ".bin";
inline constexpr const char* ARTIST_DIR = "Artist-main";
inline constexpr const char* WHISPER_DIR = "whisper";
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
std::string sha256_file_hex(const fs::path& p);
std::string read_file(const fs::path& p);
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
  bool migrated = false;
  std::size_t missingFiles = 0, missingFolders = 0;
};

struct Tree {
  std::vector<std::string> files;
  std::vector<std::string> dirs;
  bool complete = true;
};

Tree collect_tree(const fs::path& root);
Manifest read_manifest(const fs::path& root);
void write_manifest(const fs::path& root, const Manifest& m);
bool sync_manifest(const Tree& t, Manifest& m);
std::string orig_rel(const Manifest& m, std::string_view rel, bool isDir);
std::string orig_folder_label(const fs::path& root, const Manifest& m, std::string_view rel);
bool parse_disguise(std::string_view list, unsigned& opts);
std::string disguise_list(unsigned opts);
unsigned read_disguise_options(const fs::path& root);
void write_disguise_options(const fs::path& root, unsigned opts);
std::string server_token(const fs::path& root);
void disguise(const fs::path& root, Manifest& m, unsigned opts);
void restore(const fs::path& root, Manifest& m);

bool is_video_file(const Manifest& m, const std::string& rel);
void generate_catalog(const fs::path& root, const Manifest& m, bool cleanUp);
void remove_sub_temp(const fs::path& thumbDir);
bool sub_track_name(std::string_view name, std::string& hash, std::string& code);

struct SubModel {
  std::string name, file;
  bool translates = false, supported = false, installed = false;
};
struct SubStatus {
  os::HwInfo hw;
  std::string gpu, driver;
  std::uint64_t vramMB = 0;
  bool gpuOk = false, cpuOk = false;
  fs::path ffmpeg, whisper, model, englishModel;
  std::vector<SubModel> models;
};
struct SubOptions {
  std::string lang = "auto", translate, ollamaModel, model, fix, from, to;
  bool check = false, force = false, setup = false, yes = false;
};
struct SubVideoName {
  std::string hash, name;
};
inline constexpr long long FIX_MAX_MS = 30000;
bool parse_clock(std::string_view s, long long& ms);
std::string fix_range_problem(std::string_view from, std::string_view to);
std::vector<SubVideoName> sub_fixable_videos(const fs::path& root);
bool is_lang_code(std::string_view s);
bool is_whisper_lang(std::string_view code);
SubStatus sub_status(const fs::path& root);
bool is_sub_model(std::string_view name);
std::vector<std::string> sub_model_names();
std::string sub_recommended_model(const SubStatus& s);
fs::path sub_run_model(const SubStatus& s, const std::string& model, const std::string& translate);
std::string sub_problem(const SubStatus& s, const std::string& model, const std::string& translate);
bool sub_setup_possible(const SubStatus& s, const std::string& model, const std::string& translate);
std::string sub_setup_summary(const SubStatus& s, const std::string& model);
std::string ollama_default_model(const SubStatus& s);
int subtitles(const fs::path& root, const SubOptions& o);
int serve(const fs::path& root, int port);
void serve_stop();

#if defined(_WIN32) || (defined(__linux__) && defined(__x86_64__))
#define LOCALREEL_UPDATES 1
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
#ifndef _WIN32
int update_menu(const fs::path& root);
#endif
#endif

int run_command(const fs::path& root, const std::vector<std::string>& args);
#ifdef _WIN32
int gui_main(const fs::path& root);
#endif

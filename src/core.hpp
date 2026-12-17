#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "os.hpp"

inline constexpr const char* TEMPLATE_HTML = "localreel.html";
inline constexpr const char* OUTPUT_HTML = "localreel-active.html";
// video_list.xlsx wins when both exist; daftar_video.xlsx keeps catalogs made before the English name working.
inline constexpr const char* EXCEL_FILES[] = {"video_list.xlsx", "daftar_video.xlsx"};
inline constexpr const char* THUMB_DIR = ".thumbnails";
inline constexpr const char* STEALTH_EXT = ".bin";
inline constexpr const char* ARTIST_DIR = "Artist-main";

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
// opt = disguise options that cover this extension; images are disguised only inside Artist-main.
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
std::string read_file(const fs::path& p);
void write_atomic(const fs::path& p, const std::string& data);
void warn(const std::string& msg);

struct Json {
  enum Kind { Null, Bool, Num, Str, Arr, Obj } kind = Null;
  bool b = false;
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
};

struct Tree {
  std::vector<std::string> files;
  std::vector<std::string> dirs;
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

void generate_catalog(const fs::path& root, const Manifest& m);
int serve(const fs::path& root, int port);
void serve_stop();

int run_command(const fs::path& root, const std::vector<std::string>& args);
#ifdef _WIN32
int gui_main(const fs::path& root);
#endif

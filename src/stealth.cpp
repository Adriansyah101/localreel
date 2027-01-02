#include <algorithm>
#include <cstdio>
#include <random>
#include <set>
#include <stdexcept>

#include "core.hpp"

namespace {

std::string parent_rel(std::string_view rel) {
  std::size_t s = rel.find_last_of('/');
  return s == std::string_view::npos ? std::string() : std::string(rel.substr(0, s));
}

std::string base_rel(std::string_view rel) {
  std::size_t s = rel.find_last_of('/');
  return std::string(s == std::string_view::npos ? rel : rel.substr(s + 1));
}

std::string join_rel(const std::string& parent, const std::string& name) {
  return parent.empty() ? name : parent + "/" + name;
}

std::size_t depth(const std::string& rel) {
  return std::size_t(std::count(rel.begin(), rel.end(), '/'));
}

void sort_deepest_first(std::vector<std::string>& rels) {
  std::sort(rels.begin(), rels.end(), [](const std::string& a, const std::string& b) {
    return depth(a) != depth(b) ? depth(a) > depth(b) : a > b;
  });
}

template <class Swap>
std::string map_segments(std::string_view rel, Swap swap) {
  std::string out, prefix;
  std::size_t start = 0;
  for (;;) {
    std::size_t slash = rel.find('/', start);
    bool last = slash == std::string_view::npos;
    std::string seg(rel.substr(start, last ? std::string_view::npos : slash - start));
    prefix = join_rel(prefix, seg);
    const std::string* to = swap(prefix, last);
    out = join_rel(out, to ? *to : seg);
    if (last) return out;
    start = slash + 1;
  }
}

bool valid_name(const std::string& n) {
  return !n.empty() && n != "." && n != ".." && n.find_first_of("\\/:*?\"<>|") == std::string::npos;
}

bool valid_key(const std::string& k, bool isFile) {
  if (k.empty() || k.front() == '/' || k.back() == '/' || k.find("//") != std::string::npos) return false;
  std::string last = base_rel(k);
  if (!isFile) return is_hex16(last);
  std::size_t dot = last.find('.');
  if (dot != 16 || !is_hex16(last.substr(0, 16)) || dot + 1 >= last.size()) return false;
  for (std::size_t i = dot + 1; i < last.size(); i++) {
    char c = last[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
  }
  return true;
}

fs::path manifest_path(const fs::path& root) {
  return root / THUMB_DIR / "manifest.json";
}

fs::path options_path(const fs::path& root) {
  return root / THUMB_DIR / "options.json";
}

const std::pair<const char*, unsigned> OPTION_NAMES[] = {{"webm", D_WEBM},   {"mp4", D_MP4},         {"other-video", D_OTHER_VIDEO},
                                                         {"audio", D_AUDIO}, {"folders", D_FOLDERS}, {"artist", D_ARTIST}};

void put_files(Manifest& m, const Json& obj) {
  for (const auto& [key, e] : obj.o) {
    FileEntry fe{e.str("origName"), e.str("origExt"), e.str("origFolder"), e.str("origRelPath"), e.str("mime"), e.str("thumbHash")};
    if (e.kind != Json::Obj || !valid_key(key, true) || !valid_name(fe.origName) || fe.origRelPath.empty() ||
        !is_hex16(fe.thumbHash))
      throw std::runtime_error("manifest.json has an invalid files entry: " + key);
    if (fe.origExt.empty()) fe.origExt = ext_lower(fe.origName);
    if (fe.mime.compare(0, 6, "image/") == 0 && in_artist_tree(fe.origRelPath)) {
      m.artistFiles[key] = ArtistEntry{fe.origName, fe.origExt, fe.origRelPath, fe.mime};
      m.changed = true;
      continue;
    }
    m.files[key] = std::move(fe);
  }
}

void put_artist_files(Manifest& m, const Json& obj) {
  for (const auto& [key, e] : obj.o) {
    ArtistEntry ae{e.str("origName"), e.str("origExt"), e.str("origRelPath"), e.str("mime")};
    if (e.kind != Json::Obj || !valid_key(key, true) || !valid_name(ae.origName) || ae.origRelPath.empty())
      throw std::runtime_error("manifest.json has an invalid artistFiles entry: " + key);
    if (ae.origExt.empty()) ae.origExt = ext_lower(ae.origName);
    m.artistFiles[key] = std::move(ae);
  }
}

bool contains(const std::vector<std::string>& sorted, const std::string& rel) {
  return std::binary_search(sorted.begin(), sorted.end(), rel);
}

template <class Entry>
bool rekey(std::map<std::string, Entry>& entries, const std::vector<std::string>& rels, std::size_t& missing) {
  std::multimap<std::string, std::string> unclaimed;
  for (const auto& rel : rels)
    if (!entries.count(rel)) unclaimed.emplace(base_rel(rel), rel);
  std::map<std::string, Entry> out;
  bool changed = false;
  for (auto& [key, e] : entries) {
    std::string to = key;
    if (!contains(rels, key)) {
      auto it = unclaimed.find(base_rel(key));
      if (it == unclaimed.end()) {
        missing++;
      } else {
        to = it->second;
        unclaimed.erase(it);
        changed = true;
      }
    }
    out.emplace(std::move(to), std::move(e));
  }
  entries = std::move(out);
  return changed;
}

void warn_missing(const Manifest& m) {
  if (m.missingFiles + m.missingFolders > 0)
    warn(std::to_string(m.missingFiles) + " disguised files and " + std::to_string(m.missingFolders) +
         " folders in manifest.json were not found; their original names are kept.");
}

struct Note {
  std::string name, rel, mime;
};

// A note comes with the file, so it can be from anybody: it counts only when it explains the disguised name it is on.
bool note_valid(const Note& n, const std::string& disguised, bool isFile) {
  if (base_rel(n.rel) != n.name || u8s(u8p(n.rel)) != n.rel) return false;
  for (std::size_t start = 0;;) {
    std::size_t slash = n.rel.find('/', start);
    std::string seg = n.rel.substr(start, slash == std::string::npos ? slash : slash - start);
    if (!valid_name(seg) || seg.back() == '.' || seg.back() == ' ') return false;
    if (std::any_of(seg.begin(), seg.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; })) return false;
    if (slash == std::string::npos) break;
    start = slash + 1;
  }
  if (!isFile) return disguised == sha256_hex16("dir:" + n.rel);
  const MediaType* mt = media_type(ext_lower(n.name));
  return mt && n.mime == mt->mime && (mt->opt != D_ARTIST || in_artist_tree(n.rel)) && disguised == sha256_hex16(n.rel) + STEALTH_EXT;
}

bool read_valid_note(const fs::path& root, const std::string& rel, bool isFile, Note& n) {
  Json j;
  if (!json_parse(os::read_note(root / u8p(rel)), j)) return false;
  n = {j.str("origName"), j.str("origRelPath"), j.str("mime")};
  return note_valid(n, base_rel(rel), isFile);
}

// A hard disk needs about 30 ms for a new note, so this is a line every 8 seconds there.
constexpr std::size_t NOTES_PER_LINE = 250;

// Puts the notes on files and folders. Failures are counted, because one warning per run is enough.
struct NoteWriter {
  fs::path root;
  bool supported = os::notes_supported(root);
  std::size_t wanted = 0, failed = 0, total = 0, done = 0, written = 0;
  std::string firstProblem;

  // Starts the count for `n` files and folders. Nothing is printed while every note is there already.
  void expect(std::size_t n) {
    total = n;
    done = written = 0;
  }
  void before_write() {
    if (written || total < NOTES_PER_LINE) return;
    std::printf("[INFO] Saving the original names with %zu files and folders. This is done once and can take minutes on a hard disk.\n", total);
    std::fflush(stdout);
  }
  void after_write() {
    if (++written % NOTES_PER_LINE) return;
    std::printf("[PROGRESS] Original names saved: %zu of %zu (%zu%%)\n", done, total, done * 100 / total);
    std::fflush(stdout);
  }

  void put(const std::string& rel, const std::string& disguised, const Note& n, bool isFile) {
    done++;
    if (!note_valid(n, disguised, isFile)) return;
    wanted++;
    if (!supported) return;
    std::string text = "{\"origName\":";
    json_str(text, n.name);
    text += ",\"origRelPath\":";
    json_str(text, n.rel);
    if (isFile) {
      text += ",\"mime\":";
      json_str(text, n.mime);
    }
    text += "}";
    fs::path p = root / u8p(rel);
    // The name says what its note must be, so a note of this size is the right one. Reading it instead would make the virus
    // scanner check every file whose note is new.
    if (os::note_size(p) == text.size()) return;
    before_write();
    std::error_code ec = os::write_note(p, text);
    after_write();
    if (!ec) return;
    if (!failed++) firstProblem = rel + ": " + ec.message();
  }

  void report() const {
    if (wanted && !supported)
      warn("This drive cannot keep a second copy of the original names with the files (only NTFS can). They are only in .thumbnails/manifest.json.");
    else if (failed)
      warn("The second copy of the original name could not be saved with " + std::to_string(failed) +
           " files or folders; those names are only in .thumbnails/manifest.json. First: " + firstProblem);
  }
};

bool os_folder(const std::string& rel) {
  std::string top = rel.substr(0, rel.find('/'));
  return ieq(top, "System Volume Information") || ieq(top, "$RECYCLE.BIN") || top == "lost+found";
}

}

Tree collect_tree(const fs::path& root, const std::atomic<bool>* stop) {
  Tree t;
  std::error_code ec;
  fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
  for (; !ec && it != end; it.increment(ec)) {
    if (stop && *stop) {
      t.complete = false;
      return t;
    }
    const fs::directory_entry& e = *it;
    std::string name = u8s(e.path().filename());
    std::string rel = u8s(e.path().lexically_relative(root));
    std::error_code ec2;
    if (e.is_directory(ec2)) {
      if (name.front() == '.' || (it.depth() == 0 && ieq(name, "src")) || e.is_symlink(ec2)) {
        it.disable_recursion_pending();
        continue;
      }
      t.dirs.push_back(rel);
      if (e.symlink_status(ec2).type() != fs::file_type::directory) continue;
      std::error_code denied;
      fs::directory_iterator probe(e.path(), denied);
      if (denied && !os_folder(rel)) {
        warn("Folder not readable: " + rel + " (" + denied.message() + ")");
        t.complete = false;
      }
    } else if (e.is_regular_file(ec2)) {
      t.files.push_back(rel);
    }
  }
  if (ec) {
    warn("Folder scan stopped early: " + ec.message());
    t.complete = false;
  }
  std::sort(t.files.begin(), t.files.end());
  std::sort(t.dirs.begin(), t.dirs.end());
  return t;
}

Manifest read_manifest(const fs::path& root) {
  Manifest m;
  fs::path p = manifest_path(root);
  std::error_code ec;
  if (!fs::exists(p, ec)) return m;
  Json j;
  if (!json_parse(read_file(p), j) || j.kind != Json::Obj) throw std::runtime_error("manifest.json is not a JSON object");
  const Json* folders = j.get("folders");
  const Json* files = j.get("files");
  const Json* artistFiles = j.get("artistFiles");
  auto isObj = [](const Json* v) { return v && v->kind == Json::Obj; };
  if (isObj(folders) || isObj(files) || isObj(artistFiles)) {
    if (isObj(folders)) {
      for (const auto& [key, e] : folders->o) {
        FolderEntry fe{e.str("origName"), e.str("origRelPath")};
        if (e.kind != Json::Obj || !valid_key(key, false) || !valid_name(fe.origName) || fe.origRelPath.empty())
          throw std::runtime_error("manifest.json has an invalid folders entry: " + key);
        m.folders[key] = std::move(fe);
      }
    }
    if (isObj(files)) put_files(m, *files);
    if (isObj(artistFiles)) put_artist_files(m, *artistFiles);
  } else if (!j.o.empty()) {
    put_files(m, j);
    m.changed = true;
    std::printf("[INFO] Old-format manifest.json (%zu files) migrated to the folders/files format.\n", m.files.size());
  }
  return m;
}

void write_manifest(const fs::path& root, const Manifest& m) {
  fs::path p = manifest_path(root);
  std::error_code ec;
  if (fs::exists(p, ec)) {
    fs::path bak = p;
    bak += ".bak";
    write_atomic(bak, read_file(p));
  }
  if (m.folders.empty() && m.files.empty() && m.artistFiles.empty()) {
    fs::remove(p, ec);
    return;
  }
  using Fields = std::vector<std::pair<const char*, const std::string*>>;
  std::string o = "{";
  auto section = [&o](const char* name, const auto& entries, auto fields, bool last) {
    o += "\n  \"";
    o += name;
    o += "\": {";
    const char* sep = "\n    ";
    for (const auto& [k, e] : entries) {
      o += sep;
      sep = ",\n    ";
      json_str(o, k);
      o += ": {";
      const char* fsep = "\n      \"";
      for (const auto& [fk, fv] : fields(e)) {
        o += fsep;
        fsep = ",\n      \"";
        o += fk;
        o += "\": ";
        json_str(o, *fv);
      }
      o += "\n    }";
    }
    o += entries.empty() ? "}" : "\n  }";
    o += last ? "\n}\n" : ",";
  };
  section("folders", m.folders, [](const FolderEntry& e) {
    return Fields{{"origName", &e.origName}, {"origRelPath", &e.origRelPath}};
  }, false);
  section("files", m.files, [](const FileEntry& e) {
    return Fields{{"origName", &e.origName}, {"origExt", &e.origExt}, {"origFolder", &e.origFolder},
                  {"origRelPath", &e.origRelPath}, {"mime", &e.mime}, {"thumbHash", &e.thumbHash}};
  }, false);
  section("artistFiles", m.artistFiles, [](const ArtistEntry& e) {
    return Fields{{"origName", &e.origName}, {"origExt", &e.origExt}, {"origRelPath", &e.origRelPath}, {"mime", &e.mime}};
  }, true);
  fs::create_directories(p.parent_path());
  write_atomic(p, o);
}

bool sync_manifest(const Tree& t, Manifest& m) {
  m.missingFiles = m.missingFolders = 0;
  bool a = rekey(m.folders, t.dirs, m.missingFolders);
  bool b = rekey(m.files, t.files, m.missingFiles);
  bool c = rekey(m.artistFiles, t.files, m.missingFiles);
  return a || b || c;
}

namespace {

// Adds disguised files and folders that manifest.json does not know from the notes they carry. Returns the files whose name stays unknown.
std::vector<std::string> recover_names(const fs::path& root, const Tree& t, Manifest& m) {
  std::vector<std::string> unknown;
  std::size_t files = 0, folders = 0;
  for (const auto& rel : t.files) {
    std::string name = base_rel(rel), hash = name.substr(0, 16);
    if (!is_hex16(hash) || name.substr(16) != STEALTH_EXT || m.files.count(rel) || m.artistFiles.count(rel)) continue;
    Note n;
    if (!read_valid_note(root, rel, true, n)) {
      unknown.push_back(rel);
      continue;
    }
    std::string ext = ext_lower(n.name), folder = base_rel(parent_rel(n.rel));
    if (media_type(ext)->opt == D_ARTIST) m.artistFiles[rel] = ArtistEntry{n.name, ext, n.rel, n.mime};
    else m.files[rel] = FileEntry{n.name, ext, folder.empty() ? u8s(root.filename()) : folder, n.rel, n.mime, hash};
    files++;
  }

  std::map<std::string, Note> lost;
  for (const auto& d : t.dirs)
    if (is_hex16(base_rel(d)) && !m.folders.count(d)) lost[d];
  if (!lost.empty()) {
    // A folder can lose its note when it is copied. The original path of a file below it still tells its name.
    auto learn = [&](const auto& entries) {
      for (const auto& [key, e] : entries) {
        std::string d = parent_rel(key), orig = parent_rel(e.origRelPath);
        for (; !d.empty() && !orig.empty(); d = parent_rel(d), orig = parent_rel(orig)) {
          auto it = lost.find(d);
          Note n{base_rel(orig), orig, {}};
          if (it != lost.end() && it->second.name.empty() && note_valid(n, base_rel(d), false)) it->second = n;
        }
      }
    };
    learn(m.files);
    learn(m.artistFiles);
  }
  for (const auto& [d, guess] : lost) {
    Note n;
    if (!read_valid_note(root, d, false, n)) n = guess;
    if (n.name.empty()) continue;
    m.folders[d] = FolderEntry{n.name, n.rel};
    folders++;
  }
  if (files || folders) {
    m.changed = true;
    std::printf("[INFO] Original names that were not in manifest.json were read from the files: %zu files and %zu folders.\n", files, folders);
  }
  return unknown;
}

// The old page is the last place where these names can still be read, so it is not replaced without a copy.
void keep_old_page(const fs::path& root, const std::vector<std::string>& unknown) {
  constexpr const char* PREFIX = "localreel-active-";
  std::error_code ec;
  if (!fs::exists(root / OUTPUT_HTML, ec)) return;
  std::set<std::string> names;
  for (const std::string& rel : unknown) names.insert(rel.substr(rel.find_last_of('/') + 1));
  std::string page = read_bytes(root / OUTPUT_HTML);
  bool shown = false;
  for (std::size_t at = page.find(STEALTH_EXT); !shown && at != std::string::npos; at = page.find(STEALTH_EXT, at + 1))
    shown = at >= 16 && names.count(page.substr(at - 16, 20));
  // Without this every later scan would leave another copy that says nothing about these files.
  if (!shown)
    for (const auto& e : fs::directory_iterator(root))
      if (u8s(e.path().filename()).starts_with(PREFIX)) return;
  std::string time = os::local_time();
  std::erase_if(time, [](char c) { return c == '-' || c == ':'; });
  std::replace(time.begin(), time.end(), ' ', '-');
  std::string copy = PREFIX + time + ".html";
  write_atomic(root / copy, page);
  std::printf("[INFO] The previous catalog page was saved as %s.\n", copy.c_str());
}

void explain_unknown(const fs::path& root, const std::vector<std::string>& unknown, const char* command) {
  std::error_code ec;
  std::printf("[ERROR] %s%zu disguised files (<hash>.bin) are here, but .thumbnails/manifest.json, which holds their original names, is %s.\n"
              "Nothing was changed.\n\n"
              "What you can do:\n"
              "- Put back the .thumbnails folder of this collection from a backup or the Recycle Bin, then start %s again.\n",
              UNKNOWN_NAMES, unknown.size(), fs::exists(root / THUMB_DIR / "manifest.json", ec) ? "empty" : "missing", command);
  if (fs::exists(root / THUMB_DIR / "manifest.json.bak", ec))
    std::printf("- Or copy .thumbnails/manifest.json.bak to .thumbnails/manifest.json. It is the previous version of that file.\n");
  if (fs::exists(root / OUTPUT_HTML, ec))
    std::printf("- Keep %s. It is the last catalog and still shows the original names of its videos.\n", OUTPUT_HTML);
  std::printf("- If LocalReel did not make these files, rename them or move them out of this folder.\n\nFirst file: %s\n", unknown.front().c_str());
}

}

// Every command that writes a new catalog page asks this first. False means that it has to stop, and why has been printed.
bool check_names(const fs::path& root, const Tree& t, Manifest& m, const char* command, bool readOnly) {
  std::vector<std::string> unknown = recover_names(root, t, m);
  if (unknown.empty()) return true;
  if (m.files.empty() && m.artistFiles.empty() && m.folders.empty()) {
    explain_unknown(root, unknown, command);
    return false;
  }
  if (!readOnly) keep_old_page(root, unknown);
  warn(UNKNOWN_NAMES + std::to_string(unknown.size()) + " disguised files are not in .thumbnails/manifest.json. They stay as they are and are not in "
       "the catalog. First file: " + unknown.front());
  return true;
}
std::string orig_rel(const Manifest& m, std::string_view rel, bool isDir) {
  return map_segments(rel, [&](const std::string& prefix, bool last) -> const std::string* {
    if (last && !isDir) return nullptr;
    auto it = m.folders.find(prefix);
    return it != m.folders.end() ? &it->second.origName : nullptr;
  });
}

std::string orig_folder_label(const fs::path& root, const Manifest& m, std::string_view rel) {
  std::string parent = parent_rel(rel);
  if (parent.empty()) return u8s(root.filename());
  return base_rel(orig_rel(m, parent, true));
}

bool parse_disguise(std::string_view list, unsigned& opts) {
  opts = 0;
  if (list == "none") return true;
  std::size_t start = 0;
  for (;;) {
    std::size_t comma = list.find(',', start);
    std::string_view name = list.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
    unsigned bit = 0;
    for (const auto& [n, b] : OPTION_NAMES)
      if (name == n) bit = b;
    if (!bit) return false;
    opts |= bit;
    if (comma == std::string_view::npos) return true;
    start = comma + 1;
  }
}

std::string disguise_list(unsigned opts) {
  std::string out;
  for (const auto& [n, b] : OPTION_NAMES)
    if (opts & b) out += (out.empty() ? "" : ",") + std::string(n);
  return out.empty() ? "none" : out;
}

unsigned read_disguise_options(const fs::path& root) {
  fs::path p = options_path(root);
  std::error_code ec;
  if (!fs::exists(p, ec)) return D_DEFAULT;
  Json j;
  unsigned opts = 0;
  if (json_parse(read_file(p), j) && j.kind == Json::Obj && parse_disguise(j.str("disguise"), opts)) return opts;
  warn("options.json is invalid, using default disguise options: " + disguise_list(D_DEFAULT));
  return D_DEFAULT;
}

namespace {

constexpr size_t TOKEN_LEN = 4;

bool is_token(const std::string& s) {
  return s.size() == TOKEN_LEN && std::all_of(s.begin(), s.end(), [](char c) { return c >= 'a' && c <= 'z'; });
}

std::string read_server_token(const fs::path& root) {
  fs::path p = options_path(root);
  std::error_code ec;
  if (!fs::exists(p, ec)) return {};
  Json j;
  std::string t = json_parse(read_file(p), j) && j.kind == Json::Obj ? j.str("token") : std::string();
  return is_token(t) ? t : std::string();
}

void write_options(const fs::path& root, unsigned opts, const std::string& token) {
  std::string o = "{\n  \"disguise\": ";
  json_str(o, disguise_list(opts));
  if (!token.empty()) {
    o += ",\n  \"token\": ";
    json_str(o, token);
  }
  o += "\n}\n";
  fs::path p = options_path(root);
  fs::create_directories(p.parent_path());
  write_atomic(p, o);
}

}

void write_disguise_options(const fs::path& root, unsigned opts) {
  write_options(root, opts, read_server_token(root));
}

std::string server_token(const fs::path& root) {
  std::string t = read_server_token(root);
  if (!t.empty()) return t;
  std::random_device rd;
  std::uniform_int_distribution<int> letter(0, 25);
  for (size_t i = 0; i < TOKEN_LEN; i++) t += static_cast<char>('a' + letter(rd));
  write_options(root, read_disguise_options(root), t);
  return t;
}

namespace {

struct Rename {
  std::string from, to;
  bool image;
  Note note;
};

// In the order in which they are done: files first, then folders, the deepest ones first. Every path is the one at that moment.
struct RenamePlan {
  std::vector<Rename> files, folders;
};

// The one place that decides what a scan renames. It reads the folder and changes only m, which then describes the result.
RenamePlan plan_disguise(const fs::path& root, const Tree& t, Manifest& m, unsigned opts) {
  RenamePlan plan;
  std::set<std::string> mediaDirs;
  for (const auto& rel : t.files) {
    bool registered = m.files.count(rel) || m.artistFiles.count(rel);
    std::string origRel = registered ? std::string() : orig_rel(m, rel, false);
    const MediaType* mt = registered ? nullptr : media_type(ext_lower(rel));
    bool image = mt && mt->opt == D_ARTIST;
    bool want = mt && (opts & mt->opt) && (!image || in_artist_tree(origRel));
    if (registered || want)
      for (std::string p = parent_rel(rel); !p.empty(); p = parent_rel(p)) mediaDirs.insert(p);
    if (!want) continue;
    std::string name = base_rel(rel);
    std::string hash = sha256_hex16(origRel);
    std::string dest = join_rel(parent_rel(rel), hash + STEALTH_EXT);
    std::error_code ec;
    if (fs::exists(root / u8p(dest), ec)) {
      warn("Disguise skipped, " + dest + " already exists for " + origRel);
      continue;
    }
    if (image) m.artistFiles[dest] = ArtistEntry{name, ext_lower(name), origRel, mt->mime};
    else m.files[dest] = FileEntry{name, ext_lower(name), orig_folder_label(root, m, rel), origRel, mt->mime, hash};
    plan.files.push_back({rel, dest, image, {name, origRel, mt->mime}});
  }
  std::vector<std::string> legacy;
  for (const auto& kv : m.artistFiles)
    if (ext_lower(kv.first) != STEALTH_EXT && contains(t.files, kv.first)) legacy.push_back(kv.first);
  for (const auto& key : legacy) {
    std::string dest = key.substr(0, key.find_last_of('.')) + STEALTH_EXT;
    std::error_code ec;
    if (fs::exists(root / u8p(dest), ec)) {
      warn("Disguise skipped, " + dest + " already exists for " + m.artistFiles[key].origRelPath);
      continue;
    }
    auto node = m.artistFiles.extract(key);
    node.key() = dest;
    m.artistFiles.insert(std::move(node));
    const ArtistEntry& e = m.artistFiles[dest];
    plan.files.push_back({key, dest, true, {e.origName, e.origRelPath, e.mime}});
  }

  std::map<std::string, std::string> renamed, origDirs;
  std::map<std::string, FolderEntry> newFolders;
  for (const auto& d : t.dirs) {
    // A folder that looks disguised without a known name stays as it is, so that an older manifest.json still fits it.
    if (m.folders.count(d) || is_hex16(base_rel(d)) || ieq(d.substr(0, d.find('/')), "_backup_asli")) continue;
    std::string origD = orig_rel(m, d, true);
    bool want = in_artist_tree(origD) ? (opts & D_ARTIST) != 0 : (opts & D_FOLDERS) && mediaDirs.count(d);
    if (!want) continue;
    std::string hex = sha256_hex16("dir:" + origD);
    std::error_code ec;
    if (fs::exists(root / u8p(join_rel(parent_rel(d), hex)), ec)) {
      warn("Folder disguise skipped, " + join_rel(parent_rel(d), hex) + " already exists for " + origD);
      continue;
    }
    renamed[d] = hex;
    origDirs[d] = origD;
    newFolders[d] = FolderEntry{base_rel(d), origD};
  }

  auto remap = [&](const std::string& rel) {
    return map_segments(rel, [&](const std::string& prefix, bool) -> const std::string* {
      auto it = renamed.find(prefix);
      return it != renamed.end() ? &it->second : nullptr;
    });
  };
  if (!renamed.empty()) {
    std::map<std::string, FolderEntry> folders;
    std::map<std::string, FileEntry> files;
    std::map<std::string, ArtistEntry> artistFiles;
    for (auto& [k, e] : m.folders) folders[remap(k)] = std::move(e);
    for (auto& [k, e] : newFolders) folders[remap(k)] = std::move(e);
    for (auto& [k, e] : m.files) files[remap(k)] = std::move(e);
    for (auto& [k, e] : m.artistFiles) artistFiles[remap(k)] = std::move(e);
    m.folders = std::move(folders);
    m.files = std::move(files);
    m.artistFiles = std::move(artistFiles);
  }
  std::vector<std::string> dirs;
  for (const auto& kv : renamed) dirs.push_back(kv.first);
  sort_deepest_first(dirs);
  for (const auto& d : dirs) {
    const std::string& orig = origDirs[d];
    plan.folders.push_back({d, join_rel(parent_rel(d), renamed[d]), false, {base_rel(orig), orig, {}}});
  }
  return plan;
}

bool can_disguise(const Tree& t, const Manifest& m) {
  if (!t.complete) {
    warn("Disguising skipped and manifest.json left unchanged, because the folder scan is incomplete.");
    return false;
  }
  warn_missing(m);
  return true;
}

}

void preview_disguise(const fs::path& root, const Tree& t, Manifest& m, unsigned opts) {
  RenamePlan plan;
  if (can_disguise(t, m)) plan = plan_disguise(root, t, m, opts);
  for (const Rename& p : plan.files) std::printf("%s -> %s\n", p.from.c_str(), p.to.c_str());
  for (const Rename& p : plan.folders) std::printf("%s/ -> %s/\n", p.from.c_str(), p.to.c_str());
  std::size_t images = std::size_t(std::count_if(plan.files.begin(), plan.files.end(), [](const Rename& p) { return p.image; }));
  std::printf("[DONE] Dry run: a scan would rename %zu media files, %zu %s images and %zu folders. Nothing was changed.\n",
              plan.files.size() - images, images, ARTIST_DIR, plan.folders.size());
}

void disguise(const fs::path& root, const Tree& t, Manifest& m, unsigned opts) {
  if (!can_disguise(t, m)) return;
  // Also for what an older version disguised, and for a note that was lost when the collection was copied.
  NoteWriter notes{root};
  notes.expect(m.files.size() - m.missingFiles + m.artistFiles.size() + m.folders.size() - m.missingFolders);
  for (const auto& [key, e] : m.files)
    if (contains(t.files, key)) notes.put(key, base_rel(key), {e.origName, e.origRelPath, e.mime}, true);
  for (const auto& [key, e] : m.artistFiles)
    if (contains(t.files, key)) notes.put(key, base_rel(key), {e.origName, e.origRelPath, e.mime}, true);
  for (const auto& [key, e] : m.folders)
    if (contains(t.dirs, key)) notes.put(key, base_rel(key), {e.origName, e.origRelPath, {}}, false);
  RenamePlan plan = plan_disguise(root, t, m, opts);
  bool idle = plan.files.empty() && plan.folders.empty();
  if (!idle || m.changed) write_manifest(root, m);
  if (idle) {
    notes.report();
    return;
  }
  std::size_t okFiles = 0, okImages = 0, okDirs = 0;
  // For all files together, so that many of them do not add up.
  int wait = FILE_WAIT_MS;
  notes.expect(plan.files.size() + plan.folders.size());
  for (const Rename& p : plan.files) {
    notes.put(p.from, base_rel(p.to), p.note, true);
    std::error_code ec = os::move_file(root / u8p(p.from), root / u8p(p.to), false, wait);
    if (!ec) {
      (p.image ? okImages : okFiles)++;
      continue;
    }
    os::remove_note(root / u8p(p.from));
    warn("Disguise failed for " + p.from + ": " + ec.message());
  }
  for (const Rename& p : plan.folders) {
    notes.put(p.from, base_rel(p.to), p.note, false);
    std::error_code ec = os::move_file(root / u8p(p.from), root / u8p(p.to), false, wait);
    if (!ec) {
      okDirs++;
      continue;
    }
    os::remove_note(root / u8p(p.from));
    warn("Folder disguise failed for " + p.from + ": " + ec.message());
  }
  notes.report();
  Tree after = collect_tree(root);
  if (after.complete && sync_manifest(after, m)) write_manifest(root, m);
  std::printf("[INFO] Disguised: %zu media files and %zu %s images as <hash>%s, %zu folders as <hash>.\n", okFiles,
              okImages, ARTIST_DIR, STEALTH_EXT, okDirs);
}

void restore(const fs::path& root, const Tree& t, Manifest& m) {
  bool changed = m.changed;
  if (!t.complete) {
    warn("Restore skipped and manifest.json left unchanged, because the folder scan is incomplete.");
    return;
  }
  warn_missing(m);
  std::size_t okFiles = 0, okDirs = 0;
  int wait = FILE_WAIT_MS;
  auto restore_one = [&](const std::string& key, const std::string& origName) {
    fs::path src = root / u8p(key);
    fs::path dst = src.parent_path() / u8p(origName);
    std::error_code ec;
    if (!fs::exists(src, ec)) return false;
    if (fs::exists(dst, ec)) {
      warn("Restore skipped, target name already exists: " + join_rel(parent_rel(key), origName));
      return false;
    }
    ec = os::move_file(src, dst, false, wait);
    if (ec) {
      warn("Restore failed for " + key + ": " + ec.message());
      return false;
    }
    os::remove_note(dst);
    return true;
  };

  auto restore_files = [&](auto& entries) {
    std::vector<std::string> keys;
    for (const auto& kv : entries) keys.push_back(kv.first);
    for (const auto& k : keys) {
      if (!restore_one(k, entries[k].origName)) continue;
      entries.erase(k);
      okFiles++;
    }
  };
  restore_files(m.files);
  restore_files(m.artistFiles);
  std::vector<std::string> keys;
  for (const auto& kv : m.folders) keys.push_back(kv.first);
  sort_deepest_first(keys);
  for (const auto& k : keys) {
    if (!restore_one(k, m.folders[k].origName)) continue;
    m.folders.erase(k);
    okDirs++;
  }
  if (okFiles || okDirs) {
    Tree after = collect_tree(root);
    if (after.complete) sync_manifest(after, m);
    changed = true;
  }
  if (changed) write_manifest(root, m);
  std::printf("[INFO] Restore: %zu files and %zu folders back to original names; %zu files and %zu folders still disguised.\n",
              okFiles, okDirs, m.files.size() + m.artistFiles.size() - m.missingFiles, m.folders.size() - m.missingFolders);
}

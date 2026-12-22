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
      m.migrated = true;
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

bool os_folder(const std::string& rel) {
  std::string top = rel.substr(0, rel.find('/'));
  return ieq(top, "System Volume Information") || ieq(top, "$RECYCLE.BIN") || top == "lost+found";
}

}

Tree collect_tree(const fs::path& root) {
  Tree t;
  std::error_code ec;
  fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
  for (; !ec && it != end; it.increment(ec)) {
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
    m.migrated = true;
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

void disguise(const fs::path& root, Manifest& m, unsigned opts) {
  Tree t = collect_tree(root);
  bool changed = sync_manifest(t, m) || m.migrated;
  if (!t.complete) {
    warn("Disguising skipped and manifest.json left unchanged, because the folder scan is incomplete.");
    return;
  }
  warn_missing(m);
  struct Plan {
    std::string from, to;
    bool image;
  };
  std::vector<Plan> filePlans;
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
    filePlans.push_back({rel, dest, image});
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
    filePlans.push_back({key, dest, true});
  }

  std::map<std::string, std::string> renamed;
  std::map<std::string, FolderEntry> newFolders;
  for (const auto& d : t.dirs) {
    if (m.folders.count(d) || ieq(d.substr(0, d.find('/')), "_backup_asli")) continue;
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
  if (!filePlans.empty() || !renamed.empty()) changed = true;
  if (!changed) return;

  write_manifest(root, m);
  if (filePlans.empty() && renamed.empty()) return;

  std::size_t okFiles = 0, okImages = 0, okDirs = 0;
  for (const auto& p : filePlans) {
    std::error_code ec;
    fs::rename(root / u8p(p.from), root / u8p(p.to), ec);
    if (ec) warn("Disguise failed for " + p.from + ": " + ec.message());
    else (p.image ? okImages : okFiles)++;
  }
  std::vector<std::string> dirs;
  for (const auto& kv : renamed) dirs.push_back(kv.first);
  sort_deepest_first(dirs);
  for (const auto& d : dirs) {
    std::error_code ec;
    fs::rename(root / u8p(d), root / u8p(join_rel(parent_rel(d), renamed[d])), ec);
    if (ec) warn("Folder disguise failed for " + d + ": " + ec.message());
    else okDirs++;
  }
  Tree after = collect_tree(root);
  if (after.complete && sync_manifest(after, m)) write_manifest(root, m);
  std::printf("[INFO] Disguised: %zu media files and %zu %s images as <hash>%s, %zu folders as <hash>.\n", okFiles,
              okImages, ARTIST_DIR, STEALTH_EXT, okDirs);
}

void restore(const fs::path& root, Manifest& m) {
  Tree t = collect_tree(root);
  bool changed = sync_manifest(t, m) || m.migrated;
  if (!t.complete) {
    warn("Restore skipped and manifest.json left unchanged, because the folder scan is incomplete.");
    return;
  }
  warn_missing(m);
  std::size_t okFiles = 0, okDirs = 0;
  auto restore_one = [&](const std::string& key, const std::string& origName) {
    fs::path src = root / u8p(key);
    fs::path dst = src.parent_path() / u8p(origName);
    std::error_code ec;
    if (!fs::exists(src, ec)) return false;
    if (fs::exists(dst, ec)) {
      warn("Restore skipped, target name already exists: " + join_rel(parent_rel(key), origName));
      return false;
    }
    fs::rename(src, dst, ec);
    if (ec) {
      warn("Restore failed for " + key + ": " + ec.message());
      return false;
    }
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

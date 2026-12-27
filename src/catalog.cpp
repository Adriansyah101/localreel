#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>

#include "core.hpp"

namespace {

double round3(double v) {
  return std::round(v * 1000.0) / 1000.0;
}

std::uintmax_t file_size_or0(const fs::path& p) {
  std::error_code ec;
  std::uintmax_t n = fs::file_size(p, ec);
  return ec ? 0 : n;
}

bool webp_ok(const fs::path& p) {
  std::FILE* f = os::open_read(p);
  if (!f) return false;
  unsigned char h[12];
  bool ok = std::fread(h, 1, sizeof h, f) == sizeof h && std::memcmp(h, "RIFF", 4) == 0 && std::memcmp(h + 8, "WEBP", 4) == 0;
  std::fclose(f);
  return ok;
}

struct IndexEntry {
  double d = 0;
  int v = 1;
  std::vector<double> t;
};

std::map<std::string, IndexEntry> read_index(const fs::path& p) {
  std::map<std::string, IndexEntry> idx;
  std::error_code ec;
  if (!fs::exists(p, ec)) return idx;
  Json j;
  if (!json_parse(read_file(p), j) || j.kind != Json::Obj) {
    warn("index.json is unreadable, sprites will be rebuilt.");
    return idx;
  }
  for (const auto& [k, e] : j.o) {
    IndexEntry ie;
    if (const Json* d = e.get("d"); d && d->kind == Json::Num) ie.d = d->n;
    if (const Json* v = e.get("v"); v && v->kind == Json::Num) ie.v = int(v->n);
    if (const Json* t = e.get("t"); t && t->kind == Json::Arr)
      for (const auto& x : t->a)
        if (x.kind == Json::Num) ie.t.push_back(x.n);
    idx[k] = std::move(ie);
  }
  return idx;
}

void write_index(const fs::path& p, const std::map<std::string, IndexEntry>& idx) {
  std::string o = "{";
  bool first = true;
  for (const auto& [k, e] : idx) {
    if (!first) o += ',';
    first = false;
    json_str(o, k);
    o += ":{\"d\":" + fmt_double(round3(e.d < 0 ? 0 : e.d)) + ",\"v\":" + std::to_string(e.v) + ",\"t\":[";
    bool ft = true;
    for (double t : e.t) {
      if (t < 0) continue;
      if (!ft) o += ',';
      ft = false;
      o += fmt_double(round3(t));
    }
    o += "]}";
  }
  o += "}";
  write_atomic(p, o);
}

struct Tools {
  fs::path ffmpeg, ffprobe;
};

double video_duration(const Tools& tl, const fs::path& video) {
  std::string raw = !tl.ffprobe.empty()
      ? os::run({u8s(tl.ffprobe), "-v", "error", "-show_entries", "format=duration", "-of",
                 "default=noprint_wrappers=1:nokey=1", u8s(video)}, os::Capture::Stdout).out
      : os::run({u8s(tl.ffmpeg), "-hide_banner", "-i", u8s(video)}, os::Capture::All).out;
  std::size_t p = raw.find("Duration: ");
  double sec = 0;
  if (p != std::string::npos) {
    std::string_view d = std::string_view(raw).substr(p + 10);
    std::size_t c1 = d.find(':'), c2 = c1 == std::string_view::npos ? c1 : d.find(':', c1 + 1);
    if (c2 == std::string_view::npos) return 0.0;
    std::size_t e = d.find_first_not_of("0123456789.", c2 + 1);
    double h, m, s;
    if (parse_double(d.substr(0, c1), h) && parse_double(d.substr(c1 + 1, c2 - c1 - 1), m) &&
        parse_double(d.substr(c2 + 1, e == std::string_view::npos ? e : e - c2 - 1), s))
      sec = h * 3600.0 + m * 60.0 + s;
    return sec;
  }
  return parse_double(raw, sec) ? sec : 0.0;
}

struct Key {
  double t, y;
};

std::vector<Key> keyframe_samples(const Tools& tl, const fs::path& video, const std::vector<double>& times) {
  std::vector<std::string> args{u8s(tl.ffmpeg), "-hide_banner", "-nostats"};
  std::string graph, labels;
  for (std::size_t i = 0; i < times.size(); i++) {
    std::string n = std::to_string(i);
    args.insert(args.end(), {"-threads", "1", "-skip_frame", "nokey", "-noaccurate_seek", "-ss", fmt_double(times[i]), "-i", u8s(video)});
    graph += "[" + n + ":v:0]trim=end_frame=1,scale=64:36,signalstats,metadata=print:key=lavfi.signalstats.YAVG[s" + n + "];";
    labels += "[s" + n + "]";
  }
  graph += labels + "concat=n=" + std::to_string(times.size()) + ":v=1:a=0";
  args.insert(args.end(), {"-copyts", "-filter_complex", graph, "-an", "-sn", "-dn", "-f", "null", "-"});
  std::string out = os::run(args, os::Capture::All).out;

  constexpr std::string_view YAVG = "lavfi.signalstats.YAVG=";
  std::map<double, double> byPts;
  std::map<std::string, std::string> pending;
  std::size_t pos = 0;
  while (pos < out.size()) {
    std::size_t eol = out.find('\n', pos);
    if (eol == std::string::npos) eol = out.size();
    std::string_view line(out.data() + pos, eol - pos);
    pos = eol + 1;
    std::size_t a = line.find("[Parsed_metadata_");
    std::size_t at = a == std::string_view::npos ? a : line.find(" @ ", a);
    std::size_t close = at == std::string_view::npos ? at : line.find("] ", at);
    if (close == std::string_view::npos) continue;
    std::string addr(line.substr(at + 3, close - at - 3));
    std::string_view rest = line.substr(close + 2);
    while (!rest.empty() && (rest.back() == '\r' || rest.back() == ' ')) rest.remove_suffix(1);
    if (rest.substr(0, 6) == "frame:") {
      std::size_t pt = rest.find("pts_time:");
      if (pt == std::string_view::npos) continue;
      std::string_view v = rest.substr(pt + 9);
      pending[addr] = std::string(v.substr(0, v.find_first_of(" \t")));
    } else if (rest.substr(0, YAVG.size()) == YAVG) {
      auto it = pending.find(addr);
      if (it == pending.end()) continue;
      double t, y;
      if (parse_double(it->second, t) && parse_double(rest.substr(YAVG.size()), y)) byPts[t] = y;
      pending.erase(it);
    }
  }
  std::vector<Key> keys;
  for (const auto& [t, y] : byPts) keys.push_back({t, y});
  return keys;
}

double select_segment_time(const std::vector<Key>& keys, double segStart, double segEnd) {
  double center = (segStart + segEnd) / 2.0;
  const Key* bright = nullptr;
  const Key* brightest = nullptr;
  for (const Key& k : keys) {
    if (k.t < segStart || k.t > segEnd) continue;
    if (k.y >= 34.0 && (!bright || std::fabs(k.t - center) < std::fabs(bright->t - center))) bright = &k;
    if (!brightest || k.y > brightest->y) brightest = &k;
  }
  if (bright) return bright->t;
  if (brightest) return brightest->t;
  return center;
}

bool sheet_ok(const fs::path& p) {
  return file_size_or0(p) > 100;
}

bool build_sprite(const Tools& tl, const fs::path& video, const fs::path& datPath, double durSec,
                  const std::string& hash, std::vector<double>& times) {
  double effDur = std::isfinite(durSec) && durSec > 1.0 ? durSec : 30.0;
  double safeMin = std::min(std::max(0.5, effDur * 0.05), std::max(0.5, effDur * 0.4));
  double safeMax = std::max(safeMin + 0.5, effDur * 0.95);
  double span = safeMax - safeMin;
  double segLen = span / 15.0;
  std::vector<std::pair<double, double>> segs{{safeMin + span * 0.15, safeMin + span * 0.85}};
  for (int slot = 1; slot <= 15; slot++) {
    double s = safeMin + (slot - 1) * segLen;
    segs.emplace_back(s, std::min(safeMax, s + segLen));
  }
  std::vector<double> sampleTimes;
  for (const auto& [a, b] : segs)
    for (int k : {1, 3, 5}) sampleTimes.push_back(a + (b - a) * k / 6.0);
  std::vector<Key> keys = keyframe_samples(tl, video, sampleTimes);
  double at16[16];
  for (int slot = 0; slot < 16; slot++) at16[slot] = select_segment_time(keys, segs[slot].first, segs[slot].second);

  const std::string fit = "scale=trunc(iw*sar):ih,setsar=1,scale=480:270:force_original_aspect_ratio=decrease,"
                          "pad=480:270:(ow-iw)/2:(oh-ih)/2:color=black,format=rgb24,setsar=1";
  const std::vector<std::string> webp{"-an", "-sn", "-dn", "-frames:v", "1", "-c:v", "libwebp", "-q:v", "75",
                                      "-compression_level", "6", "-f", "webp"};
  fs::path sheet = datPath;
  sheet += ".part";

  std::vector<std::string> args{u8s(tl.ffmpeg), "-hide_banner", "-loglevel", "error", "-y"};
  std::string graph, labels;
  for (int slot = 0; slot < 16; slot++) {
    std::string n = std::to_string(slot);
    args.insert(args.end(), {"-threads", "1", "-ss", fmt_double(at16[slot]), "-i", u8s(video)});
    graph += "[" + n + ":v:0]" + fit + ",trim=end_frame=1[c" + n + "];";
    labels += "[c" + n + "]";
  }
  graph += labels + "concat=n=16:v=1:a=0,tile=4x4";
  args.insert(args.end(), {"-filter_complex", graph});
  args.insert(args.end(), webp.begin(), webp.end());
  args.push_back(u8s(sheet));
  os::run(args, os::Capture::None);

  bool ok = sheet_ok(sheet);
  if (!ok) {
    double mid = std::round(effDur * 0.45 * 100.0) / 100.0;
    std::vector<std::string> fb{u8s(tl.ffmpeg), "-hide_banner", "-loglevel", "error", "-y", "-ss", fmt_double(mid),
                                "-i", u8s(video), "-vf", fit + ",trim=end_frame=1,loop=loop=15:size=1:start=0,tile=4x4"};
    fb.insert(fb.end(), webp.begin(), webp.end());
    fb.push_back(u8s(sheet));
    os::run(fb, os::Capture::None);
    ok = sheet_ok(sheet);
    if (ok) {
      std::fill(at16, at16 + 16, mid);
      std::printf("[INFO] %s: per-moment seek failed, sprite uses 1 frame at 45%% of the duration.\n", hash.c_str());
    }
  }
  if (!ok) {
    warn(hash + ": sprite not created (ffmpeg produced no frame); it will be retried on the next run.");
    return false;
  }
  fs::rename(sheet, datPath);
  times.assign(at16 + 1, at16 + 16);
  return true;
}

void remove_parts(const fs::path& thumbDir) {
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(thumbDir, ec)) {
    if (e.path().extension() == ".part") {
      std::error_code ec2;
      fs::remove(e.path(), ec2);
    }
  }
}

std::string dat_owner(const std::string& name) {
  if (name.size() < 20 || !is_hex16(name.substr(0, 16)) || name.compare(name.size() - 4, 4, ".dat") != 0) return {};
  std::string mid = name.substr(16, name.size() - 20);
  bool ok = mid.empty() || mid == "_p" || mid == "_p2" ||
            (mid.size() == 4 && mid[0] == '_' && mid[1] == 'r' && std::isdigit((unsigned char)mid[2]) && std::isdigit((unsigned char)mid[3]));
  return ok ? name.substr(0, 16) : std::string();
}

std::string track_owner(std::string name) {
  if (name.ends_with(".skip")) name.replace(name.size() - 5, 5, ".vtt");
  std::string hash, code;
  sub_track_name(name, hash, code);
  return hash;
}

std::vector<CatalogItem> load_catalog(const fs::path& root, std::string& excelFound) {
  std::error_code ec;
  const char* name = nullptr;
  for (const char* n : EXCEL_FILES) {
    if (fs::exists(root / n, ec)) {
      name = n;
      break;
    }
  }
  if (!name) {
    warn(std::string(EXCEL_FILES[0]) + " (or " + EXCEL_FILES[1] + ") not found. The catalog is empty.");
    return {};
  }
  fs::path xlsx = root / name;
  fs::path cachePath = root / THUMB_DIR / "catalog_cache.json";
  excelFound = name;
  std::string sig = std::string(name) + "|" + std::to_string(file_size_or0(xlsx)) + "|" +
                    std::to_string(os::mtime_ticks(xlsx)) + "|v4_sha256_16";
  std::vector<CatalogItem> items;
  if (fs::exists(cachePath, ec)) {
    Json j;
    const Json* arr = nullptr;
    if (json_parse(read_file(cachePath), j) && j.str("signature") == sig && (arr = j.get("items")) && arr->kind == Json::Arr) {
      for (const auto& e : arr->a) {
        CatalogItem it;
        if (const Json* no = e.get("No"); no && no->kind == Json::Num) it.no = (long long)no->n;
        it.folder = e.str("Folder");
        it.title = e.str("Judul");
        it.origTitle = e.str("Judul Asli");
        it.artist = e.str("Artis");
        items.push_back(std::move(it));
      }
      std::printf("[INFO] Catalog loaded from cache (%zu titles).\n", items.size());
      return items;
    }
  }
  std::printf("[INFO] Building catalog cache from %s...\n", name);
  items = read_xlsx_catalog(xlsx);
  std::string o = "{\n  \"source\": ";
  json_str(o, name);
  o += ",\n  \"signature\": ";
  json_str(o, sig);
  o += ",\n  \"generatedAt\": ";
  json_str(o, os::local_time());
  o += ",\n  \"items\": [";
  for (std::size_t i = 0; i < items.size(); i++) {
    const CatalogItem& it = items[i];
    o += i ? ",\n    {\"No\": " : "\n    {\"No\": ";
    o += std::to_string(it.no) + ", \"Folder\": ";
    json_str(o, it.folder);
    o += ", \"Judul\": ";
    json_str(o, it.title);
    o += ", \"Judul Asli\": ";
    json_str(o, it.origTitle);
    o += ", \"Artis\": ";
    json_str(o, it.artist);
    o += "}";
  }
  o += items.empty() ? "]\n}\n" : "\n  ]\n}\n";
  write_atomic(cachePath, o);
  std::printf("[INFO] Catalog cache saved (%zu titles).\n", items.size());
  return items;
}

const char* source_state_name(SubSource s) {
  switch (s) {
    case SubSource::Fresh: return "fresh";
    case SubSource::Stale: return "stale";
    case SubSource::Legacy: return "legacy";
    case SubSource::Unknown: break;
  }
  return "unknown";
}

struct Video {
  std::string rel, origRel, name, mime, hash, folder;
  std::uintmax_t size = 0;
};

}

bool is_video_file(const Manifest& m, const std::string& rel) {
  if (auto it = m.files.find(rel); it != m.files.end())
    return it->second.mime.empty() || it->second.mime.compare(0, 6, "video/") == 0;
  if (m.artistFiles.count(rel)) return false;
  const MediaType* mt = media_type(ext_lower(rel));
  return mt && (mt->opt & D_VIDEO);
}

void generate_catalog(const fs::path& root, const Manifest& m, bool cleanUp) {
  fs::path thumbDir = root / THUMB_DIR;
  fs::create_directories(thumbDir);
  if (cleanUp) {
    remove_parts(thumbDir);
    remove_sub_temp(thumbDir);
  }

  std::string excelFound;
  std::vector<CatalogItem> catalog = load_catalog(root, excelFound);

  Tools tl{os::find_program(root, "ffmpeg"), os::find_program(root, "ffprobe")};
  std::printf("[INFO] FFmpeg: %s\n", tl.ffmpeg.empty() ? "not found" : "available");

  struct Artist {
    std::string origRel, name, rel;
  };
  std::vector<Artist> artists;
  Tree tree = collect_tree(root);
  std::vector<Video> videos;
  std::set<std::string> unregistered;
  for (const auto& rel : tree.files) {
    Video v;
    auto it = m.files.find(rel);
    auto ia = m.artistFiles.find(rel);
    if (it != m.files.end()) {
      v.origRel = it->second.origRelPath;
      v.name = it->second.origName;
      v.mime = it->second.mime;
      v.hash = it->second.thumbHash;
    } else if (ia != m.artistFiles.end()) {
      v.origRel = ia->second.origRelPath;
      v.name = ia->second.origName;
    } else {
      v.origRel = orig_rel(m, rel, false);
      v.name = rel.substr(rel.find_last_of('/') + 1);
      v.hash = sha256_hex16(v.origRel);
      if (ext_lower(v.name) == STEALTH_EXT) unregistered.insert(v.name.substr(0, 16));
    }
    const MediaType* mt = media_type(ext_lower(v.name));
    if (mt && mt->opt == D_ARTIST && in_artist_tree(v.origRel)) {
      artists.push_back({v.origRel, clean_inline(u8s(u8p(v.name).stem())), rel});
      continue;
    }
    if (!is_video_file(m, rel)) continue;
    v.rel = rel;
    v.folder = orig_folder_label(root, m, rel);
    v.size = file_size_or0(root / u8p(rel));
    videos.push_back(std::move(v));
  }
  std::sort(artists.begin(), artists.end(), [](const Artist& a, const Artist& b) { return a.origRel < b.origRel; });
  std::stable_sort(videos.begin(), videos.end(), [](const Video& a, const Video& b) {
    bool wa = ext_lower(a.name) == ".webm", wb = ext_lower(b.name) == ".webm";
    if (wa != wb) return wa;
    std::string la = lower_ascii(a.name), lb = lower_ascii(b.name);
    return la != lb ? la < lb : a.name < b.name;
  });
  std::printf("[INFO] Found %zu video files.\n", videos.size());

  std::map<std::string, std::vector<std::string>> subs;
  {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(thumbDir, ec)) {
      std::string hash, code;
      if (sub_track_name(u8s(e.path().filename()), hash, code)) subs[hash].push_back(code);
    }
    for (auto& [h, codes] : subs)
      std::sort(codes.begin(), codes.end(), [](const std::string& a, const std::string& b) {
        return (a == "orig") != (b == "orig") ? a == "orig" : a < b;
      });
  }

  fs::path indexPath = thumbDir / "index.json";
  std::map<std::string, IndexEntry> index = read_index(indexPath);
  bool indexDirty = false;
  std::set<std::string> live;
  std::string files;
  std::string texts;
  std::size_t n = 0;
  for (const Video& v : videos) {
    n++;
    live.insert(v.hash);
    fs::path datPath = thumbDir / (v.hash + ".dat");
    bool datOk = webp_ok(datPath);
    auto it = index.find(v.hash);
    const IndexEntry* entry = it != index.end() ? &it->second : nullptr;
    bool isSprite = entry && entry->v == 4 && entry->t.size() == 15 && datOk;
    bool needSprite = !isSprite && !tl.ffmpeg.empty();
    std::vector<double> times;
    if (isSprite) times = entry->t;
    double durSec = entry && std::isfinite(entry->d) && entry->d > 0 ? entry->d : 0.0;
    if (durSec <= 0 && !isSprite && (!tl.ffprobe.empty() || needSprite)) durSec = video_duration(tl, root / u8p(v.rel));

    bool regenerated = false;
    if (needSprite) {
      std::printf("[%zu/%zu] (%zu%%) %s - Building 15 non-black moments\n", n, videos.size(), n * 100 / videos.size(), v.hash.c_str());
      std::fflush(stdout);
      if (build_sprite(tl, root / u8p(v.rel), datPath, durSec, v.hash, times)) {
        isSprite = true;
        regenerated = true;
      }
    }
    if (durSec <= 0 && !times.empty()) {
      double mx = *std::max_element(times.begin(), times.end());
      if (std::isfinite(mx) && mx > 0) durSec = std::ceil(mx);
    }
    if (isSprite) {
      std::vector<std::string> old{"_p.dat", "_p2.dat", ".dur"};
      for (int i = 1; i <= 15; i++) old.push_back((i < 10 ? "_r0" : "_r") + std::to_string(i) + ".dat");
      for (const auto& suffix : old) {
        std::error_code ec2;
        fs::remove(thumbDir / (v.hash + suffix), ec2);
      }
    }
    int newV = isSprite ? 4 : 1;
    if (!entry || regenerated || entry->v != newV || std::fabs(entry->d - durSec) > 0.05 || entry->t.size() != times.size()) {
      index[v.hash] = IndexEntry{durSec, newV, times};
      indexDirty = true;
    }

    bool hasDat = webp_ok(datPath);
    files += files.empty() ? "{" : ",{";
    files += "\"folder\":";
    json_str(files, v.folder);
    files += ",\"name\":";
    json_str(files, v.name);
    files += ",\"size\":" + std::to_string(v.size) + ",\"relPath\":";
    json_str(files, v.rel);
    files += ",\"origRelPath\":";
    json_str(files, v.origRel);
    files += ",\"mime\":";
    json_str(files, v.mime);
    files += ",\"thumbRelPath\":";
    json_str(files, hasDat ? std::string(THUMB_DIR) + "/" + v.hash + ".dat" : std::string());
    files += std::string(",\"sprite\":") + (isSprite ? "true" : "false") + ",\"times\":[";
    for (std::size_t i = 0; i < times.size(); i++) files += (i ? "," : "") + fmt_double(times[i]);
    files += "],\"duration\":" + std::to_string((long long)std::floor(durSec)) + ",\"subs\":[";
    std::string subState, subLang;
    if (auto is = subs.find(v.hash); is != subs.end())
      for (std::size_t i = 0; i < is->second.size(); i++) {
        const std::string& code = is->second[i];
        if (i) files += ',';
        json_str(files, std::string(THUMB_DIR) + "/" + v.hash + "." + code + ".vtt");
        try {
          std::string data = read_file(thumbDir / (v.hash + "." + code + ".vtt"));
          if (code == "orig") subLang = sub_track_lang(data);
          texts += texts.empty() ? "\n" : ",\n";
          json_str(texts, v.hash + "." + code);
          texts += ':';
          json_str(texts, data);
        } catch (const std::exception& e) {
          warn(v.hash + ": the " + code + " subtitles are not in the text search: " + e.what());
        }
        if (code == "orig") continue;
        if (!subState.empty()) subState += ',';
        json_str(subState, code);
        subState += ':';
        json_str(subState, source_state_name(sub_source_state(thumbDir, v.hash, code)));
      }
    files += "],\"subState\":{" + subState + "},\"subLang\":";
    json_str(files, subLang);
    files += "}";
  }
  if (cleanUp) remove_parts(thumbDir);

  std::error_code ec;
  if (!videos.empty()) {
    std::size_t orphanFiles = 0, orphanKeys = 0, orphanTracks = 0;
    for (const auto& e : fs::directory_iterator(thumbDir, ec)) {
      std::string owner = dat_owner(u8s(e.path().filename()));
      if (owner.empty() || live.count(owner)) continue;
      std::error_code ec2;
      if (fs::remove(e.path(), ec2)) {
        orphanFiles++;
        indexDirty = true;
      }
    }
    if (cleanUp && tree.complete) {
      for (const auto& e : fs::directory_iterator(thumbDir, ec)) {
        std::string owner = track_owner(u8s(e.path().filename()));
        if (owner.empty() || live.count(owner) || unregistered.count(owner)) continue;
        std::error_code ec2;
        if (fs::remove(e.path(), ec2)) orphanTracks++;
      }
    }
    for (auto it = index.begin(); it != index.end();) {
      if (live.count(it->first)) {
        ++it;
        continue;
      }
      it = index.erase(it);
      orphanKeys++;
      indexDirty = true;
    }
    std::printf("[INFO] Orphan cache removed: %zu .dat files, %zu index.json entries, %zu subtitle files.\n", orphanFiles, orphanKeys,
                orphanTracks);
  } else {
    std::printf("[INFO] Cache cleanup skipped because no videos were found.\n");
  }
  if (indexDirty || !fs::exists(indexPath, ec)) write_index(indexPath, index);

  // A separate file, so that the page loads the text only when somebody searches it. A page opened as a file can load scripts but not .vtt.
  std::string script = texts.empty() ? std::string() : "localreelSubtitles({" + texts + "\n});\n";
  if (script.empty()) fs::remove(thumbDir / SUB_TEXT, ec);
  else write_atomic(thumbDir / SUB_TEXT, script);

  std::string payload = "{\"root\":";
  json_str(payload, u8s(root.filename()));
  payload += ",\"excelSource\":";
  json_str(payload, excelFound);
  payload += ",\"scannedAt\":";
  json_str(payload, os::local_time());
  payload += ",\"subText\":";
  json_str(payload, script.empty() ? script : sha256_hex16(script));
  payload += ",\"catalog\":[";
  for (std::size_t i = 0; i < catalog.size(); i++) {
    const CatalogItem& c = catalog[i];
    payload += i ? ",{\"No\":" : "{\"No\":";
    payload += std::to_string(c.no) + ",\"Folder\":";
    json_str(payload, c.folder);
    payload += ",\"Judul\":";
    json_str(payload, c.title);
    payload += ",\"Judul Asli\":";
    json_str(payload, c.origTitle);
    payload += ",\"Artis\":";
    json_str(payload, c.artist);
    payload += "}";
  }
  payload += "],\"artistAssets\":[";
  for (std::size_t i = 0; i < artists.size(); i++) {
    payload += i ? ",{\"name\":" : "{\"name\":";
    json_str(payload, artists[i].name);
    payload += ",\"relPath\":";
    json_str(payload, artists[i].rel);
    payload += "}";
  }
  payload += "],\"files\":[" + files + "]}";

  std::string html = read_file(root / TEMPLATE_HTML);
  const std::string marker = "/*__PRELOADED_SCAN__*/null/*__END_PRELOADED__*/";
  std::size_t at = html.find(marker);
  if (at == std::string::npos) throw std::runtime_error("Template marker not found in the HTML.");
  html.replace(at, marker.size(), payload);
  write_atomic(root / OUTPUT_HTML, html);
  std::printf("[DONE] Built %s (%zu videos, %zu titles, %zu artist photos).\n", OUTPUT_HTML, videos.size(),
              catalog.size(), artists.size());
}

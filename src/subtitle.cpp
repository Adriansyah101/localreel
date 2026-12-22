#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <stdexcept>
#include <thread>

#include "core.hpp"

namespace {

constexpr std::uint64_t MIN_RAM_MB = 7680;
constexpr std::uint64_t GPU_MIN_VRAM_MB = 3500;
constexpr unsigned CPU_MIN_THREADS = 8;
constexpr unsigned WHISPER_MAX_THREADS = 8;
constexpr std::size_t REPEAT_KEEP = 2;
constexpr std::size_t REPEAT_MAX_BYTES = 40;
constexpr std::size_t GIBBERISH_MIN_LETTERS = 4;
constexpr std::size_t GIBBERISH_SHARE_NUM = 3, GIBBERISH_SHARE_DEN = 5;
constexpr std::size_t GIBBERISH_RUN = 5;
constexpr double STRETCHED_MIN_SEC = 20;
constexpr std::size_t STRETCHED_MAX_WORDS = 5;
constexpr std::size_t UNSPACED_LETTERS_PER_WORD = 3;
constexpr std::size_t NOISE_MIN_CUES = 10;
constexpr std::size_t NOISE_PERCENT = 75;
constexpr long long SPEECH_MIN_CUE_MS = 1000;
constexpr std::uintmax_t MIN_PART_WAV_BYTES = 44 + 16000;
constexpr int LETTER_UNITS = 3, CJK_UNITS = 7;
constexpr int LINE_UNITS = 42 * LETTER_UNITS;
constexpr int CUE_UNITS = 2 * LINE_UNITS;
constexpr int OLLAMA_PORT = 11434;
constexpr int OLLAMA_TIMEOUT_SEC = 600;
constexpr std::size_t OLLAMA_MAX_RESPONSE = 16u << 20;

struct Download {
  const char* label;
  const char* url;
  std::uint64_t size;
  const char* sha256;
};

#if defined(_WIN32) && defined(_M_X64)
constexpr Download BUILD_CPU{"whisper.cpp b5907, CPU build",
                             "https://github.com/ggml-org/whisper.cpp/releases/download/b5907/whisper-bin-x64.zip", 9168428,
                             "ecca07b277d943e9b9f4712856a144b857271a6b333104e511e1988e80db582b"};
constexpr Download BUILD_CUDA{"whisper.cpp b5907, CUDA 12.4 build",
                              "https://github.com/ggml-org/whisper.cpp/releases/download/b5907/whisper-bin-win-cuda-12.4.0-x64.zip",
                              735571214, "34f872ce724ca1ff0a4afca481853e5ee74250f8cb22153e499f953562846039"};
constexpr double CUDA_MIN_DRIVER = 551.61;
#elif defined(__linux__) && defined(__x86_64__)
constexpr Download BUILD_CPU{"whisper.cpp b5907, CPU build",
                             "https://github.com/ggml-org/whisper.cpp/releases/download/b5907/whisper-bin-ubuntu-x64.tar.gz",
                             10413708, "a6199027fe5b4239c84171d2bca4c0ff44ec86a515494d5a39b237b212d429bd"};
#endif
#ifdef _WIN32
constexpr const char* CLI_NAME = "whisper-cli.exe";
#else
constexpr const char* CLI_NAME = "whisper-cli";
#endif

struct WhisperModel {
  const char* name;
  std::uint64_t minVramMB, minRamMB;
  bool translates, autoPick;
  const char* dtw;
  Download file;
};

constexpr WhisperModel MODELS[] = {
    {"small", 0, 0, true, true, "small",
     {"Whisper model ggml-small.bin",
      "https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-small.bin",
      487601967, "1be3a9b2063867b937e64e2ec7483364a79917e157fa98c5d94b5c1fffea987b"}},
    {"medium", 3500, 15360, true, true, "medium",
     {"Whisper model ggml-medium-q5_0.bin",
      "https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-medium-q5_0.bin",
      539212467, "19fea4b380c3a618ec4723c3eef2eb785ffba0d0538cf43f8f235e7b3b34220f"}},
    {"large-v3", 4000, 15360, true, false, "large.v3",
     {"Whisper model ggml-large-v3-q5_0.bin",
      "https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-large-v3-q5_0.bin",
      1081140203, "d75795ecff3f83b5faa89d1900604ad8c780abd5739fae406de19f23ecd98ad1"}},
    {"large-v3-turbo", 3800, 15360, false, true, "large.v3.turbo",
     {"Whisper model ggml-large-v3-turbo-q5_0.bin",
      "https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-large-v3-turbo-q5_0.bin",
      574041195, "394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2"}},
};
constexpr const char* EXTRACT_DIR = "setup-extract";

const std::pair<const char*, const char*> LANG_NAMES[] = {
    {"ar", "Arabic"},  {"de", "German"},     {"en", "English"},  {"es", "Spanish"},    {"fr", "French"},
    {"hi", "Hindi"},   {"id", "Indonesian"}, {"it", "Italian"},  {"ja", "Japanese"},   {"jv", "Javanese"},
    {"ko", "Korean"},  {"ms", "Malay"},      {"nl", "Dutch"},    {"pt", "Portuguese"}, {"ru", "Russian"},
    {"su", "Sundanese"}, {"th", "Thai"},     {"tl", "Tagalog"},  {"tr", "Turkish"},    {"vi", "Vietnamese"},
    {"zh", "Chinese"}};

constexpr std::string_view WHISPER_LANGS[] = {
    "af", "am", "ar", "as", "az", "ba", "be", "bg", "bn", "bo", "br", "bs",  "ca",  "cs", "cy", "da", "de",
    "el", "en", "es", "et", "eu", "fa", "fi", "fo", "fr", "gl", "gu", "ha",  "haw", "he", "hi", "hr", "ht",
    "hu", "hy", "id", "is", "it", "ja", "jw", "ka", "kk", "km", "kn", "ko",  "la",  "lb", "ln", "lo", "lt",
    "lv", "mg", "mi", "mk", "ml", "mn", "mr", "ms", "mt", "my", "ne", "nl",  "nn",  "no", "oc", "pa", "pl",
    "ps", "pt", "ro", "ru", "sa", "sd", "si", "sk", "sl", "sn", "so", "sq",  "sr",  "su", "sv", "sw", "ta",
    "te", "tg", "th", "tk", "tl", "tr", "tt", "uk", "ur", "uz", "vi", "yi",  "yo",  "yue", "zh"};

std::string to_whisper_lang(const std::string& code) {
  return code == "jv" ? "jw" : code;
}

std::string from_whisper_lang(const std::string& code) {
  return code == "jw" ? "jv" : code;
}

std::string lang_name(const std::string& code) {
  for (const auto& [c, n] : LANG_NAMES)
    if (code == c) return n;
  return code.empty() ? "the original language" : "the language with ISO 639 code '" + code + "'";
}

std::string url_file(const char* url) {
  std::string_view u(url);
  return std::string(u.substr(u.rfind('/') + 1));
}

const WhisperModel* model_family(const std::string& file) {
  if (file.compare(0, 5, "ggml-") != 0 || ext_lower(file) != ".bin") return nullptr;
  std::string base = file.substr(5, file.size() - 9);
  std::size_t q = base.rfind("-q");
  if (q != std::string::npos && q + 2 < base.size() && std::isdigit(static_cast<unsigned char>(base[q + 2]))) base.resize(q);
  for (const WhisperModel& m : MODELS)
    if (base == m.name) return &m;
  return nullptr;
}

void query_gpu(SubStatus& s) {
  fs::path smi = os::find_program({}, "nvidia-smi");
  if (smi.empty()) return;
  os::RunResult r =
      os::run({u8s(smi), "--query-gpu=name,memory.total,driver_version", "--format=csv,noheader,nounits"}, os::Capture::Stdout);
  if (r.code != 0) return;
  std::size_t pos = 0;
  while (pos < r.out.size()) {
    std::size_t eol = r.out.find('\n', pos);
    if (eol == std::string::npos) eol = r.out.size();
    std::string line = r.out.substr(pos, eol - pos);
    pos = eol + 1;
    std::size_t c2 = line.rfind(',');
    std::size_t c1 = c2 == std::string::npos || c2 == 0 ? std::string::npos : line.rfind(',', c2 - 1);
    double mb = 0;
    if (c1 == std::string::npos || !parse_double(line.substr(c1 + 1, c2 - c1 - 1), mb) || mb <= 0) continue;
    if (std::uint64_t(mb) > s.vramMB) {
      s.vramMB = std::uint64_t(mb);
      s.gpu = clean_inline(line.substr(0, c1));
      s.driver = clean_inline(line.substr(c2 + 1));
    }
  }
}

const SubModel* listed_file(const SubStatus& s, const std::string& file) {
  for (const SubModel& m : s.models)
    if (m.file == file) return &m;
  return nullptr;
}

fs::path find_model(const SubStatus& s, const fs::path& dir, bool toEnglish) {
  fs::path best;
  std::string bestName;
  std::uintmax_t bestSize = 0;
  bool bestAuto = false;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    std::string name = u8s(e.path().filename());
    std::error_code ec2;
    if (name.compare(0, 5, "ggml-") != 0 || ext_lower(name) != ".bin" || name.find(".en.") != std::string::npos ||
        name.find(".en-") != std::string::npos || name.find("vad") != std::string::npos ||
        (toEnglish && name.find("turbo") != std::string::npos) || !e.is_regular_file(ec2))
      continue;
    const SubModel* listed = listed_file(s, name);
    if (listed && !(listed->supported && listed->installed)) continue;
    const WhisperModel* family = model_family(name);
    bool autoPick = !family || family->autoPick;
    std::uintmax_t size = e.file_size(ec2);
    if (ec2) continue;
    if (best.empty() || autoPick > bestAuto ||
        (autoPick == bestAuto && (size > bestSize || (size == bestSize && name < bestName)))) {
      best = e.path();
      bestName = name;
      bestSize = size;
      bestAuto = autoPick;
    }
  }
  return best;
}

bool cuda_driver(const SubStatus& s) {
#if defined(_WIN32) && defined(_M_X64)
  double driver = 0;
  return parse_double(s.driver, driver) && driver >= CUDA_MIN_DRIVER;
#else
  (void)s;
  return false;
#endif
}

bool has_cuda_library(const fs::path& dir) {
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (u8s(e.path().filename()).find("ggml-cuda") != std::string::npos) return true;
  return false;
}

bool cuda_build(const SubStatus& s) {
  if (s.whisper.empty()) return cuda_driver(s);
  fs::path dir = s.whisper.parent_path();
  return has_cuda_library(dir) || has_cuda_library(dir.parent_path() / "lib");
}

std::string installed_variant(const fs::path& dir, const WhisperModel& m) {
  std::string pinned = url_file(m.file.url), best;
  std::uintmax_t bestSize = 0;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    std::string name = u8s(e.path().filename());
    std::error_code ec2;
    if (name == pinned || model_family(name) != &m || !e.is_regular_file(ec2)) continue;
    std::uintmax_t size = e.file_size(ec2);
    if (ec2 || size == 0) continue;
    if (best.empty() || size < bestSize || (size == bestSize && name < best)) {
      best = name;
      bestSize = size;
    }
  }
  return best;
}

void judge_hardware(SubStatus& s, const fs::path& dir) {
  s.gpuOk = s.vramMB >= GPU_MIN_VRAM_MB && s.hw.ramMB >= MIN_RAM_MB && cuda_build(s);
  s.cpuOk = s.hw.threads >= CPU_MIN_THREADS && s.hw.ramMB >= MIN_RAM_MB;
  s.models.clear();
  for (const WhisperModel& m : MODELS) {
    std::string file = url_file(m.file.url);
    std::error_code ec;
    bool installed = fs::file_size(dir / file, ec) == m.file.size;
    if (!installed) {
      std::string variant = installed_variant(dir, m);
      installed = !variant.empty();
      if (installed) file = variant;
    }
    bool supported = (s.gpuOk && s.vramMB >= m.minVramMB) || (s.cpuOk && s.hw.ramMB >= m.minRamMB);
    s.models.push_back({m.name, file, m.translates, supported, installed});
  }
}

const SubModel* listed_model(const SubStatus& s, const std::string& name) {
  for (const SubModel& m : s.models)
    if (m.name == name) return &m;
  return nullptr;
}

bool runs_on_gpu(const SubStatus& s) {
  const WhisperModel* m = model_family(u8s(s.model.filename()));
  return s.gpuOk && (!m || s.vramMB >= m->minVramMB);
}

bool model_missing(const SubStatus& s, const std::string& model) {
  const SubModel* m = listed_model(s, model);
  return m ? !m->installed : s.model.empty();
}

std::string model_needs(const std::string& name) {
  for (const WhisperModel& m : MODELS)
    if (name == m.name)
      return "an NVIDIA GPU with " + std::to_string(m.minVramMB) + " MB VRAM and a CUDA build of whisper-cli, or " +
             std::to_string(CPU_MIN_THREADS) + " CPU threads and " + std::to_string(m.minRamMB) + " MB RAM";
  return {};
}

std::string model_limit(const SubStatus& s, const std::string& model, const std::string& translate) {
  if (!s.gpuOk && !s.cpuOk)
    return "Hardware does not meet minimum requirements for auto-subtitles (8 GB RAM, and an NVIDIA GPU with " +
           std::to_string(GPU_MIN_VRAM_MB) + " MB VRAM and a CUDA build of whisper-cli, or " + std::to_string(CPU_MIN_THREADS) + " CPU threads).";
  const SubModel* m = listed_model(s, model);
  if (m && !m->supported)
    return "Whisper model " + model + " needs " + model_needs(model) + "; this PC has " + std::to_string(s.vramMB) +
           " MB VRAM, " + std::to_string(s.hw.threads) + " CPU threads and " + std::to_string(s.hw.ramMB) + " MB RAM" +
           (s.whisper.empty() || cuda_build(s) ? "." : ", and whisper-cli is a CPU build.");
  if (m && !m->translates && translate == "en")
    return "Whisper model " + model + " cannot translate to English; choose small or medium for that.";
  return {};
}

int ollama_http(const char* method, const char* path, const std::string& body, std::string& out) {
  out.clear();
  os::sock_t s = os::connect_loopback(OLLAMA_PORT, OLLAMA_TIMEOUT_SEC);
  if (s == os::BAD_SOCK) return 0;
  std::string req = std::string(method) + " " + path + " HTTP/1.0\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n" +
                    "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
  bool ok = os::send_all(s, req.data(), req.size());
  std::string resp;
  char buf[8192];
  long n;
  while (ok && (n = os::recv_some(s, buf, sizeof buf)) > 0) {
    resp.append(buf, std::size_t(n));
    if (resp.size() > OLLAMA_MAX_RESPONSE) ok = false;
  }
  os::close_sock(s);
  std::size_t end = resp.find("\r\n\r\n");
  std::size_t sp = resp.find(' ');
  double code = 0;
  if (!ok || end == std::string::npos || resp.compare(0, 5, "HTTP/") != 0 || sp > end || !parse_double(resp.substr(sp + 1, 3), code))
    return 0;
  out = resp.substr(end + 4);
  return int(code);
}

bool ollama_has_model(const std::string& model, bool& running) {
  std::string body;
  running = ollama_http("GET", "/api/tags", "", body) == 200;
  Json j;
  if (!running || !json_parse(body, j)) return false;
  std::string want = model.find(':') == std::string::npos ? model + ":latest" : model;
  const Json* models = j.get("models");
  if (models && models->kind == Json::Arr)
    for (const Json& m : models->a)
      if (m.str("name") == want || m.str("model") == want) return true;
  return false;
}

std::string cue_text(std::string s) {
  std::size_t a = s.find("<think>"), b = s.find("</think>");
  if (a != std::string::npos && b != std::string::npos && b > a) s.erase(a, b + 8 - a);
  for (std::size_t p; (p = s.find("-->")) != std::string::npos;) s.replace(p, 3, "->");
  std::string out;
  std::size_t pos = 0;
  while (pos <= s.size()) {
    std::size_t eol = s.find('\n', pos);
    if (eol == std::string::npos) eol = s.size();
    std::string line = clean_inline(std::string_view(s).substr(pos, eol - pos));
    if (!line.empty()) out += (out.empty() ? "" : "\n") + line;
    pos = eol + 1;
  }
  return out;
}

std::string replace_all(std::string s, std::string_view from, std::string_view to) {
  for (std::size_t p = 0; (p = s.find(from, p)) != std::string::npos; p += to.size()) s.replace(p, from.size(), to);
  return s;
}

std::string vtt_escape(const std::string& text) {
  return replace_all(replace_all(text, "&", "&amp;"), "<", "&lt;");
}

std::string vtt_unescape(const std::string& text) {
  return replace_all(replace_all(text, "&lt;", "<"), "&amp;", "&");
}

struct Cue {
  std::string timing, text;
  long long speechMs = -1;
};

struct Vtt {
  std::string lang;
  std::vector<Cue> cues;
};

bool parse_vtt(const std::string& data, Vtt& v) {
  std::string s;
  s.reserve(data.size());
  for (char c : data)
    if (c != '\r') s += c;
  if (s.compare(0, 6, "WEBVTT") != 0) return false;
  v = Vtt{};
  std::size_t pos = 0;
  bool header = true;
  while (pos < s.size()) {
    std::size_t end = s.find("\n\n", pos);
    if (end == std::string::npos) end = s.size();
    std::string block = s.substr(pos, end - pos);
    pos = end;
    while (pos < s.size() && s[pos] == '\n') pos++;
    if (header) {
      header = false;
      std::size_t lp = block.find("\nLanguage:");
      if (lp != std::string::npos) {
        std::string code = clean_inline(std::string_view(block).substr(lp + 10, block.find('\n', lp + 1) - lp - 10));
        if (is_lang_code(code)) v.lang = code;
      }
      continue;
    }
    std::size_t arrow = block.find("-->");
    if (arrow == std::string::npos) continue;
    std::size_t ls = block.rfind('\n', arrow);
    ls = ls == std::string::npos ? 0 : ls + 1;
    std::size_t le = block.find('\n', arrow);
    Cue c{block.substr(ls, le == std::string::npos ? std::string::npos : le - ls), {}};
    if (le != std::string::npos) c.text = vtt_unescape(cue_text(block.substr(le + 1)));
    v.cues.push_back(std::move(c));
  }
  return true;
}

std::string vtt_text(const Vtt& v) {
  std::string o = "WEBVTT\n";
  if (!v.lang.empty()) o += "Language: " + v.lang + "\n";
  o += "\n";
  for (const Cue& c : v.cues)
    if (!c.text.empty()) o += c.timing + "\n" + vtt_escape(c.text) + "\n\n";
  return o;
}

std::string repeat_key(const std::string& text) {
  auto edge = [](char c) {
    unsigned char u = static_cast<unsigned char>(c);
    return u < 0x80 && (std::isspace(u) || std::ispunct(u));
  };
  std::size_t b = 0, e = text.size();
  while (b < e && edge(text[b])) b++;
  while (e > b && edge(text[e - 1])) e--;
  std::string k = text.substr(b, e - b);
  for (char& c : k)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return k;
}

std::size_t drop_repeats(Vtt& v) {
  std::vector<Cue> kept;
  std::string last;
  std::size_t run = 0;
  for (Cue& c : v.cues) {
    std::string k = repeat_key(c.text);
    run = k == last ? run + 1 : 1;
    last = std::move(k);
    if (run <= REPEAT_KEEP || last.size() > REPEAT_MAX_BYTES) kept.push_back(std::move(c));
  }
  std::size_t dropped = v.cues.size() - kept.size();
  v.cues = std::move(kept);
  return dropped;
}

bool tags_only(const Cue& c) {
  const std::string& text = c.text;
  std::size_t p = 0;
  bool tag = false;
  for (;;) {
    while (p < text.size() && std::isspace(static_cast<unsigned char>(text[p]))) p++;
    if (p == text.size()) return tag;
    std::size_t close = text[p] == '[' ? text.find(']', p) : text[p] == '*' ? text.find('*', p + 1) : std::string::npos;
    if (close == std::string::npos) return false;
    tag = true;
    p = close + 1;
  }
}

std::uint32_t next_codepoint(const std::string& s, std::size_t& p) {
  unsigned char c = static_cast<unsigned char>(s[p++]);
  if (c < 0x80) return c;
  int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
  if (extra == 0 || p + extra > s.size()) return 0xFFFD;
  std::uint32_t cp = c & (0x3Fu >> extra);
  for (int i = 0; i < extra; i++, p++) {
    unsigned char t = static_cast<unsigned char>(s[p]);
    if ((t & 0xC0) != 0x80) return 0xFFFD;
    cp = cp << 6 | (t & 0x3F);
  }
  return cp;
}

bool counted_letter(std::uint32_t cp) {
  if (cp < 0x80) return std::isalpha(static_cast<int>(cp)) != 0;
  return !(cp <= 0xBF || (cp >= 0x2000 && cp <= 0x206F) || (cp >= 0x3000 && cp <= 0x303F) ||
           (cp >= 0xFE30 && cp <= 0xFE4F) || (cp >= 0xFF00 && cp <= 0xFF20) || (cp >= 0xFF3B && cp <= 0xFF40) ||
           (cp >= 0xFF5B && cp <= 0xFF65));
}

// counted_letter accepts symbol and emoji blocks (music notes included) and rejects fullwidth digits.
bool letter_or_digit(std::uint32_t cp) {
  if (cp < 0x80) return std::isalnum(static_cast<int>(cp)) != 0;
  if (cp >= 0xFF10 && cp <= 0xFF19) return true;
  return counted_letter(cp) && !((cp >= 0x2190 && cp <= 0x23FF) || (cp >= 0x2500 && cp <= 0x2775) ||
                                 (cp >= 0x2794 && cp <= 0x2BFF) || (cp >= 0xFE00 && cp <= 0xFE0F) ||
                                 (cp >= 0x1D100 && cp <= 0x1D1FF) || (cp >= 0x1F000 && cp <= 0x1FAFF));
}

bool no_letter_or_digit(const Cue& c) {
  for (std::size_t p = 0; p < c.text.size();)
    if (letter_or_digit(next_codepoint(c.text, p))) return false;
  return true;
}

bool cjk(std::uint32_t cp) {
  return (cp >= 0x3000 && cp <= 0x9FFF) || (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFF00 && cp <= 0xFFEF) ||
         (cp >= 0x20000 && cp <= 0x3FFFF);
}

std::vector<std::u32string> letter_words(const std::string& text) {
  std::vector<std::u32string> words(1);
  for (std::size_t p = 0; p < text.size();) {
    std::uint32_t cp = next_codepoint(text, p);
    if (counted_letter(cp)) words.back() += char32_t(cp < 0x80 ? std::tolower(int(cp)) : cp);
    else if (!words.back().empty()) words.emplace_back();
  }
  if (words.back().empty()) words.pop_back();
  return words;
}

bool repeated_syllable(const std::string& text) {
  std::vector<std::u32string> words = letter_words(text);
  return words.size() >= 2 && std::all_of(words.begin(), words.end(), [&](const auto& w) { return w == words[0]; });
}

std::vector<std::uint32_t> cue_letters(const Cue& c) {
  std::vector<std::uint32_t> letters;
  for (std::size_t p = 0; p < c.text.size();) {
    std::uint32_t cp = next_codepoint(c.text, p);
    if (counted_letter(cp)) letters.push_back(cp);
  }
  return letters;
}

std::uint32_t dominant_letter(std::vector<std::uint32_t> letters) {
  if (letters.size() < GIBBERISH_MIN_LETTERS) return 0;
  std::sort(letters.begin(), letters.end());
  for (std::size_t i = 0, run = 0; i < letters.size(); i++) {
    run = i && letters[i] == letters[i - 1] ? run + 1 : 1;
    if (run * GIBBERISH_SHARE_DEN >= letters.size() * GIBBERISH_SHARE_NUM) return letters[i];
  }
  return 0;
}

bool vocal_line(const Cue& c, std::uint32_t dominant) {
  if (cjk(dominant) || (dominant >= 0xAC00 && dominant <= 0xD7A3)) return true;
  std::vector<std::u32string> words = letter_words(c.text);
  if (dominant < 0x80) return words.size() >= 2;
  return repeated_syllable(c.text) && words[0].find_first_not_of(words[0][0]) != std::u32string::npos;
}

bool gibberish(const Cue& c) {
  std::vector<std::uint32_t> letters = cue_letters(c);
  for (std::size_t i = 0, run = 0; i < letters.size(); i++) {
    run = i && letters[i] == letters[i - 1] ? run + 1 : 1;
    if (run >= GIBBERISH_RUN) return true;
  }
  std::uint32_t dominant = dominant_letter(std::move(letters));
  return dominant && !vocal_line(c, dominant);
}

bool cue_times(const Cue& c, long long& startMs, long long& endMs) {
  std::string_view t = c.timing;
  double h1, m1, s1, h2, m2, s2;
  if (t.size() < 29 || !parse_double(t.substr(0, 2), h1) || !parse_double(t.substr(3, 2), m1) ||
      !parse_double(t.substr(6, 6), s1) || !parse_double(t.substr(17, 2), h2) || !parse_double(t.substr(20, 2), m2) ||
      !parse_double(t.substr(23, 6), s2))
    return false;
  startMs = std::llround((h1 * 3600 + m1 * 60 + s1) * 1000);
  endMs = std::llround((h2 * 3600 + m2 * 60 + s2) * 1000);
  return true;
}

double cue_seconds(const Cue& c) {
  long long start, end;
  return cue_times(c, start, end) ? double(end - start) / 1000 : 0;
}

bool unspaced_script(std::uint32_t cp) {
  return (cp >= 0x0E00 && cp <= 0x0EFF) || (cp >= 0x1000 && cp <= 0x109F) || (cp >= 0x1780 && cp <= 0x17FF) ||
         (cp >= 0x3040 && cp <= 0x9FFF);
}

std::size_t word_count(const std::string& text) {
  std::size_t words = 0, unspaced = 0;
  bool inWord = false;
  for (std::size_t p = 0; p < text.size();) {
    std::uint32_t cp = next_codepoint(text, p);
    if (unspaced_script(cp)) unspaced++;
    bool part = cp > ' ' && !unspaced_script(cp);
    if (part && !inWord) words++;
    inWord = part;
  }
  return words + (unspaced + UNSPACED_LETTERS_PER_WORD - 1) / UNSPACED_LETTERS_PER_WORD;
}

bool in_parentheses(const std::string& text) {
  return (text.starts_with("(") || text.starts_with("（")) && (text.ends_with(")") || text.ends_with("）"));
}

bool stretched_phrase(const Cue& c) {
  return !in_parentheses(c.text) && cue_seconds(c) >= STRETCHED_MIN_SEC && word_count(c.text) <= STRETCHED_MAX_WORDS && !repeated_syllable(c.text);
}

int glyph_units(std::uint32_t cp) {
  bool hangul = cp >= 0xAC00 && cp <= 0xD7A3;
  return cjk(cp) || hangul ? CJK_UNITS : LETTER_UNITS;
}

struct Glyphs {
  std::vector<std::uint32_t> cp;
  std::vector<std::size_t> at;
  std::vector<int> sum;
  std::vector<std::pair<std::size_t, std::size_t>> parens;

  int units(std::size_t b, std::size_t e) const { return sum[e] - sum[b] - (e > b && cp[e - 1] == ' ' ? LETTER_UNITS : 0); }
};

Glyphs read_glyphs(const std::string& text) {
  Glyphs g;
  g.sum.push_back(0);
  std::size_t open = std::string::npos;
  for (std::size_t p = 0; p < text.size();) {
    g.at.push_back(p);
    std::uint32_t cp = next_codepoint(text, p);
    if (cp == '(' || cp == U'\uFF08') open = g.cp.size();
    if ((cp == ')' || cp == U'\uFF09') && open != std::string::npos) {
      g.parens.push_back({open, g.cp.size()});
      open = std::string::npos;
    }
    g.cp.push_back(cp);
    g.sum.push_back(g.sum.back() + glyph_units(cp));
  }
  g.at.push_back(text.size());
  return g;
}

bool one_of(std::u32string_view set, std::uint32_t cp) { return set.find(char32_t(cp)) != std::u32string_view::npos; }

bool can_break(const Glyphs& g, std::size_t i) {
  std::uint32_t prev = g.cp[i - 1], next = g.cp[i];
  if (prev == ' ') return next != ' ';
  return (cjk(prev) || cjk(next)) && !one_of(U"([{“‘「『（［｛【〔〈《", prev) &&
         !one_of(U" ,.!?:;)]}\"'”’…‥、。，．・：；！？）］｝」』】〕〉》ー～々ゝゞヽヾ　"
                 U"ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ", next);
}

int break_rank(const Glyphs& g, std::size_t i) {
  while (i > 1 && one_of(U" \"')”’」』）", g.cp[i - 1])) i--;
  return one_of(U".!?…。．！？", g.cp[i - 1]) ? 2 : one_of(U",;:、，；：", g.cp[i - 1]) ? 1 : 0;
}

template <class Fits>
std::size_t best_break(const Glyphs& g, std::size_t b, std::size_t e, int target, int limit, const int (&gain)[3], Fits fits) {
  std::size_t best = 0;
  int bestCost = 0;
  for (std::size_t i = b + 1; i < e && g.units(b, i) <= CUE_UNITS + LETTER_UNITS; i++) {
    if (!can_break(g, i) || !fits(i)) continue;
    int cost = std::abs(g.units(b, i) - target) - gain[break_rank(g, i)];
    for (const auto& [open, close] : g.parens)
      if (open < i && i <= close && g.units(open, close + 1) <= limit) cost += g.sum.back();
    if (best && cost >= bestCost) continue;
    best = i;
    bestCost = cost;
  }
  return best;
}

std::size_t line_break(const Glyphs& g, std::size_t b, std::size_t e) {
  constexpr int GAIN[3] = {0, LINE_UNITS / 5, LINE_UNITS / 5};
  return best_break(g, b, e, g.units(b, e) / 2, LINE_UNITS, GAIN,
                    [&](std::size_t i) { return g.units(b, i) <= LINE_UNITS && g.units(i, e) <= LINE_UNITS; });
}

std::size_t cue_end(const Glyphs& g, std::size_t b) {
  constexpr int GAIN[3] = {0, CUE_UNITS / 4, CUE_UNITS / 2};
  std::size_t n = g.cp.size();
  auto fits = [&](std::size_t e) { return g.units(b, e) <= LINE_UNITS || line_break(g, b, e) != 0; };
  if (fits(n)) return n;
  int parts = std::max(2, (g.units(b, n) + CUE_UNITS - 1) / CUE_UNITS);
  if (std::size_t i = best_break(g, b, n, g.units(b, n) / parts, CUE_UNITS, GAIN, fits)) return i;
  for (std::size_t i = b + 1; i < n; i++)
    if (can_break(g, i)) return i;
  return n;
}

std::string one_line(std::string text) {
  std::replace(text.begin(), text.end(), '\n', ' ');
  return text;
}

bool fits_screen(const std::string& text) {
  std::size_t eol = text.find('\n');
  if (eol == std::string::npos) return read_glyphs(text).sum.back() <= LINE_UNITS;
  return text.find('\n', eol + 1) == std::string::npos && read_glyphs(text.substr(0, eol)).sum.back() <= LINE_UNITS &&
         read_glyphs(text.substr(eol + 1)).sum.back() <= LINE_UNITS;
}

std::string timestamp(long long ms) {
  char b[32];
  std::snprintf(b, sizeof b, "%02lld:%02lld:%02lld.%03lld", ms / 3600000, ms / 60000 % 60, ms / 1000 % 60, ms % 1000);
  return b;
}

void add_wrapped(const Cue& c, std::vector<Cue>& out) {
  if (fits_screen(c.text)) {
    out.push_back(c);
    return;
  }
  std::string text = one_line(c.text);
  Glyphs g = read_glyphs(text);
  auto slice = [&](std::size_t b, std::size_t e) {
    if (g.cp[e - 1] == ' ') e--;
    return text.substr(g.at[b], g.at[e] - g.at[b]);
  };
  std::size_t n = g.cp.size();
  std::vector<std::size_t> ends;
  for (std::size_t b = 0; b < n; b = ends.back()) ends.push_back(cue_end(g, b));
  long long start = 0, end = 0;
  if (ends.size() > 1 && (!cue_times(c, start, end) || end - start < (long long)n)) {
    out.push_back(c);
    return;
  }
  std::size_t b = 0;
  for (std::size_t e : ends) {
    std::size_t mid = g.units(b, e) > LINE_UNITS ? line_break(g, b, e) : 0;
    Cue part{c.timing, mid ? slice(b, mid) + "\n" + slice(mid, e) : slice(b, e)};
    auto at = [&](std::size_t i) { return timestamp(start + (end - start) * (long long)i / (long long)n); };
    if (ends.size() > 1) part.timing = at(b) + " --> " + at(e);
    out.push_back(std::move(part));
    b = e;
  }
}

void move_to_speech(Cue& c) {
  long long start = 0, end = 0;
  if (!cue_times(c, start, end) || c.speechMs <= start) return;
  start = std::min(c.speechMs, std::max(start, end - SPEECH_MIN_CUE_MS));
  c.timing = timestamp(start) + " --> " + timestamp(end);
}

std::size_t drop_bad_cues(Vtt& v) {
  auto drop = [&v](bool (*bad)(const Cue&)) {
    std::size_t before = v.cues.size();
    v.cues.erase(std::remove_if(v.cues.begin(), v.cues.end(), bad), v.cues.end());
    return before - v.cues.size();
  };
  drop([](const Cue& c) { return c.text.empty(); });
  std::size_t total = v.cues.size();
  std::size_t marks = drop(no_letter_or_digit);
  std::size_t junk = drop(gibberish);
  std::size_t tags = drop(tags_only);
  std::size_t stretched = drop(stretched_phrase);
  std::size_t repeats = drop_repeats(v);
  if (marks) std::printf("  removed %zu cues without letters or digits\n", marks);
  if (junk) std::printf("  removed %zu gibberish cues\n", junk);
  if (tags) std::printf("  removed %zu cues with only [tags] or *tags*\n", tags);
  if (stretched) std::printf("  removed %zu short phrases lasting %.0f s or more\n", stretched, STRETCHED_MIN_SEC);
  if (repeats) std::printf("  removed %zu repeated cues\n", repeats);
  return total;
}

std::vector<Cue> screen_cues(const std::vector<Cue>& cues) {
  std::vector<Cue> out;
  std::size_t split = 0;
  for (const Cue& c : cues) {
    std::size_t before = out.size();
    add_wrapped(c, out);
    if (out.size() - before > 1) split++;
  }
  if (split) std::printf("  split %zu long cues into %zu\n", split, out.size() - cues.size() + split);
  return out;
}

std::size_t write_vtt(const fs::path& p, Vtt& v) {
  std::size_t total = drop_bad_cues(v);
  std::size_t vocal = std::size_t(std::count_if(v.cues.begin(), v.cues.end(), [](const Cue& c) {
    return repeated_syllable(c.text) && !dominant_letter(cue_letters(c));
  }));
  std::size_t noise = total - v.cues.size() + vocal;
  if (v.cues.empty() || (total >= NOISE_MIN_CUES && noise * 100 >= total * NOISE_PERCENT)) {
    std::printf("  track discarded as noise: %zu of %zu cues without speech (%zu removed, %zu repeat one syllable)\n", noise, total,
                noise - vocal, vocal);
    v.cues.clear();
    std::error_code ec;
    fs::remove(p, ec);
    return 0;
  }
  for (Cue& c : v.cues) move_to_speech(c);
  Vtt file{v.lang, screen_cues(v.cues)};
  write_atomic(p, vtt_text(file));
  return file.cues.size();
}

std::string detected_lang(const std::string& log) {
  constexpr std::string_view KEY = "auto-detected language: ";
  std::size_t p = log.find(KEY);
  if (p == std::string::npos) return {};
  p += KEY.size();
  std::size_t e = p;
  while (e < log.size() && log[e] >= 'a' && log[e] <= 'z') e++;
  std::string code = log.substr(p, e - p);
  return is_lang_code(code) ? from_whisper_lang(code) : std::string();
}

std::string tail(const std::string& s, std::size_t n) {
  std::string t = s.size() > n ? s.substr(s.size() - n) : s;
  while (!t.empty() && (t.back() == '\n' || t.back() == '\r' || t.back() == ' ')) t.pop_back();
  return t;
}

std::string seconds_arg(long long ms) {
  char b[32];
  std::snprintf(b, sizeof b, "%lld.%03lld", ms / 1000, ms % 1000);
  return b;
}

int extract_audio(const fs::path& ffmpeg, const fs::path& video, const fs::path& wav, long long fromMs = 0, long long lenMs = 0) {
  std::vector<std::string> args{u8s(ffmpeg), "-hide_banner", "-loglevel", "error", "-y"};
  if (lenMs) args.insert(args.end(), {"-ss", seconds_arg(fromMs), "-t", seconds_arg(lenMs)});
  args.insert(args.end(), {"-i", u8s(video), "-map", "0:a:0", "-vn", "-sn", "-dn", "-ac", "1", "-ar", "16000", "-c:a", "pcm_s16le", u8s(wav)});
  os::RunResult r = os::run(args, os::Capture::All);
  if (r.out.find("matches no streams") != std::string::npos) return -1;
  std::error_code ec;
  if (r.code == 0 && fs::file_size(wav, ec) > 44 && !ec) return 1;
  warn("ffmpeg could not extract the audio (exit code " + std::to_string(r.code) + "): " + tail(r.out, 300));
  return 0;
}

const char* dtw_preset(const SubStatus& s) {
  const WhisperModel* m = model_family(u8s(s.model.filename()));
  return m ? m->dtw : nullptr;
}

bool cli_has_dtw(const fs::path& whisper) {
  std::string help = os::run({u8s(whisper), "-h"}, os::Capture::All).out;
  return help.find("--dtw") != std::string::npos && help.find("--no-flash-attn") != std::string::npos;
}

bool speech_token(const Json& t) {
  const Json* at = t.get("t_dtw");
  std::string text = t.str("text");
  return at && at->kind == Json::Num && at->n >= 0 && !text.starts_with("[_") &&
         text.find_first_not_of(" \t\r\n") != std::string::npos;
}

void read_speech_starts(const std::string& data, Vtt& v) {
  Json j;
  const Json* segs = json_parse(data, j) ? j.get("transcription") : nullptr;
  if (!segs || segs->kind != Json::Arr || segs->a.size() != v.cues.size()) return;
  for (std::size_t i = 0; i < v.cues.size(); i++) {
    const Json* offsets = segs->a[i].get("offsets");
    const Json* from = offsets ? offsets->get("from") : nullptr;
    const Json* tokens = segs->a[i].get("tokens");
    long long start = 0, end = 0;
    if (!from || from->kind != Json::Num || !tokens || tokens->kind != Json::Arr || !cue_times(v.cues[i], start, end) ||
        std::llround(from->n) != start)
      continue;
    auto t = std::find_if(tokens->a.begin(), tokens->a.end(), speech_token);
    if (t != tokens->a.end()) v.cues[i].speechMs = std::llround(t->get("t_dtw")->n * 10);
  }
}

bool run_whisper(const SubStatus& s, const fs::path& thumbDir, const std::string& base, const std::string& lang,
                 bool translate, Vtt& out, std::string& detected) {
  std::string model = std::string("../") + WHISPER_DIR + "/" + u8s(s.model.filename());
  unsigned threads = std::min(s.hw.threads ? s.hw.threads : 4u, WHISPER_MAX_THREADS);
  std::vector<std::string> args{u8s(s.whisper), "-m", model, "-f", base + ".wav", "-l", to_whisper_lang(lang), "-t", std::to_string(threads),
                                "-mc", "0", "-ovtt", "-of", base};
  if (translate) args.push_back("-tr");
  if (!runs_on_gpu(s)) args.push_back("-ng");
  const char* preset = translate ? nullptr : dtw_preset(s);
  bool dtw = preset && cli_has_dtw(s.whisper);
  if (dtw) args.insert(args.end(), {"-nfa", "-dtw", preset, "-ojf"});
  os::RunResult r = os::run(args, os::Capture::All, thumbDir);
  fs::path vtt = thumbDir / (base + ".vtt");
  fs::path json = thumbDir / (base + ".json");
  std::error_code ec;
  bool ok = r.code == 0 && fs::exists(vtt, ec) && parse_vtt(read_file(vtt), out);
  if (ok && dtw && fs::exists(json, ec)) read_speech_starts(read_file(json), out);
  fs::remove(vtt, ec);
  fs::remove(json, ec);
  detected = detected_lang(r.out);
  if (!ok) warn("whisper-cli failed (exit code " + std::to_string(r.code) + "): " + tail(r.out, 400));
  return ok;
}

bool ollama_translate(const std::string& model, const std::string& from, const std::string& to, const std::string& text,
                      std::string& out, std::string& err) {
  std::string prompt = "Translate this video subtitle line from " + lang_name(from) + " to " + lang_name(to) +
                       ". Reply with the translation only, without quotes, notes or explanations.\n\n" + text;
  std::string body = "{\"model\":";
  json_str(body, model);
  body += ",\"prompt\":";
  json_str(body, prompt);
  body += ",\"stream\":false,\"options\":{\"temperature\":0}}";
  std::string resp;
  int code = ollama_http("POST", "/api/generate", body, resp);
  Json j;
  bool parsed = json_parse(resp, j) && j.kind == Json::Obj;
  if (code != 200 || !parsed) {
    err = parsed && !j.str("error").empty() ? j.str("error") : code ? "HTTP " + std::to_string(code) : "no response from Ollama";
    return false;
  }
  out = cue_text(j.str("response"));
  return true;
}

struct SubVideo {
  std::string rel, hash;
};

std::vector<SubVideo> list_videos(const fs::path& root, Manifest& m) {
  Tree t = collect_tree(root);
  sync_manifest(t, m);
  std::vector<SubVideo> out;
  for (const auto& rel : t.files) {
    if (!is_video_file(m, rel)) continue;
    auto it = m.files.find(rel);
    out.push_back({rel, it != m.files.end() ? it->second.thumbHash : sha256_hex16(orig_rel(m, rel, false))});
  }
  return out;
}

struct Run {
  const SubStatus& s;
  const SubOptions& o;
  fs::path root, thumbDir;
  std::size_t written = 0, skipped = 0, marked = 0, failed = 0, noAudio = 0, noise = 0;
};

void remove_translations(const fs::path& thumbDir, const std::string& videoHash) {
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(thumbDir, ec)) {
    std::string name = u8s(e.path().filename()), hash, code;
    if (name.ends_with(".skip")) name.replace(name.size() - 5, 5, ".vtt");
    if (!sub_track_name(name, hash, code) || hash != videoHash || code == "orig") continue;
    std::error_code ec2;
    if (!fs::remove(e.path(), ec2) && ec2) warn(hash + ": cannot delete the old " + code + " translation: " + ec2.message());
  }
}

bool translate_cues(const Run& r, const std::string& hash, const Vtt& orig, Vtt& tgt) {
  std::size_t kept = 0;
  for (std::size_t i = 0; i < orig.cues.size(); i++) {
    const Cue& c = orig.cues[i];
    std::string text, err;
    if (!c.text.empty() && !ollama_translate(r.o.ollamaModel, orig.lang, r.o.translate, one_line(c.text), text, err)) {
      warn(hash + ": Ollama translation failed at cue " + std::to_string(i + 1) + ": " + err);
      return false;
    }
    if (text.empty() && !c.text.empty()) {
      text = c.text;
      kept++;
    }
    tgt.cues.push_back({c.timing, text});
    if ((i + 1) % 50 == 0) {
      std::printf("  translated %zu/%zu cues\n", i + 1, orig.cues.size());
      std::fflush(stdout);
    }
  }
  if (kept) warn(hash + ": " + std::to_string(kept) + " cues kept untranslated (empty reply from Ollama).");
  return true;
}

void subtitle_video(Run& r, const SubVideo& v, const std::string& base) {
  const SubOptions& o = r.o;
  fs::path origPath = r.thumbDir / (v.hash + ".orig.vtt");
  fs::path skipPath = r.thumbDir / (v.hash + ".orig.skip");
  fs::path tgtPath = r.thumbDir / (v.hash + "." + o.translate + ".vtt");
  fs::path tgtSkipPath = r.thumbDir / (v.hash + "." + o.translate + ".skip");
  std::error_code ec;
  bool needOrig = o.force || !fs::exists(origPath, ec);
  if (needOrig && !o.force && fs::exists(skipPath, ec)) {
    std::printf("  skipped (marked as no speech)\n");
    r.marked++;
    return;
  }
  bool needTgt = !o.translate.empty() && (o.force || !fs::exists(tgtPath, ec));
  if (!needOrig && needTgt && !o.force && fs::exists(tgtSkipPath, ec)) {
    std::printf("  %s translation skipped (marked as no speech)\n", o.translate.c_str());
    r.marked++;
    return;
  }
  Vtt orig;
  if (!needOrig && needTgt) {
    if (!parse_vtt(read_file(origPath), orig)) {
      warn(v.hash + ": orig.vtt is not WebVTT; run sub --force to rebuild it.");
      r.failed++;
      return;
    }
    if (orig.lang == o.translate) needTgt = false;
  }
  if (!needOrig && !needTgt) {
    r.skipped++;
    return;
  }
  if (needOrig || o.translate == "en") {
    int a = extract_audio(r.s.ffmpeg, r.root / u8p(v.rel), r.thumbDir / (base + ".wav"));
    if (a < 0) {
      std::printf("  no audio stream, skipped\n");
      r.noAudio++;
      return;
    }
    if (a == 0) {
      r.failed++;
      return;
    }
  }
  std::string detected;
  if (needOrig) {
    if (!run_whisper(r.s, r.thumbDir, base, o.lang, false, orig, detected)) {
      r.failed++;
      return;
    }
    orig.lang = o.lang != "auto" ? from_whisper_lang(o.lang) : detected;
    remove_translations(r.thumbDir, v.hash);
    needTgt = !o.translate.empty();
    std::size_t saved = write_vtt(origPath, orig);
    if (!saved) {
      r.noise++;
      write_atomic(skipPath, "");
      return;
    }
    fs::remove(skipPath, ec);
    r.written++;
    std::printf("  original: %zu cues, language %s\n", saved, orig.lang.empty() ? "unknown" : orig.lang.c_str());
    std::fflush(stdout);
    if (orig.lang == o.translate) {
      std::printf("  already in %s, no translation needed\n", o.translate.c_str());
      needTgt = false;
    }
  }
  if (!needTgt) return;
  Vtt tgt;
  bool ok = o.translate == "en" ? run_whisper(r.s, r.thumbDir, base, orig.lang.empty() ? "auto" : orig.lang, true, tgt, detected)
                                : translate_cues(r, v.hash, orig, tgt);
  if (!ok) {
    r.failed++;
    return;
  }
  tgt.lang = o.translate;
  std::size_t saved = write_vtt(tgtPath, tgt);
  if (!saved) {
    r.noise++;
    write_atomic(tgtSkipPath, "");
    return;
  }
  r.written++;
  std::printf("  %s: %zu cues\n", o.translate.c_str(), saved);
  std::fflush(stdout);
}

void remove_base(const fs::path& thumbDir, const std::string& base) {
  std::error_code ec;
  for (const char* ext : {".wav", ".vtt", ".json"}) fs::remove(thumbDir / (base + ext), ec);
}

long long cue_start(const Cue& c) {
  long long start = -1, end = 0;
  cue_times(c, start, end);
  return start;
}

bool shift_cue(Cue& c, long long offset, long long limit) {
  long long start = 0, end = 0;
  if (!cue_times(c, start, end)) return false;
  start += offset;
  end = std::min(end + offset, limit);
  if (end <= start) return false;
  c.timing = timestamp(start) + " --> " + timestamp(end);
  return true;
}

bool fix_part(const Run& r, const std::vector<SubVideo>& videos, const std::string& base) {
  const SubOptions& o = r.o;
  auto v = std::find_if(videos.begin(), videos.end(), [&](const SubVideo& x) { return x.hash == o.fix; });
  if (v == videos.end()) {
    warn(o.fix + ": no video with this id in the collection.");
    return false;
  }
  long long fromMs = 0, toMs = 0;
  if (!parse_clock(o.from, fromMs) || !parse_clock(o.to, toMs)) throw std::logic_error("unchecked --from or --to");
  fs::path origPath = r.thumbDir / (v->hash + ".orig.vtt");
  fs::path skipPath = r.thumbDir / (v->hash + ".orig.skip");
  std::error_code ec;
  bool hasOrig = fs::exists(origPath, ec);
  if (!hasOrig && !fs::exists(skipPath, ec)) {
    warn(v->hash + ": this video has no subtitle track yet; run Auto Subtitles (sub) for the whole video first.");
    return false;
  }
  Vtt orig;
  if (hasOrig && !parse_vtt(read_file(origPath), orig)) {
    warn(v->hash + ": orig.vtt is not WebVTT; run sub --force to rebuild it.");
    return false;
  }
  std::string lang = o.lang != "auto" ? o.lang : is_whisper_lang(orig.lang) ? orig.lang : "auto";
  if (!hasOrig && lang == "auto") {
    warn(v->hash + ": this video is marked as no speech, so its language is unknown. Choose the spoken language in Source "
                   "language instead of Auto-detect, then fix the part again.");
    return false;
  }
  std::printf("[INFO] Part %s - %s, source language %s.\n", timestamp(fromMs).c_str(), timestamp(toMs).c_str(), lang.c_str());
  std::fflush(stdout);
  fs::path wav = r.thumbDir / (base + ".wav");
  int a = extract_audio(r.s.ffmpeg, r.root / u8p(v->rel), wav, fromMs, toMs - fromMs);
  if (a < 0) warn(v->hash + ": the video has no audio stream.");
  if (a <= 0) return false;
  if (fs::file_size(wav, ec) < MIN_PART_WAV_BYTES) {
    warn("The part starts at or after the end of the video; pick a start time inside the video.");
    return false;
  }
  Vtt part;
  std::string detected;
  if (!run_whisper(r.s, r.thumbDir, base, lang, false, part, detected)) return false;
  drop_bad_cues(part);
  for (Cue& c : part.cues) move_to_speech(c);
  std::vector<Cue> cues, added;
  for (Cue& c : screen_cues(part.cues))
    if (shift_cue(c, fromMs, toMs)) added.push_back(std::move(c));
  long long removedFrom = toMs, removedTo = fromMs;
  for (Cue& c : orig.cues) {
    long long start = 0, end = 0;
    if (!cue_times(c, start, end) || start >= toMs || end <= fromMs) {
      cues.push_back(std::move(c));
      continue;
    }
    removedFrom = std::min(removedFrom, start);
    removedTo = std::max(removedTo, end);
  }
  std::size_t removed = orig.cues.size() - cues.size();
  cues.insert(cues.end(), added.begin(), added.end());
  std::stable_sort(cues.begin(), cues.end(), [](const Cue& x, const Cue& y) { return cue_start(x) < cue_start(y); });
  orig.cues = std::move(cues);
  if (orig.lang.empty()) orig.lang = lang != "auto" ? from_whisper_lang(lang) : detected;
  if (removed)
    std::printf("  removed %zu old cues between %s and %s\n", removed, timestamp(removedFrom).c_str(), timestamp(removedTo).c_str());
  std::printf("  added %zu new cues\n", added.size());
  if (!orig.cues.empty()) {
    write_atomic(origPath, vtt_text(orig));
    fs::remove(skipPath, ec);
  } else if (hasOrig) {
    write_atomic(skipPath, "");
    fs::remove(origPath, ec);
    std::printf("  no cue left in the track; the video is now marked as no speech\n");
  }
  std::printf("[DONE] Fixed the part %s - %s of %s.\n", timestamp(fromMs).c_str(), timestamp(toMs).c_str(), v->hash.c_str());
  return true;
}

void print_status(const SubStatus& s, bool ollamaUp, bool ollamaModel, const std::string& model) {
  std::printf("RAM         : %llu MB\n", (unsigned long long)s.hw.ramMB);
  std::printf("CPU threads : %u\n", s.hw.threads);
  if (s.gpu.empty()) std::printf("NVIDIA GPU  : not detected\n");
  else std::printf("NVIDIA GPU  : %s, %llu MB VRAM\n", s.gpu.c_str(), (unsigned long long)s.vramMB);
  std::printf("Hardware    : %s\n", s.gpuOk ? "eligible (GPU mode)" : s.cpuOk ? "eligible (CPU-only mode)" : "not eligible");
  std::printf("ffmpeg      : %s\n", s.ffmpeg.empty() ? "not found" : "found");
  std::printf("whisper-cli : %s\n", s.whisper.empty() ? "not found" : "found");
  std::printf("Model in use: %s\n", s.model.empty() ? "not found" : u8s(s.model.filename()).c_str());
  for (const SubModel& m : s.models)
    std::printf("  %-14s: %s%s\n", m.name.c_str(), m.installed ? "ready" : "not downloaded",
                m.supported || !(s.gpuOk || s.cpuOk) ? "" : (", not for this PC: needs " + model_needs(m.name)).c_str());
  std::printf("Ollama      : %s\n", !ollamaUp ? "not running (only needed for --translate other than en)"
                                     : ollamaModel ? "running, model installed" : "running, model not installed");
  std::printf("Ollama model: %s\n", model.c_str());
}

void print_mode(const SubStatus& s, bool gpu) {
  if (gpu) std::printf("[INFO] GPU mode: %s, %llu MB VRAM.\n", s.gpu.c_str(), (unsigned long long)s.vramMB);
  else std::printf("[INFO] CPU-only mode: %u threads, %llu MB RAM.\n", s.hw.threads, (unsigned long long)s.hw.ramMB);
}

std::string mb_text(std::uint64_t bytes) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.1f MB", double(bytes) / 1048576.0);
  return buf;
}

const Download* primary_build(const SubStatus& s) {
#if defined(_WIN32) && defined(_M_X64)
  return s.gpuOk ? &BUILD_CUDA : &BUILD_CPU;
#elif defined(__linux__) && defined(__x86_64__)
  (void)s;
  return &BUILD_CPU;
#else
  (void)s;
  return nullptr;
#endif
}

const Download* fallback_build(const Download* primary) {
#if defined(_WIN32) && defined(_M_X64)
  return primary == &BUILD_CUDA ? &BUILD_CPU : nullptr;
#else
  (void)primary;
  return nullptr;
#endif
}

struct Plan {
  const Download* build = nullptr;
  const Download* fallback = nullptr;
  const Download* model = nullptr;
};

Plan setup_plan(const SubStatus& s, const std::string& model) {
  Plan p;
  if (s.whisper.empty()) {
    p.build = primary_build(s);
    p.fallback = fallback_build(p.build);
  }
  if (model_missing(s, model))
    for (const WhisperModel& m : MODELS)
      if (m.name == (model.empty() ? MODELS[0].name : model)) p.model = &m.file;
  return p;
}

bool confirm(const std::string& question) {
  std::printf("%s [y/N] ", question.c_str());
  std::fflush(stdout);
  char line[16];
  if (!std::fgets(line, sizeof line, stdin)) {
    std::printf("\n");
    return false;
  }
  return line[0] == 'y' || line[0] == 'Y';
}

bool download(const fs::path& curl, const fs::path& dir, const Download& d, fs::path& part) {
  std::string name = url_file(d.url) + ".part";
  part = dir / name;
  std::error_code ec;
  std::uintmax_t have = fs::file_size(part, ec);
  if (ec || have > d.size) {
    fs::remove(part, ec);
    have = 0;
  }
  std::printf("[INFO] Downloading %s, %s%s\n  %s\n", d.label, mb_text(d.size).c_str(),
              have ? (", resuming at " + mb_text(have)).c_str() : "", d.url);
  std::fflush(stdout);
  if (have < d.size) {
    std::atomic<bool> done{false};
    os::RunResult r;
    std::thread worker([&] {
      r = os::run({u8s(curl), "-fsSL", "--proto", "=https", "--proto-redir", "=https", "--connect-timeout", "30",
                   "--speed-limit", "1024", "--speed-time", "60", "--retry", "3", "-C", "-", "-o", name, d.url},
                  os::Capture::All, dir);
      done = true;
    });
    std::uint64_t lastStep = have * 20 / d.size;
    auto lastPrint = std::chrono::steady_clock::now();
    while (!done) {
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
      std::uintmax_t cur = fs::file_size(part, ec);
      auto now = std::chrono::steady_clock::now();
      if (ec || cur > d.size) continue;
      if (cur * 20 / d.size == lastStep && now - lastPrint < std::chrono::seconds(20)) continue;
      lastStep = cur * 20 / d.size;
      lastPrint = now;
      std::printf("  %s / %s (%llu%%)\n", mb_text(cur).c_str(), mb_text(d.size).c_str(), (unsigned long long)(cur * 100 / d.size));
      std::fflush(stdout);
    }
    worker.join();
    if (r.code != 0) {
      warn("curl failed (exit code " + std::to_string(r.code) + "): " + tail(r.out, 300) +
           " Run sub --setup again to resume the download.");
      return false;
    }
  }
  std::uintmax_t got = fs::file_size(part, ec);
  std::printf("[INFO] Checking SHA-256...\n");
  std::fflush(stdout);
  if (ec || got != d.size || sha256_file_hex(part) != d.sha256) {
    fs::remove(part, ec);
    warn(std::string(d.label) + " does not match the expected size and SHA-256; the download was deleted.");
    return false;
  }
  return true;
}

bool is_library(const std::string& name) {
#ifdef _WIN32
  return ext_lower(name) == ".dll";
#else
  return name.compare(0, 3, "lib") == 0 && name.find(".so") != std::string::npos;
#endif
}

bool install_build(const fs::path& curl, const fs::path& tar, const fs::path& dir, const Download& d) {
  fs::path part;
  if (!download(curl, dir, d, part)) return false;
  fs::path tmp = dir / EXTRACT_DIR;
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp);
  std::printf("[INFO] Extracting whisper-cli and its libraries...\n");
  std::fflush(stdout);
#ifdef _WIN32
  std::vector<std::string> args{u8s(tar), "-xf", u8s(part.filename()), "-C", EXTRACT_DIR, "*whisper-cli.exe", "*.dll"};
#else
  std::vector<std::string> args{u8s(tar), "-xzf", u8s(part.filename()), "-C", EXTRACT_DIR};
#endif
  os::RunResult r = os::run(args, os::Capture::All, dir);
  fs::path cli;
  if (r.code == 0)
    for (const auto& e : fs::recursive_directory_iterator(tmp, ec))
      if (e.path().filename() == CLI_NAME) {
        cli = e.path();
        break;
      }
  os::RunResult probe;
  if (!cli.empty()) probe = os::run({u8s(cli), "-h"}, os::Capture::All);
  bool ok = !cli.empty() && probe.code == 0;
  if (r.code != 0) {
    warn("tar could not extract " + u8s(part.filename()) + " (exit code " + std::to_string(r.code) + "): " + tail(r.out, 300));
  } else if (cli.empty()) {
    warn(std::string(CLI_NAME) + " is missing from " + u8s(part.filename()) + ".");
  } else if (!ok) {
    char code[16];
    std::snprintf(code, sizeof code, "0x%08X", unsigned(probe.code));
    std::string msg = std::string(d.label) + ": whisper-cli does not start (exit code " + code + ").";
#ifdef _WIN32
    if (unsigned(probe.code) == 0xC0000135u)
      msg += " A DLL is missing: install the Microsoft Visual C++ Redistributable (x64), then run sub --setup again.";
#endif
    warn(msg);
  }
  if (ok) {
    for (const auto& e : fs::directory_iterator(cli.parent_path()))
      if (is_library(u8s(e.path().filename()))) fs::rename(e.path(), dir / e.path().filename());
    fs::rename(cli, dir / cli.filename());
  }
  fs::remove_all(tmp, ec);
  if (ok) fs::remove(part, ec);
  return ok;
}

void ollama_hint(const SubStatus& s) {
  std::string model = ollama_default_model(s);
  bool running = false;
  bool installed = os::net_init() && ollama_has_model(model, running);
  if (installed)
    std::printf("[INFO] Ollama model %s is installed; --translate with codes other than en is ready.\n", model.c_str());
  else if (running)
    std::printf("[INFO] For --translate with codes other than en, install the Ollama model: ollama pull %s\n", model.c_str());
  else if (!os::find_program({}, "ollama").empty())
    std::printf("[INFO] Ollama is installed but not running. For --translate with codes other than en, start it "
                "(ollama serve), then run: ollama pull %s\n",
                model.c_str());
  else
    std::printf("[INFO] Ollama not found. It is only needed for --translate with codes other than en: install it from "
                "https://ollama.com, then run: ollama pull %s\n",
                model.c_str());
}

int setup(const fs::path& root, const SubOptions& o) {
  SubStatus s = sub_status(root);
  std::string limit = model_limit(s, o.model, {});
  if (!limit.empty()) {
    std::printf("[ERROR] %s Nothing was downloaded.\n", limit.c_str());
    return 1;
  }
  print_mode(s, s.gpuOk);
  fs::path dir = root / WHISPER_DIR;
  Plan p = setup_plan(s, o.model);
  if (s.whisper.empty() && !p.build) {
    std::printf("[ERROR] whisper.cpp has no official build for this platform. Build whisper-cli from source and put it in "
                "the %s folder or on PATH.\n",
                WHISPER_DIR);
    return 1;
  }
  if (!p.build && !p.model) {
    std::printf("[INFO] whisper-cli and a Whisper model (%s) are already present; nothing to download.\n",
                u8s(sub_run_model(s, o.model, {}).filename()).c_str());
  } else {
    fs::path curl = os::system_program("curl"), tar = os::system_program("tar");
    if (curl.empty() || (p.build && tar.empty())) {
      std::printf("[ERROR] %s not found; setup needs the system curl and tar.\n", curl.empty() ? "curl" : "tar");
      return 1;
    }
    std::uint64_t total = (p.build ? p.build->size : 0) + (p.model ? p.model->size : 0);
    std::printf("[INFO] Setup will download:\n");
    if (p.build) std::printf("  %-38s %10s  %s\n", p.build->label, mb_text(p.build->size).c_str(), p.build->url);
    if (p.fallback)
      std::printf("  %-38s %10s  only if the build above fails\n", p.fallback->label, mb_text(p.fallback->size).c_str());
    if (p.model) std::printf("  %-38s %10s  %s\n", p.model->label, mb_text(p.model->size).c_str(), p.model->url);
#if defined(_WIN32) && defined(_M_X64)
    if (p.build == &BUILD_CPU && s.vramMB >= GPU_MIN_VRAM_MB)
      std::printf("[INFO] NVIDIA driver %s is older than %.2f, which the CUDA build needs; installing the CPU build.\n",
                  s.driver.c_str(), CUDA_MIN_DRIVER);
#endif
    if (p.model && o.model.empty() && sub_recommended_model(s) != MODELS[0].name)
      std::printf("[INFO] This PC can run a more accurate model: sub --setup --model %s.\n", sub_recommended_model(s).c_str());
    std::printf("[INFO] Destination: %s\n", u8s(dir).c_str());
    if (!o.yes && !confirm("Download " + mb_text(total) + " now?")) {
      std::printf("[INFO] Setup cancelled; nothing was downloaded. Add --yes to skip this question.\n");
      return 1;
    }
    fs::create_directories(dir);
    if (p.build) {
      bool ok = install_build(curl, tar, dir, *p.build);
      if (!ok && p.fallback) {
        std::printf("[INFO] Falling back to the %s.\n", p.fallback->label);
        ok = install_build(curl, tar, dir, *p.fallback);
      }
      if (!ok) {
        std::printf("[ERROR] whisper-cli setup failed; see the messages above.\n");
        return 1;
      }
      std::error_code ec;
      for (const Download* b : {p.build, p.fallback})
        if (b) fs::remove(dir / (url_file(b->url) + ".part"), ec);
      std::printf("[INFO] Installed whisper-cli in the %s folder.\n", WHISPER_DIR);
    }
    if (p.model) {
      fs::path part;
      if (!download(curl, dir, *p.model, part)) {
        std::printf("[ERROR] Model download failed; see the messages above.\n");
        return 1;
      }
      fs::rename(part, dir / url_file(p.model->url));
      std::printf("[INFO] Saved %s.\n", url_file(p.model->url).c_str());
    }
  }
  s = sub_status(root);
  ollama_hint(s);
  std::string problem = sub_problem(s, o.model, {});
  if (!problem.empty()) {
    std::printf("[ERROR] %s\n", problem.c_str());
    return 1;
  }
  std::printf("[DONE] Auto-subtitles are ready. Run: localreel sub%s [--translate CODE]\n",
              o.model.empty() ? "" : (" --model " + o.model).c_str());
  return 0;
}

}

bool is_lang_code(std::string_view s) {
  if (s.size() < 2 || s.size() > 3) return false;
  for (char c : s)
    if (c < 'a' || c > 'z') return false;
  return true;
}

bool is_whisper_lang(std::string_view code) {
  return code == "jv" || std::find(std::begin(WHISPER_LANGS), std::end(WHISPER_LANGS), code) != std::end(WHISPER_LANGS);
}

void remove_sub_temp(const fs::path& thumbDir) {
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(thumbDir, ec)) {
    std::string name = u8s(e.path().filename());
    std::string ext = ext_lower(name);
    if (name.compare(0, 4, "sub-") == 0 && (ext == ".wav" || ext == ".vtt" || ext == ".json")) {
      std::error_code ec2;
      fs::remove(e.path(), ec2);
    }
  }
}

bool sub_track_name(std::string_view name, std::string& hash, std::string& code) {
  if (name.size() < 23 || !is_hex16(name.substr(0, 16)) || name[16] != '.' || name.substr(name.size() - 4) != ".vtt") return false;
  std::string_view c = name.substr(17, name.size() - 21);
  if (c != "orig" && !is_lang_code(c)) return false;
  hash = std::string(name.substr(0, 16));
  code = std::string(c);
  return true;
}

bool parse_clock(std::string_view s, long long& ms) {
  while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
  while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
  long long f[3]{};
  std::size_t len[3]{}, n = 1;
  for (char c : s) {
    if (c == ':' && n < 3) {
      n++;
    } else if (c >= '0' && c <= '9' && len[n - 1] < 3) {
      f[n - 1] = f[n - 1] * 10 + (c - '0');
      len[n - 1]++;
    } else {
      return false;
    }
  }
  if (n < 2 || len[0] == 0 || len[n - 1] != 2 || f[n - 1] > 59 || (n == 3 && (len[1] != 2 || f[1] > 59))) return false;
  ms = ((n == 3 ? f[0] * 60 : 0) + f[n - 2]) * 60000 + f[n - 1] * 1000;
  return true;
}

std::string fix_range_problem(std::string_view from, std::string_view to) {
  auto bad = [](const char* what, std::string_view v) {
    std::string t = clean_inline(v);
    t.erase(0, t.find_first_not_of(' '));
    t.erase(t.find_last_not_of(' ') + 1);
    return t.empty() ? std::string("Enter the ") + what + " time, for example 02:35."
                     : std::string("The ") + what + " time \"" + t + "\" is not minutes:seconds like 02:35.";
  };
  long long a = 0, b = 0;
  if (!parse_clock(from, a)) return bad("start", from);
  if (!parse_clock(to, b)) return bad("end", to);
  if (b <= a) return "The end time must be later than the start time.";
  if (b - a > FIX_MAX_MS)
    return "The part is " + std::to_string((b - a) / 1000) + " seconds long; pick at most " + std::to_string(FIX_MAX_MS / 1000) + " seconds.";
  return {};
}

std::vector<SubVideoName> sub_fixable_videos(const fs::path& root) {
  Manifest m = read_manifest(root);
  std::vector<SubVideoName> out;
  fs::path thumbDir = root / THUMB_DIR;
  for (const SubVideo& v : list_videos(root, m)) {
    std::error_code ec;
    if (fs::exists(thumbDir / (v.hash + ".orig.vtt"), ec) || fs::exists(thumbDir / (v.hash + ".orig.skip"), ec))
      out.push_back({v.hash, orig_rel(m, v.rel, false)});
  }
  std::sort(out.begin(), out.end(), [](const SubVideoName& a, const SubVideoName& b) { return a.name < b.name; });
  return out;
}

SubStatus sub_status(const fs::path& root) {
  SubStatus s;
  s.hw = os::hardware();
  query_gpu(s);
  s.ffmpeg = os::find_program(root, "ffmpeg");
  s.whisper = os::find_program(root / WHISPER_DIR, "whisper-cli");
  judge_hardware(s, root / WHISPER_DIR);
  s.model = find_model(s, root / WHISPER_DIR, false);
  s.englishModel = find_model(s, root / WHISPER_DIR, true);
  return s;
}

bool is_sub_model(std::string_view name) {
  for (const WhisperModel& m : MODELS)
    if (name == m.name) return true;
  return false;
}

std::vector<std::string> sub_model_names() {
  std::vector<std::string> out;
  for (const WhisperModel& m : MODELS) out.push_back(m.name);
  return out;
}

std::string sub_recommended_model(const SubStatus& s) {
  std::string best;
  for (const SubModel& m : s.models)
    if (m.supported) best = m.name;
  return best;
}

fs::path sub_run_model(const SubStatus& s, const std::string& model, const std::string& translate) {
  if (const SubModel* m = listed_model(s, model)) return fs::path(WHISPER_DIR) / m->file;
  return translate == "en" ? s.englishModel : s.model;
}

std::string sub_problem(const SubStatus& s, const std::string& model, const std::string& translate) {
  std::string limit = model_limit(s, model, translate);
  if (!limit.empty()) return limit;
  if (s.ffmpeg.empty()) return "ffmpeg not found. Put ffmpeg next to localreel or on PATH.";
  if (s.whisper.empty())
    return std::string("whisper-cli not found. Download it with Setup (GUI) or localreel sub --setup, or put it in the ") +
           WHISPER_DIR + " folder or on PATH.";
  if (model_missing(s, model)) {
    if (const SubModel* m = listed_model(s, model))
      return "Whisper model " + model + " (" + m->file + ") is missing from the " + WHISPER_DIR +
             " folder or incomplete. Download it with Setup (GUI) or localreel sub --setup --model " + model + ".";
    return std::string("No multilingual Whisper model that this PC can run was found. Download one with Setup (GUI) or localreel sub --setup, or put a "
                       "ggml-*.bin model (for example ggml-small.bin) in the ") +
           WHISPER_DIR + " folder.";
  }
  if (sub_run_model(s, model, translate).empty())
    return "The turbo model in the " + std::string(WHISPER_DIR) +
           " folder cannot translate to English. Download another with localreel sub --setup --model small.";
  return {};
}

bool sub_setup_possible(const SubStatus& s, const std::string& model, const std::string& translate) {
  return model_limit(s, model, translate).empty() && (model_missing(s, model) || (s.whisper.empty() && primary_build(s)));
}

std::string sub_setup_summary(const SubStatus& s, const std::string& model) {
  Plan p = setup_plan(s, model);
  std::string out;
  if (p.build) out += std::string(p.build->label) + ", " + mb_text(p.build->size) + ", from GitHub (ggml-org/whisper.cpp)";
  if (p.fallback) out += std::string("\n  (") + p.fallback->label + ", " + mb_text(p.fallback->size) + ", if it fails)";
  if (p.model)
    out += std::string(out.empty() ? "" : "\n") + p.model->label + ", " + mb_text(p.model->size) +
           ", from Hugging Face (ggerganov/whisper.cpp)";
  return out;
}

std::string ollama_default_model(const SubStatus& s) {
  return s.vramMB > OLLAMA_SMALL_MAX_VRAM_MB ? OLLAMA_LARGE_MODEL : OLLAMA_SMALL_MODEL;
}

int subtitles(const fs::path& root, const SubOptions& opts) {
  if (opts.setup) return setup(root, opts);
  SubStatus s = sub_status(root);
  SubOptions o = opts;
  if (o.ollamaModel.empty()) o.ollamaModel = ollama_default_model(s);
  std::string problem = sub_problem(s, o.model, o.translate);
  s.model = sub_run_model(s, o.model, o.translate);
  bool viaOllama = !o.translate.empty() && o.translate != "en";
  if (o.check || viaOllama) {
    bool running = false;
    bool hasModel = os::net_init() && ollama_has_model(o.ollamaModel, running);
    if (o.check) {
      print_status(s, running, hasModel, o.ollamaModel);
      std::printf(problem.empty() ? "[INFO] Auto-subtitles are available.\n" : "[INFO] Auto-subtitles are not available: %s\n",
                  problem.c_str());
      return problem.empty() ? 0 : 1;
    }
    if (problem.empty() && !hasModel) {
      if (!running)
        std::printf("[ERROR] Ollama is not running on 127.0.0.1:%d; --translate %s needs it. Start it with: ollama serve\n",
                    OLLAMA_PORT, o.translate.c_str());
      else
        std::printf("[ERROR] Ollama model %s is not installed. Install it with: ollama pull %s\n", o.ollamaModel.c_str(),
                    o.ollamaModel.c_str());
      return 1;
    }
  }
  if (!problem.empty()) {
    std::printf("[ERROR] %s\n", problem.c_str());
    return 1;
  }
  print_mode(s, runs_on_gpu(s));
  std::printf("[INFO] Whisper model: %s. Source language: %s. Translation: %s%s.\n", u8s(s.model.filename()).c_str(),
              o.lang.c_str(), o.translate.empty() ? "none" : o.translate.c_str(),
              viaOllama ? (" (Ollama " + o.ollamaModel + ")").c_str() : "");

  Run r{s, o, root, root / THUMB_DIR};
  fs::create_directories(r.thumbDir);
  os::FileLock lock(r.thumbDir / SUB_LOCK);
  if (!lock.held()) {
    std::printf(lock.busy ? "[ERROR] Another scan, restore or sub is running in this folder. Wait for it to finish or stop it, then start sub again.\n"
                          : "[ERROR] Cannot create %s/%s.\n",
                THUMB_DIR, SUB_LOCK);
    return 1;
  }
  remove_sub_temp(r.thumbDir);
  Manifest m = read_manifest(root);
  std::vector<SubVideo> videos = list_videos(root, m);
  if (!o.fix.empty()) {
    std::string base = "sub-" + os::unique_suffix();
    bool ok = false;
    try {
      ok = fix_part(r, videos, base);
    } catch (const std::exception& e) {
      warn(o.fix + ": " + e.what());
    }
    remove_base(r.thumbDir, base);
    if (!ok) return 1;
  } else {
    std::printf("[INFO] Found %zu video files.\n", videos.size());
    for (std::size_t i = 0; i < videos.size(); i++) {
      std::printf("[%zu/%zu] %s\n", i + 1, videos.size(), videos[i].hash.c_str());
      std::fflush(stdout);
      std::string base = "sub-" + os::unique_suffix();
      try {
        subtitle_video(r, videos[i], base);
      } catch (const std::exception& e) {
        warn(videos[i].hash + ": " + e.what());
        r.failed++;
      }
      remove_base(r.thumbDir, base);
    }
    std::printf("[DONE] Subtitles: %zu files written, %zu tracks discarded as noise, %zu videos already done, "
                "%zu marked as no speech, %zu without audio, %zu failed.\n",
                r.written, r.noise, r.skipped, r.marked, r.noAudio, r.failed);
  }
  std::error_code ec;
  if (fs::exists(root / TEMPLATE_HTML, ec)) {
    std::printf("[INFO] Updating the catalog so the player lists the current subtitles...\n");
    m = read_manifest(root);
    sync_manifest(collect_tree(root), m);
    generate_catalog(root, m, false);
  }
  return r.failed ? 1 : 0;
}

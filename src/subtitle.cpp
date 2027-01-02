#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <thread>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#include <psapi.h>
#include <tlhelp32.h>

#include "core.hpp"

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::uint64_t MIN_RAM_MB = 7680;
constexpr std::uint64_t GPU_MIN_VRAM_MB = 3500;
constexpr unsigned CPU_MIN_THREADS = 8;
constexpr unsigned WHISPER_MAX_THREADS = 8;
constexpr std::size_t REPEAT_KEEP = 2;
constexpr std::size_t REPEAT_MAX_BYTES = 40;
constexpr std::size_t LOOP_MAX_PERIOD = 4;
constexpr std::size_t LOOP_LONG_WORDS = 8, LOOP_MEDIUM_WORDS = 4;
constexpr std::size_t LOOP_LONG_CYCLES = 3, LOOP_MEDIUM_CYCLES = 6, LOOP_SHORT_CYCLES = 8, LOOP_SHORT_TEXT_CYCLES = 12;
constexpr std::size_t LOOP_ONE_WORD_CYCLES = 12;
constexpr long long LOOP_MAX_GAP_MS = 2000, LOOP_BEAT_MS = 20;
constexpr long long LOOP_LETTERS_PER_SEC = 30, READ_LETTERS_PER_SEC = 15;
constexpr std::size_t GIBBERISH_MIN_LETTERS = 4;
constexpr std::size_t GIBBERISH_SHARE_NUM = 3, GIBBERISH_SHARE_DEN = 5;
constexpr std::size_t GIBBERISH_RUN = 5;
constexpr double STRETCHED_MIN_SEC = 20;
constexpr std::size_t STRETCHED_MAX_WORDS = 5;
constexpr long long STRETCHED_PAIR_MS = 15000;
constexpr long long WHISPER_WINDOW_MS = 29900, LATE_PHRASE_MS = 5000, DIALOGUE_GAP_MS = 2000;
constexpr std::size_t UNSPACED_LETTERS_PER_WORD = 3;
constexpr std::size_t NOISE_MIN_CUES = 10;
constexpr std::size_t NOISE_PERCENT = 75;
constexpr long long SPEECH_MIN_CUE_MS = 1000;
constexpr long long LATE_CUE_MIN_MS = 200;
constexpr std::size_t TIMING_CHARS = 29;
constexpr std::uintmax_t MIN_PART_WAV_BYTES = 44 + 16000;
// Whisper takes the language from one 30 s window. The share of speech that decides is a first, experimental value.
constexpr long long LANG_SAMPLE_MS = 30000;
constexpr long long LANG_DOMINANT_PERCENT = 60;
constexpr double LANG_MIN_CONFIDENCE = 0.5;
constexpr std::size_t LANG_MIN_SAMPLES = 3, LANG_MAX_SAMPLES = 5;
constexpr long long LANG_SAMPLE_EVERY_MS = 5 * 60000, LANG_MIN_REGION_MS = 60000;
constexpr int LANG_ROUNDS = 2;
constexpr long long LANG_MIN_SPEECH_MS = 1000, LANG_MAX_GAP_MS = 1000, LANG_MAX_LETTERS_PER_SEC = 30;
constexpr long long LEVEL_MS = 20;
constexpr float LEVEL_RISE_DB = 6, SILENCE_BELOW_PEAK_DB = 50;
// A stopped run loses the batch in progress, so videos are only grouped up to about 35 minutes of audio.
constexpr std::size_t BATCH_MAX_FILES = 16;
constexpr std::uintmax_t BATCH_MAX_BYTES = 64u << 20;
constexpr std::uint64_t VRAM_RESERVE_MB = 384;
// It normally answers within a second, but can hang when the driver has a problem.
constexpr unsigned NVIDIA_SMI_TIMEOUT_MS = 10000;
constexpr double VRAM_MAX_MB = 1u << 24;
constexpr int LETTER_UNITS = 3, CJK_UNITS = 7;
constexpr int LINE_UNITS = 42 * LETTER_UNITS;
constexpr int CUE_UNITS = 2 * LINE_UNITS;
constexpr int OLLAMA_PORT = 11434;
constexpr int OLLAMA_TIMEOUT_SEC = 600, OLLAMA_STATUS_SEC = 5;
constexpr unsigned VERSION_TIMEOUT_MS = 10000;
constexpr std::size_t OLLAMA_MAX_RESPONSE = 16u << 20;
// Waits before the second and the third try of a line.
constexpr int OLLAMA_RETRY_SEC[] = {1, 4};
// What Ollama already translated of a video, kept until its translation is finished: <hash>.<code>.partial.
constexpr const char* PARTIAL_EXT = ".partial";
constexpr std::size_t PARTIAL_EVERY = 20;
constexpr std::string_view SOURCE_HEADER = "Source-SHA256: ";
constexpr std::string_view MARKER_BLOCK = "NOTE LocalReel-Whisper-Version: ";
constexpr std::string_view MARKER_HINT = "localreel-whisper";
constexpr auto WATCH_INTERVAL = std::chrono::milliseconds(20);
constexpr const char* PIN_FILE = "languages.json";
// What ID.orig.skip holds when the language check found no speech. An empty file means that Whisper ran and gave no usable line.
constexpr std::string_view SKIP_NO_LANGUAGE = "no language\n";
constexpr const char* CHOOSE_LANGUAGE = "If someone talks in it, choose the spoken language in Source language (--lang)";
constexpr const char* EXPORT_DIR = "subtitles-export";
constexpr const char* LOCK_BUSY =
    "[ERROR] Another scan, restore or sub is running in this folder. Wait for it to finish or stop it, then start sub again.\n";
constexpr const char* UNDO_DIR = "undo";
constexpr const char* STAGE_EXT = ".stage";
constexpr const char* SNAPSHOT_EXT = ".snap";
constexpr const char* JOURNAL_EXT = ".undo";
constexpr const char* FIX_RECORD = "LOCALREEL-FIX 1";
constexpr const char* UNDO_RECORD = "LOCALREEL-UNDO 1";
constexpr const char* REGEN_DIR = "regen";
constexpr const char* TX_EXT = ".tx";
constexpr const char* BATCH_FILE = "batch";
constexpr const char* BATCH_RECORD = "LOCALREEL-REGEN 1";
constexpr const char* TX_RECORD = "LOCALREEL-TX 1";
// Every copy ends in .bak: the folder picker of the page takes any <hash>.<code>.vtt below .thumbnails for an active track.
constexpr const char* BACKUP_EXT = ".bak";
constexpr const char* PRE_EXT = ".pre.bak";
constexpr const char* NEW_EXT = ".new.bak";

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
#endif
constexpr const char* CLI_NAME = "whisper-cli.exe";
constexpr const char* WHISPER_DLL = "whisper.dll";
constexpr const char* BUILD_DIR = "Release";
// ggml loads the CUDA library and the ggml-cpu one that fits the processor at run time, so no import table names them.
constexpr const char* LIBRARIES[] = {
    WHISPER_DLL, "ggml.dll", "ggml-base.dll", "ggml-cpu-x64.dll", "ggml-cpu-sse42.dll", "ggml-cpu-sandybridge.dll",
    "ggml-cpu-haswell.dll", "ggml-cpu-alderlake.dll", "ggml-cpu-skylakex.dll", "ggml-cpu-cannonlake.dll",
    "ggml-cpu-cascadelake.dll", "ggml-cpu-icelake.dll"};
constexpr const char* CUDA_LIBRARIES[] = {"ggml-cuda.dll", "cudart64_12.dll", "cublas64_12.dll", "cublasLt64_12.dll"};

struct FilePin {
  std::uint64_t size;
  std::uint32_t crc;
};
constexpr std::size_t N_PINS = std::size(LIBRARIES) + 1;
// From the ZIP indexes of the two b5907 builds above, in the order of LIBRARIES and then CLI_NAME. A new build needs new values.
constexpr FilePin CPU_PINS[N_PINS] = {
    {1315840, 0x7D414407}, {62464, 0xDE6181C1},   {730112, 0xA2B4B71B},  {859136, 0x28E7C97F},  {854016, 0xBE2EDFCD},
    {1051136, 0xEE6DC9DB}, {1021952, 0xC3163CA1}, {1020928, 0x55FCB49A}, {1064448, 0x08967B7D}, {1064448, 0x4C8B8824},
    {1069056, 0xF892731D}, {1069056, 0xE7600229}, {500736, 0x5C169E45}};
constexpr FilePin CUDA_PINS[N_PINS] = {
    {1313792, 0xD5FDAFFF}, {60416, 0xAC3611E3},  {698880, 0x27090228},  {844288, 0xB1822522},  {843264, 0x352CC12C},
    {1005056, 0x847F8C5F}, {984576, 0x6D2D7B36}, {983552, 0xB6CC8790},  {1028608, 0x07260E71}, {1028608, 0xC2EFE26F},
    {1029632, 0xE4E00E0A}, {1029632, 0x53F38903}, {491008, 0xC9EA4F66}};
constexpr std::uint64_t CUDA_LIBRARY_SIZE = 681573376;

struct WhisperModel {
  const char* name;
  std::uint64_t minVramMB, minRamMB, gpuMB;
  bool translates, autoPick;
  const char* dtw;
  Download file;
};

constexpr WhisperModel MODELS[] = {
    {"small", 0, 0, 1113, true, true, "small",
     {"Whisper model ggml-small.bin",
      "https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-small.bin",
      487601967, "1be3a9b2063867b937e64e2ec7483364a79917e157fa98c5d94b5c1fffea987b"}},
    {"medium", 3500, 15360, 1579, true, true, "medium",
     {"Whisper model ggml-medium-q5_0.bin",
      "https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-medium-q5_0.bin",
      539212467, "19fea4b380c3a618ec4723c3eef2eb785ffba0d0538cf43f8f235e7b3b34220f"}},
    {"large-v3", 4000, 15360, 2847, true, false, "large.v3",
     {"Whisper model ggml-large-v3-q5_0.bin",
      "https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-large-v3-q5_0.bin",
      1081140203, "d75795ecff3f83b5faa89d1900604ad8c780abd5739fae406de19f23ecd98ad1"}},
    {"large-v3-turbo", 3800, 15360, 1221, false, true, "large.v3.turbo",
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

bool parse_vram(const std::string& field, double& mb) {
  return parse_double(field, mb) && mb >= 0 && mb < VRAM_MAX_MB;
}

// Reads the GPU with the most VRAM. whisper-cli gets no device option, so on a PC with several GPUs it may run on another one.
void query_gpu(SubStatus& s) {
  fs::path smi = os::find_program({}, "nvidia-smi");
  // Normal on a PC without an NVIDIA GPU, so this is not a gpuProblem; print_status shows it.
  if (smi.empty()) return;
  os::RunResult r = os::run({u8s(smi), "--query-gpu=memory.total,memory.free,driver_version,name", "--format=csv,noheader,nounits"},
                            os::Capture::Stdout, {}, NVIDIA_SMI_TIMEOUT_MS);
  if (r.timedOut) {
    s.gpuProblem = "nvidia-smi did not answer within " + std::to_string(NVIDIA_SMI_TIMEOUT_MS / 1000) + " s";
    return;
  }
  if (r.code != 0) {
    s.gpuProblem = "nvidia-smi failed (exit code " + std::to_string(r.code) + ")";
    return;
  }
  std::size_t pos = 0;
  while (pos < r.out.size()) {
    std::size_t eol = r.out.find('\n', pos);
    if (eol == std::string::npos) eol = r.out.size();
    std::string line = r.out.substr(pos, eol - pos);
    pos = eol + 1;
    std::size_t c1 = line.find(','), c2 = line.find(',', c1 + 1), c3 = line.find(',', c2 + 1);
    double total = 0, free = 0;
    if (c1 == std::string::npos || c2 == std::string::npos || c3 == std::string::npos || !parse_vram(line.substr(0, c1), total) ||
        std::uint64_t(total) <= s.vramMB)
      continue;
    s.vramMB = std::uint64_t(total);
    s.vramFreeMB = parse_vram(line.substr(c1 + 1, c2 - c1 - 1), free) && free <= total ? std::int64_t(free) : -1;
    s.driver = clean_inline(line.substr(c2 + 1, c3 - c2 - 1));
    s.gpu = clean_inline(line.substr(c3 + 1));
  }
  if (!s.vramMB) s.gpuProblem = "nvidia-smi reported no valid VRAM size";
  else if (s.vramFreeMB < 0) s.gpuProblem = "nvidia-smi reported no valid free VRAM";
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
    s.models.push_back({m.name, file, m.translates, supported, installed, m.file.size});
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

int ollama_http(const char* method, const char* path, const std::string& body, std::string& out, int timeoutSec = OLLAMA_TIMEOUT_SEC) {
  out.clear();
  os::sock_t s = os::connect_loopback(OLLAMA_PORT, timeoutSec);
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
  long long speechMs = -1, dtwMs = -1;
  std::size_t raw = 0;
  long long speechEndMs = -1;
};

struct Vtt {
  std::string lang;
  std::vector<Cue> cues;
  std::string sourceSha, whisper;
  bool markerOk = true;
};

bool is_release(std::string_view s) {
  for (int part = 1;; part++) {
    std::size_t n = std::min(s.find_first_not_of("0123456789"), s.size());
    if (n == 0 || n > 5 || (n > 1 && s[0] == '0')) return false;
    s.remove_prefix(n);
    if (part == 3) return s.empty();
    if (!s.starts_with('.')) return false;
    s.remove_prefix(1);
  }
}

// Both versions passed is_release, so only the numbers are left to compare.
std::array<unsigned long, 3> release_numbers(const std::string& s) {
  std::size_t minor = s.find('.') + 1, patch = s.find('.', minor) + 1;
  return {std::stoul(s), std::stoul(s.substr(minor)), std::stoul(s.substr(patch))};
}

// A digit in the shape is the highest digit allowed at that place.
bool take_shape(std::string_view& s, std::string_view shape) {
  std::string_view t = s.substr(std::min(s.find_first_not_of(" \t"), s.size()));
  if (t.size() < shape.size()) return false;
  for (std::size_t i = 0; i < shape.size(); i++)
    if (shape[i] >= '0' && shape[i] <= '9' ? t[i] < '0' || t[i] > shape[i] : t[i] != shape[i]) return false;
  s = t.substr(shape.size());
  return true;
}

bool take_time(std::string_view& s) {
  if (take_shape(s, "59:59.999")) return true;
  if (!take_shape(s, "99")) return false;
  s.remove_prefix(std::min(s.find_first_not_of("0123456789"), s.size()));
  return s.starts_with(':') && take_shape(s, ":59:59.999");
}

bool is_timing(std::string_view line) {
  return take_time(line) && take_shape(line, "-->") && take_time(line);
}

// Start of the first cue block, with its identifier. A NOTE line on top of a timing line is a comment that lost its
// blank line, not an identifier, so a marker glued to the cue is still seen.
std::size_t first_cue(const std::string& s) {
  std::string_view above;
  std::size_t lines = 0;
  for (std::size_t at = 0, end; at < s.size(); at = end + 1) {
    end = std::min(s.find('\n', at), s.size());
    std::string_view line = std::string_view(s).substr(at, end - at);
    if (is_timing(line)) {
      bool id = lines == 1 && above.data() != s.data() && above != "NOTE" && !above.starts_with("NOTE ") && !above.starts_with("NOTE\t");
      return id ? at - above.size() - 1 : at;
    }
    lines = line.empty() ? 0 : lines + 1;
    above = line;
  }
  return s.size();
}

// Returns false for a damaged, second or misplaced marker, so nobody takes a guess for the recorded version.
// Only the part before the first cue counts, because a cue and its identifier may say anything.
bool read_marker(const std::string& s, std::string& version) {
  std::string low = lower_ascii(s.substr(0, first_cue(s)));
  std::size_t hint = low.find(MARKER_HINT);
  if (hint == std::string::npos) return true;
  std::size_t at = s.find("\n\n" + std::string(MARKER_BLOCK));
  if (at == std::string::npos || hint < at) return false;
  at += 2 + MARKER_BLOCK.size();
  if (low.find(MARKER_HINT, at) != std::string::npos) return false;
  std::string_view block = std::string_view(s).substr(at, s.find("\n\n", at) - at);
  if (block.ends_with('\n')) block.remove_suffix(1);
  if (!is_release(block)) return false;
  version = std::string(block);
  return true;
}

bool parse_vtt(const std::string& data, Vtt& v) {
  std::string s;
  s.reserve(data.size());
  for (char c : data)
    if (c != '\r') s += c;
  if (s.compare(0, 6, "WEBVTT") != 0) return false;
  v = Vtt{};
  v.markerOk = read_marker(s, v.whisper);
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
  if (!v.sourceSha.empty()) o += std::string(SOURCE_HEADER) + v.sourceSha + "\n";
  o += "\n";
  if (!v.whisper.empty()) o += std::string(MARKER_BLOCK) + v.whisper + "\n\n";
  for (const Cue& c : v.cues)
    if (!c.text.empty()) o += c.timing + "\n" + vtt_escape(c.text) + "\n\n";
  return o;
}

std::string source_header(std::string_view data) {
  if (!data.starts_with("WEBVTT")) throw std::runtime_error("the file is not WebVTT");
  while (!data.empty()) {
    std::size_t nl = data.find('\n');
    std::string_view line = data.substr(0, nl);
    if (line.ends_with('\r')) line.remove_suffix(1);
    if (line.empty()) break;
    if (line.starts_with(SOURCE_HEADER)) {
      line.remove_prefix(SOURCE_HEADER.size());
      if (line.size() != 64 || line.find_first_not_of("0123456789abcdef") != std::string_view::npos)
        throw std::runtime_error("its source fingerprint is not a SHA-256");
      return std::string(line);
    }
    data.remove_prefix(nl == std::string_view::npos ? data.size() : nl + 1);
  }
  return {};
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
  if (t.size() < TIMING_CHARS || !parse_double(t.substr(0, 2), h1) || !parse_double(t.substr(3, 2), m1) ||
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

// One word said twice with a long time between is made up like any other stretched phrase. A longer row can be singing or a real sound.
bool stretched_pair(const Cue& c) {
  return c.speechMs >= 0 && c.speechEndMs - c.speechMs >= STRETCHED_PAIR_MS && letter_words(c.text).size() == 2;
}

bool stretched_phrase(const Cue& c) {
  return !in_parentheses(c.text) && cue_seconds(c) >= STRETCHED_MIN_SEC && word_count(c.text) <= STRETCHED_MAX_WORDS &&
         (!repeated_syllable(c.text) || stretched_pair(c));
}

// Whisper also lets a real phrase begin in the silence before it. Then its words come at the very end and the next word is spoken
// right after them, measured from word to word because the lines themselves often touch. A made-up phrase fills the whole window of
// 30 s, stands alone or is a copy of the next one.
bool late_phrase(const Cue& c, const Cue& next) {
  long long start = 0, end = 0;
  return c.speechMs >= 0 && cue_times(c, start, end) && end - start < WHISPER_WINDOW_MS && c.speechMs < end &&
         end - c.speechMs <= LATE_PHRASE_MS && next.speechMs >= 0 && next.speechMs - c.speechEndMs <= DIALOGUE_GAP_MS &&
         !stretched_phrase(next) && repeat_key(c.text) != repeat_key(next.text);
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

// A cue whose speech starts after its own end moves to the speech and ends at the next cue at the latest. Cues that get less
// than LATE_CUE_MIN_MS there share the free time before the next cue instead. No start moves back, so the order holds.
void move_to_speech(std::vector<Cue>& cues, long long audioEnd = std::numeric_limits<long long>::max()) {
  struct Slot {
    Cue* cue;
    long long raw, start, end;
    bool crowded = false;
  };
  std::vector<Slot> slots;
  for (Cue& c : cues) {
    long long start = 0, end = 0;
    if (cue_times(c, start, end)) slots.push_back({&c, start, start, end});
  }
  long long next = audioEnd;
  for (std::size_t i = slots.size(); i-- > 0;) {
    Slot& s = slots[i];
    long long speech = s.cue->speechMs;
    if (speech >= s.end) {
      long long at = std::min(speech, next - LATE_CUE_MIN_MS);
      s.crowded = at < speech;
      if (at >= s.raw) {
        s.end = std::min(next, at + std::max(s.end - s.raw, LATE_CUE_MIN_MS));
        s.start = at;
      }
    } else if (speech > s.start) {
      s.start = std::min(speech, std::max(s.start, s.end - SPEECH_MIN_CUE_MS));
    }
    next = s.start;
  }
  std::size_t crowded = 0;
  for (std::size_t i = 0, e; i < slots.size(); i = e + 1) {
    for (e = i; e < slots.size() && slots[e].crowded;) e++;
    if (e == i) continue;
    crowded += e - i;
    long long to = e < slots.size() ? slots[e].start : audioEnd;
    long long each = std::min(SPEECH_MIN_CUE_MS, (to - (i ? slots[i - 1].end : 0)) / (long long)(e - i));
    if (each < LATE_CUE_MIN_MS || slots[e - 1].raw >= to) continue;
    for (std::size_t k = e; k-- > i; to = slots[k].start) {
      slots[k].start = std::max(slots[k].raw, to - each);
      slots[k].end = to;
    }
  }
  for (const Slot& s : slots) s.cue->timing = timestamp(s.start) + " --> " + timestamp(s.end);
  if (crowded) std::printf("  kept %zu cues before their speech, the next cue leaves no room\n", crowded);
}

struct Word {
  std::string key;
  std::size_t b, e;
};

// Runs of letters and digits. An apostrophe between two of them does not end the word.
std::vector<Word> spoken_words(const std::string& text) {
  std::vector<Word> words;
  bool inside = false;
  for (std::size_t p = 0; p < text.size();) {
    std::size_t at = p;
    std::uint32_t cp = next_codepoint(text, p);
    if (letter_or_digit(cp)) {
      if (!inside) words.push_back({{}, at, at});
      words.back().e = p;
      inside = true;
    } else if (!inside || words.back().e != at || (cp != '\'' && cp != 0x2019)) {
      inside = false;
    }
  }
  for (Word& w : words) w.key = replace_all(lower_ascii(text.substr(w.b, w.e - w.b)), "\u2019", "'");
  return words;
}

std::size_t unspaced_letters(const std::string& text) {
  std::size_t n = 0;
  for (std::size_t p = 0; p < text.size();) n += unspaced_script(next_codepoint(text, p));
  return n;
}

std::size_t spoken_word_count(const std::string& text) {
  std::size_t words = 0, unspaced = 0;
  for (const Word& w : spoken_words(text)) {
    std::size_t n = unspaced_letters(w.key);
    unspaced += n;
    if (!n) words++;
  }
  return words + (unspaced + UNSPACED_LETTERS_PER_WORD - 1) / UNSPACED_LETTERS_PER_WORD;
}

std::size_t loop_cycles(std::size_t words, std::size_t shortCycles) {
  if (words >= LOOP_LONG_WORDS) return LOOP_LONG_CYCLES;
  if (words >= LOOP_MEDIUM_WORDS) return LOOP_MEDIUM_CYCLES;
  return words >= 2 ? shortCycles : LOOP_ONE_WORD_CYCLES;
}

struct LoopCue {
  std::string key;
  long long start = 0, end = 0;
  bool timed = false, oneWord = false;

  long long ms() const { return end - start; }
};

// The most cycles in a row in which every cue lasts as long as its copy in the cycle before.
std::size_t steady_cycles(const LoopCue* c, std::size_t period, std::size_t cycles) {
  std::size_t best = 1;
  for (std::size_t k = 1, run = 1; k < cycles; k++) {
    bool same = true;
    for (const LoopCue* x = c + k * period; x < c + (k + 1) * period; x++)
      same = same && std::llabs(x->ms() - (x - period)->ms()) <= LOOP_BEAT_MS;
    run = same ? run + 1 : 1;
    best = std::max(best, run);
  }
  return best;
}

bool too_fast(const Cue& c, long long ms) {
  long long letters = (long long)cue_letters(c).size() * 1000;
  return letters > LOOP_LETTERS_PER_SEC * ms || (c.dtwMs >= 0 && letters > LOOP_LETTERS_PER_SEC * c.dtwMs);
}

// Why a run of 3 or more cycles stays, or nothing when it is a loop. People repeat themselves too, so one sign is not enough.
std::string loop_doubt(const Cue* cues, const LoopCue* c, std::size_t count, std::size_t period) {
  std::size_t cycles = count / period, words = 0;
  for (std::size_t i = 0; i < period; i++) words = std::max(words, spoken_word_count(cues[i].text));
  std::size_t need = loop_cycles(words, LOOP_SHORT_CYCLES);
  if (cycles < need) return std::to_string(words) + (words == 1 ? " word needs " : " words need ") + std::to_string(need) + " cycles";
  long long gap = 0;
  for (std::size_t i = 1; i < count; i++) gap = std::max(gap, c[i].start - c[i - 1].end);
  if (gap > LOOP_MAX_GAP_MS) return "gap of " + std::to_string(gap) + " ms";
  if (steady_cycles(c, period, cycles) < need) return "durations differ";
  if (period > 1 && cycles < LOOP_MEDIUM_CYCLES)
    for (std::size_t i = 0; i < period * cycles; i++)
      if (spoken_word_count(cues[i].text) >= LOOP_LONG_WORDS && !too_fast(cues[i], c[i].ms())) return "slow enough for real dialogue";
  return {};
}

// Whether a pattern is itself made of a shorter one. same(k, d) compares item k of the pattern with item k - d.
template <class Same>
bool has_shorter_period(std::size_t period, Same same) {
  for (std::size_t d = 1; d <= period / 2; d++) {
    if (period % d) continue;
    std::size_t k = d;
    while (k < period && same(k, d)) k++;
    if (k == period) return true;
  }
  return false;
}

std::string raw_span(long long startMs, long long endMs) { return timestamp(startMs) + " - " + timestamp(endMs); }

// Keeps the first cycle of cues that Whisper repeated in a loop. Returns the number of loops.
std::size_t drop_loops(std::vector<Cue>& cues, long long offsetMs) {
  std::size_t n = cues.size(), loops = 0;
  std::vector<LoopCue> c(n);
  for (std::size_t i = 0; i < n; i++) {
    c[i].key = repeat_key(cues[i].text);
    c[i].timed = cue_times(cues[i], c[i].start, c[i].end);
    c[i].oneWord = spoken_word_count(cues[i].text) == 1;
  }
  auto copy = [&](std::size_t i, std::size_t period) {
    return i < n && c[i].timed && c[i - period].timed && c[i].key == c[i - period].key;
  };
  // Single words come back in real talk, so a run of them also ends where the length changes or a long pause comes.
  auto continues = [&](std::size_t i, std::size_t period) {
    if (!copy(i, period)) return false;
    if (!std::all_of(&c[i - period], &c[i], [](const LoopCue& x) { return x.oneWord; })) return true;
    return std::llabs(c[i].ms() - c[i - period].ms()) <= LOOP_BEAT_MS && c[i].start - c[i - 1].end <= LOOP_MAX_GAP_MS;
  };
  std::vector<Cue> kept;
  for (std::size_t i = 0, from = 0; i < n;) {
    std::size_t next = i + 1, keep = 1;
    for (std::size_t period = 1; period <= LOOP_MAX_PERIOD; period++) {
      if (i > from && continues(i - 1 + period, period)) continue;
      std::size_t end = i + period;
      while (continues(end, period)) end++;
      std::size_t cycles = (end - i) / period;
      if (cycles < LOOP_LONG_CYCLES || has_shorter_period(period, [&](std::size_t k, std::size_t d) { return copy(i + k, d); })) continue;
      std::string doubt = loop_doubt(&cues[i], &c[i], end - i, period);
      if (!doubt.empty()) {
        std::printf("  repeat kept: raw cues %zu-%zu, %s, period %zu, %zu cycles, %s\n", cues[i].raw, cues[end - 1].raw,
                    raw_span(offsetMs + c[i].start, offsetMs + c[end - 1].end).c_str(), period, cycles, doubt.c_str());
        continue;
      }
      std::printf("  loop removed: raw cues %zu-%zu, %s, period %zu, cycles 2-%zu of %zu%s, same text, equal durations%s\n",
                  cues[i + period].raw, cues[end - 1].raw,
                  raw_span(offsetMs + c[i + period].start, offsetMs + c[end - 1].end).c_str(), period, cycles, cycles,
                  (end - i) % period ? " and a partial cycle" : "",
                  period > 1 && cycles < LOOP_MEDIUM_CYCLES ? ", too fast to be spoken" : "");
      loops++;
      keep = period;
      next = from = end;
      break;
    }
    for (std::size_t k = i; k < i + keep; k++) {
      // Whisper can end a repeated line with a copy of no duration, which no player shows.
      if (k && c[k].timed && c[k].ms() <= 0 && c[k].key == c[k - 1].key) {
        std::printf("  repeat removed: raw cue %zu, %s, same text as the cue before, no duration\n", cues[k].raw,
                    raw_span(offsetMs + c[k].start, offsetMs + c[k].end).c_str());
        continue;
      }
      kept.push_back(std::move(cues[k]));
    }
    i = next;
  }
  cues = std::move(kept);
  return loops;
}

struct TextLoop {
  std::size_t at, unit, cycles, end;
};

bool find_text_loop(const std::vector<Word>& w, std::size_t from, TextLoop& loop) {
  for (std::size_t i = from; i < w.size(); i++)
    for (std::size_t unit = 2; i + LOOP_LONG_CYCLES * unit <= w.size(); unit++) {
      std::size_t end = i + unit;
      while (end < w.size() && w[end].key == w[end - unit].key) end++;
      std::size_t cycles = (end - i) / unit;
      if (cycles < loop_cycles(unit, LOOP_SHORT_TEXT_CYCLES) ||
          has_shorter_period(unit, [&](std::size_t k, std::size_t d) { return w[i + k].key == w[i + k - d].key; }))
        continue;
      loop = {i, unit, cycles, end};
      return true;
    }
  return false;
}

// Punctuation and a space after the word. The space tells it from the point in 3.5.
bool ends_clause(const std::string& text, const Word& word, const Word& next) {
  std::string gap = text.substr(word.e, next.b - word.e);
  return gap.find_first_of(" \t\n") != std::string::npos &&
         (gap.find_first_of(".,!?;:") != std::string::npos || gap.find("\u2026") != std::string::npos);
}

// Shortens a phrase that one cue repeats in a loop to its first cycle. Text after the loop stays.
bool cut_text_loops(Cue& c, long long offsetMs) {
  long long start = 0, end = 0;
  if (!cue_times(c, start, end)) return false;
  const std::string original = c.text;
  const bool spaced = !unspaced_letters(original);
  const std::string span = raw_span(offsetMs + start, offsetMs + end);
  std::vector<Word> words = spoken_words(c.text);
  TextLoop loop{};
  for (std::size_t from = 0; find_text_loop(words, from, loop);) {
    std::size_t last = loop.at + loop.unit, limit = last + loop.unit;
    while (last <= limit && !ends_clause(c.text, words[last - 1], words[last])) last++;
    if (!spaced || last > limit) {
      std::printf("  loop not cut: raw cue %zu, %s, period %zu words, %zu cycles, %s\n", c.raw, span.c_str(), loop.unit, loop.cycles,
                  spaced ? "no punctuation shows where the first cycle ends" : "script without spaces");
      from = loop.end;
      continue;
    }
    std::size_t total = words.size();
    std::string rest = "text after the loop stays";
    if (loop.end < total) {
      std::size_t resume = last + (loop.end - last) / loop.unit * loop.unit;
      c.text = c.text.substr(0, words[last - 1].e) + c.text.substr(words[resume - 1].e);
    } else {
      c.text.resize(c.text.find_first_of(" \t\n", words[last - 1].e));
      c.text.resize(c.text.find_last_not_of(",;:") + 1);
      long long share = (end - start) * (long long)read_glyphs(c.text).cp.size() / (long long)read_glyphs(original).cp.size();
      long long readable = (long long)cue_letters(c).size() * 1000 / READ_LETTERS_PER_SEC;
      long long cutEnd = std::min(end, start + std::max(share, readable));
      c.timing = timestamp(start) + " --> " + timestamp(cutEnd);
      rest = "new end " + timestamp(offsetMs + cutEnd);
    }
    words = spoken_words(c.text);
    std::printf("  loop cut: raw cue %zu, %s, period %zu words, cycles 2-%zu of %zu, %zu of %zu words removed, same words in one cue, %s\n",
                c.raw, span.c_str(), loop.unit, loop.cycles, loop.cycles, total - words.size(), total, rest.c_str());
  }
  return c.text != original;
}

struct NoiseCount {
  std::size_t total, removed, vocal;
};

NoiseCount drop_bad_cues(Vtt& v, long long offsetMs = 0) {
  auto drop = [&v](bool (*bad)(const Cue&)) {
    std::size_t before = v.cues.size();
    v.cues.erase(std::remove_if(v.cues.begin(), v.cues.end(), bad), v.cues.end());
    return before - v.cues.size();
  };
  for (std::size_t i = 0; i < v.cues.size(); i++) v.cues[i].raw = i + 1;
  drop([](const Cue& c) { return c.text.empty(); });
  std::size_t total = v.cues.size();
  std::size_t marks = drop(no_letter_or_digit);
  std::size_t junk = drop(gibberish);
  std::size_t tags = drop(tags_only);
  std::size_t stretched = v.cues.size();
  std::vector<Cue> kept;
  for (std::size_t i = 0; i < v.cues.size(); i++)
    if (!stretched_phrase(v.cues[i]) || (i + 1 < v.cues.size() && late_phrase(v.cues[i], v.cues[i + 1]))) kept.push_back(v.cues[i]);
  v.cues = std::move(kept);
  stretched -= v.cues.size();
  if (marks) std::printf("  removed %zu cues without letters or digits\n", marks);
  if (junk) std::printf("  removed %zu gibberish cues\n", junk);
  if (tags) std::printf("  removed %zu cues with only [tags] or *tags*\n", tags);
  if (stretched) std::printf("  removed %zu short phrases lasting %.0f s or more\n", stretched, STRETCHED_MIN_SEC);

  // NOISE_PERCENT was set with the third and later copies of a short line as noise, so they count here although they stay.
  NoiseCount noise{total, total - v.cues.size(), 0};
  std::string last;
  std::size_t run = 0;
  for (const Cue& c : v.cues) {
    std::string k = repeat_key(c.text);
    run = k == last ? run + 1 : 1;
    last = std::move(k);
    if (run > REPEAT_KEEP && last.size() <= REPEAT_MAX_BYTES) noise.removed++;
    else if (repeated_syllable(c.text) && !dominant_letter(cue_letters(c))) noise.vocal++;
  }

  std::size_t before = v.cues.size(), loops = drop_loops(v.cues, offsetMs), cut = 0;
  std::size_t repeats = before - v.cues.size();
  for (Cue& c : v.cues) cut += cut_text_loops(c, offsetMs);
  if (repeats || cut) std::printf("  removed %zu repeated cues (%zu loops), cut %zu cues with a loop inside\n", repeats, loops, cut);
  return noise;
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

// The first cue that breaks the times of a track. mediaMs is 0 when the length of the media is unknown.
std::string time_fault(const std::vector<Cue>& cues, long long mediaMs) {
  long long lastStart = 0, lastEnd = 0;
  for (std::size_t i = 0; i < cues.size(); i++) {
    long long start = 0, end = 0;
    if (!cue_times(cues[i], start, end)) continue;
    const char* why = start > end                    ? "ends before it starts"
                      : start == end                 ? "has no duration"
                      : start < lastStart            ? "starts before the cue in front of it"
                      : start < lastEnd              ? "overlaps the cue in front of it"
                      : mediaMs > 0 && end > mediaMs ? "runs past the end of the media"
                                                     : nullptr;
    if (why) return "cue " + std::to_string(i + 1) + ", " + raw_span(start, end) + ", " + why;
    lastStart = start;
    lastEnd = end;
  }
  return {};
}

struct TimeCheck {
  std::size_t repaired = 0, removed = 0, reversed = 0, backward = 0;
};

struct TimedCue {
  std::size_t at;
  long long start, end;
  bool repaired = false, removed = false;
};

// Marks the fewest cues whose removal leaves starts that never go back. Of two equal choices the earlier cue stays.
void mark_backward(std::vector<TimedCue>& cues) {
  constexpr std::size_t NONE = std::numeric_limits<std::size_t>::max();
  std::vector<std::size_t> heads, next(cues.size(), NONE);
  for (std::size_t i = cues.size(); i-- > 0;) {
    auto h = std::partition_point(heads.begin(), heads.end(), [&](std::size_t k) { return cues[k].start >= cues[i].start; });
    if (h != heads.begin()) next[i] = *(h - 1);
    if (h == heads.end()) heads.push_back(i);
    else *h = i;
  }
  for (TimedCue& c : cues) c.removed = true;
  for (std::size_t i = heads.empty() ? NONE : heads.back(); i != NONE; i = next[i]) cues[i].removed = false;
}

// Repairs the times that Whisper or an older version left wrong. The order of the cues never changes. A time that cannot be read
// stays, because it can be a valid short form that somebody typed.
TimeCheck check_times(std::vector<Cue>& cues, long long mediaMs, const char* track) {
  TimeCheck t;
  std::vector<TimedCue> timed;
  std::vector<bool> gone(cues.size());
  for (std::size_t i = 0; i < cues.size(); i++) {
    long long start = 0, end = 0;
    if (cue_times(cues[i], start, end)) timed.push_back({i, start, end});
  }
  const std::size_t unread = cues.size() - timed.size();
  auto note = [&](const TimedCue& c, const std::string& what) {
    std::printf("  time check of %s: cue %zu, %s, %s\n", track, c.at + 1, raw_span(c.start, c.end).c_str(), what.c_str());
  };
  auto remove = [&](TimedCue& c, const std::string& why) {
    note(c, "removed, " + why);
    c.removed = true;
  };
  auto set_end = [&](TimedCue& c, long long end, const char* why) {
    note(c, "new end " + timestamp(end) + ", " + why);
    c.end = end;
    c.repaired = true;
  };
  auto sweep = [&] {
    for (const TimedCue& c : timed)
      if (c.removed) gone[c.at] = true;
    std::erase_if(timed, [](const TimedCue& c) { return c.removed; });
  };

  for (std::size_t i = 0; i < timed.size(); i++) {
    t.reversed += timed[i].start > timed[i].end;
    if (!i || timed[i].start >= timed[i - 1].start) continue;
    t.backward++;
    note(timed[i], "starts before cue " + std::to_string(timed[i - 1].at + 1));
  }
  for (TimedCue& c : timed) {
    if (mediaMs > 0 && c.start >= mediaMs) remove(c, "starts after the end of the media");
    else if (c.start > c.end) remove(c, "ends before it starts");
    else if (mediaMs > 0 && c.end > mediaMs) set_end(c, mediaMs, "the media ends there");
  }
  sweep();
  mark_backward(timed);
  for (TimedCue& c : timed)
    if (c.removed) remove(c, "out of order");
  sweep();
  for (std::size_t i = 1; i < timed.size(); i++)
    if (timed[i - 1].end > timed[i].start) set_end(timed[i - 1], timed[i].start, "overlaps the next cue");
  long long next = mediaMs > 0 ? mediaMs : std::numeric_limits<long long>::max();
  for (std::size_t i = timed.size(); i-- > 0;) {
    TimedCue& c = timed[i];
    if (c.start == c.end) {
      long long room = next - c.start;
      if (room < LATE_CUE_MIN_MS) {
        remove(c, "no duration and only " + std::to_string(room) + " ms free");
        continue;
      }
      set_end(c, c.start + std::min(room, SPEECH_MIN_CUE_MS), "it had no duration");
    }
    next = c.start;
  }
  sweep();

  for (const TimedCue& c : timed) {
    if (!c.repaired) continue;
    cues[c.at].timing.replace(0, TIMING_CHARS, timestamp(c.start) + " --> " + timestamp(c.end));
    t.repaired++;
  }
  std::vector<Cue> kept;
  for (std::size_t i = 0; i < cues.size(); i++)
    if (!gone[i]) kept.push_back(std::move(cues[i]));
  t.removed = cues.size() - kept.size();
  cues = std::move(kept);
  std::printf("  time check of %s: %zu cues kept as they were, %zu repaired, %zu removed\n", track, cues.size() - t.repaired, t.repaired,
              t.removed);
  if (unread) std::printf("  time check of %s: %zu cues have a time that cannot be read and were not checked\n", track, unread);
  return t;
}

// Undo, restore and --refilter keep the bytes of a track, so a wrong time in them is only reported.
void warn_times(const std::string& name, const std::string& data) {
  Vtt v;
  if (!parse_vtt(data.starts_with("\xEF\xBB\xBF") ? data.substr(3) : data, v)) return;
  if (std::string fault = time_fault(v.cues, 0); !fault.empty()) warn(name + " has a wrong time, which was not changed: " + fault);
}

// The text of a finished track, or nothing when it is noise.
std::string speech_text(Vtt& v, long long mediaMs, std::size_t& saved, TimeCheck& times) {
  auto [total, removed, vocal] = drop_bad_cues(v);
  std::size_t noise = removed + vocal;
  if (v.cues.empty() || (total >= NOISE_MIN_CUES && noise * 100 >= total * NOISE_PERCENT)) {
    std::printf("  track discarded as noise: %zu of %zu cues without speech (%zu removed or repeated, %zu repeat one syllable)\n", noise,
                total, removed, vocal);
    v.cues.clear();
    return {};
  }
  move_to_speech(v.cues);
  times = check_times(v.cues, mediaMs, "the track");
  if (v.cues.empty()) return {};
  Vtt file{v.lang, screen_cues(v.cues), v.sourceSha, v.whisper};
  if (std::string fault = time_fault(file.cues, mediaMs); !fault.empty()) throw std::runtime_error("the subtitles still have a wrong time: " + fault);
  saved = file.cues.size();
  return vtt_text(file);
}

std::size_t write_vtt(const fs::path& p, Vtt& v, long long mediaMs) {
  std::size_t saved = 0;
  TimeCheck times;
  std::string text = speech_text(v, mediaMs, saved, times);
  if (text.empty()) {
    std::error_code ec;
    fs::remove(p, ec);
    return 0;
  }
  write_atomic(p, text);
  return saved;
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

// FFmpeg copies the title and comments of the video into the WAV header, so the size of the file counts too much audio.
long long wav_ms(const fs::path& wav) {
  const std::uintmax_t size = fs::file_size(wav);
  std::ifstream in(wav, std::ios::binary);
  char head[8];
  for (std::uintmax_t at = 12; in.seekg(std::streamoff(at)) && in.read(head, sizeof head);) {
    std::uint32_t bytes;
    std::memcpy(&bytes, head + 4, sizeof bytes);
    at += sizeof head;
    if (std::memcmp(head, "data", 4) == 0) return (long long)(std::min<std::uintmax_t>(bytes, size - at) / 32);
    at += std::uintmax_t(bytes) + (bytes & 1);
  }
  throw std::runtime_error("the extracted audio has no data chunk");
}

const char* dtw_preset(const SubStatus& s) {
  const WhisperModel* m = model_family(u8s(s.model.filename()));
  return m ? m->dtw : nullptr;
}

std::uint32_t crc32(std::string_view s) {
  std::uint32_t c = 0xFFFFFFFFu;
  for (unsigned char b : s) {
    c ^= b;
    for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
  }
  return ~c;
}

std::size_t pinned_files(const fs::path& dir, const FilePin (&pins)[N_PINS]) {
  std::size_t n = 0;
  for (std::size_t i = 0; i < N_PINS; i++) {
    fs::path p = dir / (i < std::size(LIBRARIES) ? LIBRARIES[i] : CLI_NAME);
    std::error_code ec;
    if (fs::file_size(p, ec) == pins[i].size && !ec && crc32(read_bytes(p)) == pins[i].crc) n++;
  }
  return n;
}

std::string gpu_library_note(const fs::path& dir, bool cuda) {
  std::string name = CUDA_LIBRARIES[0];
  std::error_code ec;
  std::uintmax_t size = fs::file_size(dir / name, ec);
  if (ec == std::errc::no_such_file_or_directory) return cuda ? " " + name + " of that package is missing." : "";
  if (ec) return " " + name + " could not be checked: " + ec.message() + ".";
  if (!cuda) return " " + name + " is in the same folder but does not belong to the CPU package; it was not checked.";
  return " Only the size of " + name + " was checked, not its content or CRC-32; the size is " +
         (size == CUDA_LIBRARY_SIZE ? "the same as" : "different from the one") + " in that package. The NVIDIA libraries were not checked.";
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

long long cue_speech_ms(const Cue& c, const Json* seg);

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
    if (t == tokens->a.end()) continue;
    v.cues[i].speechMs = std::llround(t->get("t_dtw")->n * 10);
    v.cues[i].speechEndMs = std::llround(std::find_if(tokens->a.rbegin(), tokens->a.rend(), speech_token)->get("t_dtw")->n * 10);
    v.cues[i].dtwMs = cue_speech_ms(v.cues[i], &segs->a[i]);
  }
}

struct Decode {
  std::string label, base, detected, error;
  Vtt vtt;
  long long audioMs = 0;
  bool ok = false, noSpeech = false;
  // The SHA-256 of the track that was written while the batch was still running.
  std::string savedSha;
};

std::vector<std::string> whisper_args(const SubStatus& s, const std::vector<Decode*>& files, const std::string& lang, bool translate,
                                      const char* dtw) {
  std::string model = std::string("../") + WHISPER_DIR + "/" + u8s(s.model.filename());
  unsigned threads = std::min(s.hw.threads ? s.hw.threads : 4u, WHISPER_MAX_THREADS);
  std::vector<std::string> args{u8s(s.whisper), "-m", model};
  for (const Decode* d : files) args.insert(args.end(), {"-f", d->base + ".wav"});
  args.insert(args.end(), {"-l", to_whisper_lang(lang), "-t", std::to_string(threads), "-mc", "0", "-ovtt"});
  for (const Decode* d : files) args.insert(args.end(), {"-of", d->base});
  if (translate) args.push_back("-tr");
  if (!runs_on_gpu(s)) args.push_back("-ng");
  if (dtw) args.insert(args.end(), {"-nfa", "-dtw", dtw, "-ojf"});
  return args;
}

const char* usable_dtw(const SubStatus& s, bool translate) {
  const char* preset = translate ? nullptr : dtw_preset(s);
  return preset && cli_has_dtw(s.whisper) ? preset : nullptr;
}

bool read_output(const fs::path& thumbDir, Decode& d, bool dtw) {
  try {
    fs::path vtt = thumbDir / (d.base + ".vtt"), json = thumbDir / (d.base + ".json");
    if (!fs::exists(vtt) || !parse_vtt(read_file(vtt), d.vtt)) return false;
    if (dtw && fs::exists(json)) read_speech_starts(read_file(json), d.vtt);
    return true;
  } catch (const std::exception& e) {
    warn(e.what());
    return false;
  }
}

void remove_output(const fs::path& thumbDir, const std::string& base) {
  std::error_code ec;
  for (const char* ext : {".vtt", ".json"}) fs::remove(thumbDir / (base + ext), ec);
}

// The part of a multi-file log that belongs to one input.
std::string log_of(const std::string& log, const std::string& base) {
  std::size_t a = log.find("processing '" + base + ".wav'");
  if (a == std::string::npos) return {};
  std::size_t b = log.find("processing 'sub-", a + 1);
  return log.substr(a, b == std::string::npos ? b : b - a);
}

// Only an allocation error that CUDA itself reports counts. Lines that start with '[' are transcribed speech.
bool out_of_vram(const std::string& log) {
  for (std::size_t p = 0; (p = log.find("out of memory", p)) != std::string::npos; p++) {
    std::size_t b = log.rfind('\n', p) + 1;
    if (log[b] != '[' && lower_ascii(log.substr(b, p - b)).find("cuda") != std::string::npos) return true;
  }
  return false;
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

// `again` says whether another try can help: not after a full timeout, and not when Ollama refuses the request itself.
bool ollama_translate(const std::string& model, const std::string& from, const std::string& to, const std::string& text,
                      std::string& out, std::string& err, bool& again) {
  std::string prompt = "Translate this video subtitle line from " + lang_name(from) + " to " + lang_name(to) +
                       ". Reply with the translation only, without quotes, notes or explanations.\n\n" + text;
  std::string body = "{\"model\":";
  json_str(body, model);
  body += ",\"prompt\":";
  json_str(body, prompt);
  body += ",\"stream\":false,\"options\":{\"temperature\":0}}";
  std::string resp;
  Clock::time_point start = Clock::now();
  int code = ollama_http("POST", "/api/generate", body, resp);
  again = (code < 400 || code >= 500) && Clock::now() - start < std::chrono::seconds(OLLAMA_TIMEOUT_SEC - 1);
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

struct Times {
  Clock::duration extract{}, whisper{}, post{}, ollama{};
  std::size_t videos = 0;
  std::uintmax_t audioMs = 0;
  Clock::time_point start = Clock::now();
};

// Adds the time until the end of its scope, so a step that fails or throws is counted like one that succeeds.
struct Timer {
  Clock::duration& sum;
  Clock::time_point start = Clock::now();
  explicit Timer(Clock::duration& d) : sum(d) {}
  ~Timer() { sum += Clock::now() - start; }
  Timer(const Timer&) = delete;
  Timer& operator=(const Timer&) = delete;
};

std::vector<SubVideo> list_videos(const fs::path& root, Manifest& m, const std::atomic<bool>* stop = nullptr) {
  Tree t = collect_tree(root, stop);
  sync_manifest(t, m);
  std::vector<SubVideo> out;
  for (const auto& rel : t.files) {
    if (!is_video_file(m, rel)) continue;
    auto it = m.files.find(rel);
    out.push_back({rel, it != m.files.end() ? it->second.thumbHash : sha256_hex16(orig_rel(m, rel, false))});
  }
  return out;
}

std::string original_name(const Manifest& m, const std::string& rel) {
  auto it = m.files.find(rel);
  return it != m.files.end() ? it->second.origRelPath : orig_rel(m, rel, false);
}

struct Failure {
  std::string hash, reason;
};

// One pass is one reading of the whole video: its own transcription, or its translation.
struct Work {
  long long ms = 0;
  int passes = 0;
};

struct Progress {
  std::map<std::string, Work> left;
  std::size_t videos = 0, timed = 0;
  long long timedMs = 0, doneMs = 0;
};

struct FileStamp {
  fs::path path;
  std::uintmax_t size = 0;
  std::int64_t mtime = 0;
  bool operator==(const FileStamp&) const = default;
};

// The version may go into a subtitle only while both files are still the ones that were there when it was read.
struct Backend {
  FileStamp cli, dll;
  std::string version;
};

// What every whisper-cli run of a regeneration depends on, by file name.
using RunFiles = std::map<std::string, std::string>;

struct Run {
  SubStatus& s;
  const SubOptions& o;
  fs::path root, thumbDir;
  std::size_t written = 0, skipped = 0, marked = 0, noAudio = 0, noise = 0;
  bool oomHandled = false, ollamaFailed = false;
  std::string shown;
  std::map<std::string, std::string> pins;
  Times times;
  Progress progress;
  std::vector<Failure> failures;
  std::vector<std::string> noLanguage;
  Backend backend;
  RunFiles files;
};

void fail(Run& r, const std::string& hash, const std::string& reason) {
  r.failures.push_back({hash, reason});
}

void add_length(Progress& p, Work& w, long long ms) {
  if (!w.ms) {
    p.timed++;
    p.timedMs += ms;
  }
  w.ms = ms;
}

// A video that scan has not measured yet counts as an average one.
long long pass_ms(const Progress& p, const Work& w) {
  return w.ms ? w.ms : p.timed ? p.timedMs / (long long)p.timed : 0;
}

std::string time_left(const Run& r, long long inBatchMs = 0) {
  const Progress& p = r.progress;
  long long done = p.doneMs + inBatchMs, left = -inBatchMs;
  for (const auto& [hash, w] : p.left) left += pass_ms(p, w) * w.passes;
  if (done <= 0 || left <= 0) return {};
  double spent = std::chrono::duration<double>(Clock::now() - r.times.start).count();
  long long min = std::llround(spent / 60 * double(left) / double(done));
  if (min < 1) return ", less than 1 min left";
  return ", about " + (min < 60 ? std::string() : std::to_string(min / 60) + " h ") + std::to_string(min % 60) + " min left";
}

void pass_done(Run& r, const std::string& hash) {
  auto w = r.progress.left.find(hash);
  if (w == r.progress.left.end() || !w->second.passes) return;
  w->second.passes--;
  r.progress.doneMs += pass_ms(r.progress, w->second);
}

void video_done(Run& r, const std::string& hash) {
  r.progress.left.erase(hash);
}

void print_progress(const Run& r) {
  const Progress& p = r.progress;
  if (p.videos < 2) return;
  std::printf("[PROGRESS] Video %zu/%zu%s\n", p.videos - p.left.size(), p.videos, time_left(r).c_str());
  std::fflush(stdout);
}

void print_times(const Times& t) {
  auto ms = [](Clock::duration d) { return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(d).count(); };
  long long total = ms(Clock::now() - t.start);
  std::printf("[TIME] %zu videos, %.1f s of audio: total_ms %lld", t.videos, double(t.audioMs) / 1000, total);
  auto part = [&](const char* name, Clock::duration d) {
    std::printf(", %s %lld (%.1f%%)", name, ms(d), total ? 100.0 * double(ms(d)) / double(total) : 0.0);
  };
  part("extract_ms", t.extract);
  part("whisper_ms", t.whisper);
  part("post_ms", t.post);
  if (t.ollama.count()) part("ollama_ms", t.ollama);
  std::printf("\n");
  std::fflush(stdout);
}

int extract_timed(Run& r, const fs::path& video, const fs::path& wav, long long fromMs = 0, long long lenMs = 0) {
  Timer t(r.times.extract);
  r.times.videos++;
  int a = extract_audio(r.s.ffmpeg, video, wav, fromMs, lenMs);
  // 16 kHz mono with 16 bits per sample is 32 bytes per millisecond.
  if (a > 0) r.times.audioMs += fs::file_size(wav) / 32;
  return a;
}

std::map<std::string, std::string> read_pins(const fs::path& thumbDir) {
  std::map<std::string, std::string> pins;
  fs::path p = thumbDir / PIN_FILE;
  if (!fs::exists(p)) return pins;
  Json j;
  bool ok = json_parse(read_file(p), j) && j.kind == Json::Obj;
  if (ok)
    for (const auto& [hash, lang] : j.o) {
      ok = ok && is_hex16(hash) && lang.kind == Json::Str && is_whisper_lang(lang.s);
      pins[hash] = lang.s;
    }
  if (!ok) throw std::runtime_error(std::string(THUMB_DIR) + "/" + PIN_FILE + " is damaged. Correct it, or delete it to forget the pinned languages");
  return pins;
}

void write_pins(const fs::path& thumbDir, const std::map<std::string, std::string>& pins) {
  if (pins.empty()) {
    fs::remove(thumbDir / PIN_FILE);
    return;
  }
  std::string o;
  for (const auto& [hash, lang] : pins) {
    o += o.empty() ? "{\n  " : ",\n  ";
    json_str(o, hash);
    o += ": ";
    json_str(o, lang);
  }
  write_atomic(thumbDir / PIN_FILE, o + "\n}\n");
}

void show(Run& r, const std::string& label) {
  if (label == r.shown) return;
  r.shown = label;
  std::printf("%s\n", label.c_str());
  std::fflush(stdout);
}

// The model to offer when the one in use does not fit into VRAM, or null when it would not need less.
const SubModel* lighter_model(const SubStatus& s, const std::string& translate) {
  const char* name = translate == "en" ? "medium" : "large-v3-turbo";
  const WhisperModel* now = model_family(u8s(s.model.filename()));
  for (const WhisperModel& m : MODELS)
    if (m.name == std::string_view(name) && now && m.gpuMB < now->gpuMB) return listed_model(s, name);
  return nullptr;
}

// Windows can move the VRAM of other programs to RAM, so little free VRAM is a warning and never stops the run.
void check_free_vram(const SubStatus& s, const std::string& translate) {
  std::string file = u8s(s.model.filename());
  const WhisperModel* m = model_family(file);
  if (!m || file != url_file(m->file.url) || !runs_on_gpu(s) || s.vramFreeMB < 0 ||
      std::uint64_t(s.vramFreeMB) >= m->gpuMB + VRAM_RESERVE_MB)
    return;
  const SubModel* lighter = lighter_model(s, translate);
  warn("Only " + std::to_string(s.vramFreeMB) + " of " + std::to_string(s.vramMB) + " MB VRAM is free and " + m->name + " uses about " +
       std::to_string(m->gpuMB) + " MB, so it may run out of memory. Close other programs that use the GPU" +
       (lighter ? ", or choose " + lighter->name + "." : "."));
}

void warn_gpu_problem(const SubStatus& s) {
  if (s.gpuProblem.empty()) return;
  warn(s.gpuProblem + (s.vramMB ? "; the check for enough free VRAM is skipped." : "; the NVIDIA GPU is not used."));
}

// Asked at most once per run, so a second out-of-memory error fails the video instead of trying yet another model.
bool switch_model(Run& r) {
  warn("whisper-cli ran out of GPU memory (VRAM) with " + u8s(r.s.model.filename()) + ".");
  if (r.oomHandled) return false;
  r.oomHandled = true;
  const SubModel* m = lighter_model(r.s, r.o.translate);
  if (!m || !m->supported) {
    std::printf("[INFO] There is no lighter model to offer for this run. Close other programs that use the GPU, then run sub again.\n");
    return false;
  }
  if (!m->installed) {
    std::printf("[INFO] %s needs less VRAM. Download it with Setup (GUI) or localreel sub --setup --model %s, then choose it.\n",
                m->name.c_str(), m->name.c_str());
    return false;
  }
  if (!r.o.autoFallback && !confirm("Continue this run with " + m->name + ", which needs less VRAM?")) {
    std::printf("[INFO] The model was not changed. Choose %s, or add --auto-fallback to sub.\n", m->name.c_str());
    return false;
  }
  r.s.model = fs::path(WHISPER_DIR) / m->file;
  std::printf("[INFO] The rest of this run uses the Whisper model %s.\n", m->file.c_str());
  std::fflush(stdout);
  return true;
}

FileStamp stamp(const fs::path& p) {
  std::error_code pathError, sizeError;
  FileStamp s{fs::canonical(p, pathError), fs::file_size(p, sizeError), os::mtime_ticks(p)};
  return pathError || sizeError ? FileStamp{} : s;
}

fs::path whisper_dll(const fs::path& cli) {
  return cli.parent_path() / WHISPER_DLL;
}

void no_marker(const std::string& why) {
  std::printf("[INFO] New subtitles get no Whisper version: %s.\n", why.c_str());
  std::fflush(stdout);
}

Backend read_backend(const fs::path& cli) {
  Backend b{stamp(cli), stamp(whisper_dll(cli)), {}};
  if (b.cli == FileStamp{} || b.dll == FileStamp{}) {
    no_marker("whisper-cli.exe and a whisper.dll next to it could not both be read");
    return b;
  }
  WhisperVersion v = whisper_version(cli);
  if (!v.known) no_marker(v.problem);
  else if (v.dev) no_marker("whisper-cli is the development build " + v.text);
  else b.version = v.text;
  return b;
}

struct Handle {
  HANDLE h;
  ~Handle() {
    if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h);
  }
};

// Another file with the same name, size and time still has another ID.
std::string file_state(const fs::path& p) {
  Handle f{CreateFileW(p.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0,
                       nullptr)};
  BY_HANDLE_FILE_INFORMATION i;
  if (f.h == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(f.h, &i))
    throw std::runtime_error("cannot read " + u8s(p.filename()) + ": " + os::last_error().message());
  char buf[80];
  std::snprintf(buf, sizeof buf, "%08lx %08lx%08lx %08lx%08lx %08lx%08lx", i.dwVolumeSerialNumber, i.nFileIndexHigh, i.nFileIndexLow,
                i.nFileSizeHigh, i.nFileSizeLow, i.ftLastWriteTime.dwHighDateTime, i.ftLastWriteTime.dwLowDateTime);
  return buf;
}

// The model can be larger than 1 GB, so its content is not hashed.
RunFiles read_run_files(const fs::path& root, const SubStatus& s) {
  RunFiles out;
  for (const fs::path& p : {s.whisper, whisper_dll(s.whisper)}) {
    std::string sha = sha256_file_hex(p);
    if (sha.empty()) throw std::runtime_error("cannot read " + u8s(p.filename()));
    out[u8s(p.filename())] = file_state(p) + " " + sha;
  }
  fs::path model = s.model.filename();
  out[u8s(model)] = file_state(root / WHISPER_DIR / model);
  return out;
}

// The search order alone does not prove which whisper.dll was used, and os::run does not hand out its process. So the running
// whisper-cli is found among the children of this process and its module list is read. Empty while it is not loaded yet.
fs::path loaded_whisper_dll(const fs::path& cli) {
  Handle list{CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)};
  if (list.h == INVALID_HANDLE_VALUE) return {};
  PROCESSENTRY32W e{};
  e.dwSize = sizeof e;
  std::wstring path(32768, L'\0');
  std::error_code ec;
  for (BOOL more = Process32FirstW(list.h, &e); more; more = Process32NextW(list.h, &e)) {
    if (e.th32ParentProcessID != GetCurrentProcessId() || _wcsicmp(e.szExeFile, cli.filename().c_str()) != 0) continue;
    Handle process{OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, e.th32ProcessID)};
    DWORD size = DWORD(path.size()), needed = 0;
    if (!process.h || !QueryFullProcessImageNameW(process.h, 0, path.data(), &size) || !fs::equivalent(path.c_str(), cli, ec)) continue;
    HMODULE modules[1024];
    if (!EnumProcessModulesEx(process.h, modules, sizeof modules, &needed, LIST_MODULES_ALL)) continue;
    for (std::size_t i = 0; i < std::min<std::size_t>(needed / sizeof(HMODULE), std::size(modules)); i++) {
      if (!GetModuleFileNameExW(process.h, modules[i], path.data(), DWORD(path.size()))) continue;
      fs::path dll = path.c_str();
      if (ieq(u8s(dll.filename()), WHISPER_DLL)) return dll;
    }
  }
  return {};
}

// The version that the whisper-cli run which just ended may put into its subtitles, or nothing.
std::string proven_version(Backend& b, const fs::path& cli, const fs::path& loaded) {
  std::error_code ec;
  std::string why;
  if (stamp(cli) != b.cli || stamp(whisper_dll(cli)) != b.dll) {
    why = "whisper-cli.exe or whisper.dll changed during this run";
  } else if (loaded.empty()) {
    no_marker("it could not be seen which whisper.dll this whisper-cli run loaded");
    return {};
  } else if (!fs::equivalent(loaded, b.dll.path, ec)) {
    why = "whisper-cli loaded another whisper.dll than the one next to it";
  } else {
    return b.version;
  }
  b.version.clear();
  no_marker(why);
  return {};
}

os::RunResult run_cli(Run& r, const std::vector<std::string>& args, std::string& version,
                      const std::function<void(std::string_view)>& live = {}) {
  version.clear();
  if (r.backend.version.empty()) return os::run(args, os::Capture::All, r.thumbDir, 0, live);
  fs::path loaded;
  std::jthread watch([&](std::stop_token stop) {
    while (!stop.stop_requested() && (loaded = loaded_whisper_dll(r.s.whisper)).empty()) std::this_thread::sleep_for(WATCH_INTERVAL);
  });
  os::RunResult res = os::run(args, os::Capture::All, r.thumbDir, 0, live);
  watch.request_stop();
  watch.join();
  if (res.code == 0) version = proven_version(r.backend, r.s.whisper, loaded);
  return res;
}

bool run_whisper(Run& r, Decode& d, const std::string& lang, bool translate) {
  for (;;) {
    const char* dtw = nullptr;
    os::RunResult res;
    std::string version;
    {
      Timer t(r.times.whisper);
      dtw = usable_dtw(r.s, translate);
      res = run_cli(r, whisper_args(r.s, {&d}, lang, translate, dtw), version);
    }
    {
      Timer t(r.times.post);
      d.ok = res.code == 0 && read_output(r.thumbDir, d, dtw);
      d.vtt.whisper = version;
      remove_output(r.thumbDir, d.base);
    }
    if (lang == "auto") d.detected = detected_lang(res.out);
    if (d.ok) return true;
    if (!runs_on_gpu(r.s) || !out_of_vram(res.out)) {
      d.error = "whisper-cli failed (exit code " + std::to_string(res.code) + ")";
      warn(d.error + ": " + tail(res.out, 400));
      return false;
    }
    d.error = "whisper-cli ran out of GPU memory (VRAM)";
    if (!switch_model(r)) return false;
  }
}

// Saves a finished result at once when it returns true, see keep_result.
using Keep = std::function<bool(Decode&)>;

// Whether the log shows that the first `n` files were taken in the order of the batch, so that none was dropped before them.
bool same_order(const std::string& log, const std::vector<Decode*>& batch, std::size_t n) {
  constexpr std::string_view KEY = "processing 'sub-";
  std::size_t at = 0;
  for (std::size_t i = 0; i < n; i++) {
    at = log.find(KEY, at);
    if (at == std::string::npos) return false;
    std::string want = "processing '" + batch[i]->base + ".wav'";
    if (log.compare(at, want.size(), want) != 0) return false;
    at += want.size();
  }
  return true;
}

// whisper-cli pairs -f and -of by position and drops a missing input from its list, which would shift every later result to the
// wrong video. So a batch counts only as a whole: exit code 0 and a readable result for each input. Only a result that is
// followed by the next one, in a log that shows the right order, is given to `keep` before the end.
void run_batch(Run& r, const std::vector<Decode*>& batch, const std::string& lang, bool translate, const Keep& keep) {
  Clock::time_point start = Clock::now(), end = start;
  const char* dtw = usable_dtw(r.s, translate);
  std::vector<std::string> args = whisper_args(r.s, batch, lang, translate, dtw);
  std::printf("[INFO] %s %zu videos in one whisper-cli run...\n", translate ? "Translating" : "Transcribing", batch.size());
  std::fflush(stdout);
  std::atomic<bool> done{false};
  os::RunResult res;
  std::string version, log;
  std::mutex logLock;
  std::jthread worker([&] {
    res = run_cli(r, args, version, [&](std::string_view part) {
      std::lock_guard<std::mutex> g(logLock);
      log += part;
    });
    end = Clock::now();
    done = true;
  });
  std::size_t shown = 0, next = 0;
  while (!done) {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    for (std::error_code ec; lang != "auto" && next + 1 < batch.size() && fs::exists(r.thumbDir / (batch[next + 1]->base + ".vtt"), ec); next++) {
      {
        std::lock_guard<std::mutex> g(logLock);
        if (!same_order(log, batch, next + 2)) break;
      }
      Decode& d = *batch[next];
      d.ok = read_output(r.thumbDir, d, dtw);
      if (d.ok) d.ok = keep(d);
    }
    std::size_t ready = std::size_t(std::count_if(batch.begin(), batch.end(), [&](const Decode* d) {
      std::error_code ec;
      return fs::exists(r.thumbDir / (d->base + ".vtt"), ec);
    }));
    if (ready == shown) continue;
    shown = ready;
    long long ms = 0;
    for (std::size_t i = 0; i < ready; i++) ms += batch[i]->audioMs;
    std::printf("  %zu of %zu done%s\n", ready, batch.size(), time_left(r, ms).c_str());
    std::fflush(stdout);
  }
  worker.join();
  r.times.whisper += end - start;
  Timer t(r.times.post);
  bool ok = res.code == 0;
  std::size_t kept = 0;
  for (Decode* d : batch) {
    if (d->ok) {
      kept++;
      continue;
    }
    if (lang == "auto") d->detected = detected_lang(log_of(res.out, d->base));
    ok = ok && read_output(r.thumbDir, *d, dtw) && (lang != "auto" || !d->detected.empty());
  }
  for (Decode* d : batch) {
    d->ok = ok || d->ok;
    d->vtt.whisper = version;
    remove_output(r.thumbDir, d->base);
  }
  if (ok) return;
  bool oom = runs_on_gpu(r.s) && out_of_vram(res.out);
  warn((oom ? std::string("The batch ran out of GPU memory (VRAM)")
            : "whisper-cli did not finish the batch (exit code " + std::to_string(res.code) + "): " + tail(res.out, 400)) +
       (kept ? "\n  The " + std::to_string(kept) + " results that were already saved stay; each other video is done on its own now."
             : "\n  Its results are not used; each video is done on its own now."));
}

void transcribe(Run& r, const std::vector<Decode*>& files, const std::string& lang, bool translate, const Keep& keep) {
  std::vector<Decode*> batch;
  for (Decode* d : files) {
    std::error_code ec;
    std::uintmax_t size = fs::file_size(r.thumbDir / (d->base + ".wav"), ec);
    if (!ec && size >= MIN_PART_WAV_BYTES) batch.push_back(d);
  }
  if (batch.size() > 1) run_batch(r, batch, lang, translate, keep);
  for (Decode* d : files) {
    if (!d->ok) {
      show(r, d->label);
      run_whisper(r, *d, lang, translate);
    }
    if (d->ok && d->savedSha.empty()) keep(*d);
  }
}

// The translation into `keep` stays until Ollama has finished the new one.
void remove_translations(const fs::path& thumbDir, const std::string& videoHash, const std::string& keep = {}) {
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(thumbDir, ec)) {
    std::string name = u8s(e.path().filename()), hash, code;
    if (!keep.empty() && name == videoHash + "." + keep + ".vtt") continue;
    if (name.ends_with(".skip")) name.replace(name.size() - 5, 5, ".vtt");
    if (!sub_track_name(name, hash, code) || hash != videoHash || code == "orig") continue;
    std::error_code ec2;
    if (!fs::remove(e.path(), ec2) && ec2) warn(hash + ": cannot delete the old " + code + " translation: " + ec2.message());
  }
}

// The lines are found by their text, so they stay usable when the cues are cut or timed in another way.
struct Partial {
  fs::path path;
  std::string model, from;
  std::map<std::string, std::string> lines;
  std::size_t unsaved = 0;

  void load() {
    std::error_code ec;
    Json j;
    if (!fs::exists(path, ec) || !json_parse(read_file(path), j) || j.str("model") != model || j.str("from") != from) return;
    if (const Json* l = j.get("lines"))
      for (const auto& [text, t] : l->o)
        if (t.kind == Json::Str) lines[text] = t.s;
  }
  void save() {
    std::string o = "{\"model\":";
    json_str(o, model);
    o += ",\"from\":";
    json_str(o, from);
    o += ",\"lines\":{";
    for (const auto& [text, t] : lines) {
      if (o.back() != '{') o += ',';
      o += '\n';
      json_str(o, text);
      o += ':';
      json_str(o, t);
    }
    try {
      write_atomic(path, o + "}}\n");
    } catch (const std::exception& e) {
      warn(std::string("The unfinished translation could not be kept: ") + e.what());
    }
    unsaved = 0;
  }
};

// After a video that failed, the next ones get a single try until Ollama answers again.
bool translate_line(Run& r, const std::string& from, const std::string& line, std::string& text, std::string& err) {
  for (std::size_t n = 0;; n++) {
    bool again = false;
    if (ollama_translate(r.o.ollamaModel, from, r.o.translate, line, text, err, again)) {
      r.ollamaFailed = false;
      return true;
    }
    if (!again || r.ollamaFailed || n == std::size(OLLAMA_RETRY_SEC)) break;
    std::printf("  Ollama: %s. Trying this line again in %d s...\n", err.c_str(), OLLAMA_RETRY_SEC[n]);
    std::fflush(stdout);
    std::this_thread::sleep_for(std::chrono::seconds(OLLAMA_RETRY_SEC[n]));
  }
  r.ollamaFailed = true;
  return false;
}

std::string translate_cues(Run& r, const std::string& hash, const Vtt& orig, Vtt& tgt) {
  std::size_t kept = 0;
  Partial partial{r.thumbDir / (hash + "." + r.o.translate + PARTIAL_EXT), r.o.ollamaModel, orig.lang, {}};
  partial.load();
  if (!partial.lines.empty()) std::printf("  going on with the unfinished translation, %zu lines are done\n", partial.lines.size());
  // Written at once: next to an older translation it says that a new one is still to be made.
  partial.save();
  for (std::size_t i = 0; i < orig.cues.size(); i++) {
    const Cue& c = orig.cues[i];
    std::string text, err, line = one_line(c.text);
    if (auto done = partial.lines.find(line); done != partial.lines.end()) {
      text = done->second;
    } else if (!c.text.empty()) {
      if (!translate_line(r, orig.lang, line, text, err)) {
        partial.save();
        err = "Ollama translation failed at cue " + std::to_string(i + 1) + ": " + err + ". " + std::to_string(partial.lines.size()) +
              " translated lines are kept, and the next run goes on from there";
        warn(hash + ": " + err);
        return err;
      }
      partial.lines[line] = text;
      if (++partial.unsaved == PARTIAL_EVERY) partial.save();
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
  return {};
}

struct Job {
  std::string hash, sourceSha, lang;
  Decode orig, english;
  std::uintmax_t wavBytes = 0;
  bool needOrig = false, needTgt = false;
};

void save_translation(Run& r, Job& j, Vtt& tgt) {
  Timer t(r.times.post);
  const std::string& code = r.o.translate;
  tgt.lang = code;
  tgt.sourceSha = j.sourceSha;
  std::size_t saved = write_vtt(r.thumbDir / (j.hash + "." + code + ".vtt"), tgt, j.english.audioMs);
  if (!saved) {
    r.noise++;
    write_atomic(r.thumbDir / (j.hash + "." + code + ".skip"), "");
    return;
  }
  r.written++;
  std::printf("  %s: %zu cues\n", code.c_str(), saved);
  std::fflush(stdout);
}

void translate_with_ollama(Run& r, Job& j) {
  Vtt tgt;
  tgt.whisper = j.orig.vtt.whisper;
  std::string error;
  {
    Timer t(r.times.ollama);
    error = translate_cues(r, j.hash, j.orig.vtt, tgt);
  }
  pass_done(r, j.hash);
  if (!error.empty()) return fail(r, j.hash, error);
  save_translation(r, j, tgt);
  std::error_code ec;
  fs::remove(r.thumbDir / (j.hash + "." + r.o.translate + PARTIAL_EXT), ec);
}

struct Need {
  bool orig = false, target = false, noSpeech = false, noSpeechTarget = false, noLanguage = false;
};

Need video_need(const Run& r, const std::string& hash) {
  const SubOptions& o = r.o;
  auto has = [&](const std::string& name) {
    std::error_code ec;
    return fs::exists(r.thumbDir / (hash + "." + name), ec);
  };
  Need n;
  n.orig = o.force || !has("orig.vtt");
  n.noSpeech = n.orig && !o.force && has("orig.skip");
  // Without a language Whisper never ran, so a chosen one is a reason to try.
  n.noLanguage = n.noSpeech && read_bytes(r.thumbDir / (hash + ".orig.skip")) == SKIP_NO_LANGUAGE;
  if (n.noLanguage && (o.lang != "auto" || r.pins.count(hash))) n.noSpeech = n.noLanguage = false;
  if (o.translate.empty()) return n;
  bool hasTarget = has(o.translate + ".vtt");
  n.target = o.force || !hasTarget || ((o.outdated || has(o.translate + PARTIAL_EXT)) && !n.orig &&
                                       sub_source_state(r.thumbDir, hash, o.translate) == SubSource::Stale);
  n.noSpeechTarget = !n.orig && !hasTarget && !o.force && has(o.translate + ".skip");
  return n;
}

// Returns true when the video waits for Whisper with its audio extracted; everything else is finished here.
bool prepare_video(Run& r, const SubVideo& v, Job& j) {
  const SubOptions& o = r.o;
  auto pin = r.pins.find(v.hash);
  j.lang = pin != r.pins.end() ? pin->second : o.lang;
  Need need = video_need(r, v.hash);
  j.needOrig = need.orig;
  j.needTgt = need.target;
  if (need.noSpeech) {
    if (need.noLanguage) std::printf("  skipped: an earlier language check found no speech. %s\n", CHOOSE_LANGUAGE);
    else std::printf("  skipped (marked as no speech)\n");
    r.marked++;
    return false;
  }
  if (need.noSpeechTarget) {
    std::printf("  %s translation skipped (marked as no speech)\n", o.translate.c_str());
    r.marked++;
    return false;
  }
  if (!j.needOrig && j.needTgt) {
    std::string data = read_bytes(r.thumbDir / (v.hash + ".orig.vtt"));
    j.sourceSha = sha256_hex(data);
    if (!parse_vtt(data.starts_with("\xEF\xBB\xBF") ? data.substr(3) : data, j.orig.vtt)) {
      warn(v.hash + ": orig.vtt is not WebVTT; run sub --force to rebuild it.");
      fail(r, v.hash, "orig.vtt is not WebVTT");
      return false;
    }
    if (j.orig.vtt.lang.empty() && pin != r.pins.end()) j.orig.vtt.lang = pin->second;
    if (j.orig.vtt.lang == o.translate) j.needTgt = false;
    if (!j.orig.vtt.markerOk && j.needTgt && o.translate != "en")
      warn(v.hash + ": the Whisper version in orig.vtt is damaged or doubled, so the translation gets none.");
  }
  if (!j.needOrig && !j.needTgt) {
    r.skipped++;
    return false;
  }
  if (!j.needOrig && o.translate != "en") {
    translate_with_ollama(r, j);
    return false;
  }
  if (j.needOrig && j.lang != o.lang) std::printf("  language %s is pinned to this video\n", j.lang.c_str());
  fs::path wav = r.thumbDir / (j.orig.base + ".wav");
  int a = extract_timed(r, r.root / u8p(v.rel), wav);
  if (a < 0) {
    std::printf("  no audio stream, skipped\n");
    r.noAudio++;
  } else if (a == 0) {
    fail(r, v.hash, "FFmpeg could not extract the audio");
  }
  if (a <= 0) return false;
  j.wavBytes = fs::file_size(wav);
  j.orig.audioMs = j.english.audioMs = wav_ms(wav);
  if (auto w = r.progress.left.find(v.hash); w != r.progress.left.end()) add_length(r.progress, w->second, j.orig.audioMs);
  return true;
}

// The mark keeps the next run from checking the same video again. Subtitles that are already there can be right, so they stay.
void mark_no_language(Run& r, const Job& j) {
  if (fs::exists(r.thumbDir / (j.hash + ".orig.vtt"))) return fail(r, j.hash, j.orig.error + ". The subtitles it already has are kept");
  write_atomic(r.thumbDir / (j.hash + ".orig.skip"), std::string(SKIP_NO_LANGUAGE));
  r.noLanguage.push_back(j.hash);
  std::printf("  no subtitles were made. %s\n", CHOOSE_LANGUAGE);
}

void save_original(Run& r, Job& j) {
  const SubOptions& o = r.o;
  j.needTgt = false;
  if (j.orig.noSpeech) return mark_no_language(r, j);
  if (!j.orig.ok) {
    fail(r, j.hash, j.orig.error);
    return;
  }
  Timer t(r.times.post);
  fs::path origPath = r.thumbDir / (j.hash + ".orig.vtt"), skipPath = r.thumbDir / (j.hash + ".orig.skip");
  Vtt& orig = j.orig.vtt;
  orig.lang = j.lang != "auto" ? from_whisper_lang(j.lang) : j.orig.detected;
  bool viaOllama = !o.translate.empty() && o.translate != "en" && orig.lang != o.translate;
  remove_translations(r.thumbDir, j.hash, viaOllama ? o.translate : std::string());
  std::size_t saved = write_vtt(origPath, orig, j.orig.audioMs);
  if (!saved) {
    if (viaOllama) remove_translations(r.thumbDir, j.hash);
    r.noise++;
    write_atomic(skipPath, "");
    return;
  }
  std::error_code ec;
  fs::remove(skipPath, ec);
  r.written++;
  std::printf("  original: %zu cues, language %s\n", saved,
              orig.lang.empty() ? "unknown" : (orig.lang + (j.lang == "auto" ? " (detected)" : r.pins.count(j.hash) ? " (pinned)" : " (from --lang)")).c_str());
  std::fflush(stdout);
  if (o.translate.empty()) return;
  if (orig.lang == o.translate) {
    std::printf("  already in %s, no translation needed\n", o.translate.c_str());
    return;
  }
  j.sourceSha = sha256_hex(read_bytes(origPath));
  j.needTgt = true;
}

template <class Step>
void per_video(Run& r, Job& j, Step step) {
  show(r, j.orig.label);
  try {
    step();
  } catch (const std::exception& e) {
    warn(j.hash + ": " + e.what());
    fail(r, j.hash, e.what());
    j.needTgt = false;
  }
}

void remove_base(const fs::path& thumbDir, const std::string& base) {
  std::error_code ec;
  for (const char* ext : {".wav", ".vtt", ".json"}) fs::remove(thumbDir / (base + ext), ec);
}

struct LangSample {
  std::size_t file, region;
  long long fromMs;
  Decode d;
  double confidence = 0;
  long long speechMs = 0;
  bool spoken() const { return speechMs >= LANG_MIN_SPEECH_MS; }
  bool sure() const { return confidence >= LANG_MIN_CONFIDENCE; }
};

struct SampleFiles {
  const fs::path& thumbDir;
  const std::vector<LangSample>& samples;
  ~SampleFiles() {
    for (const LangSample& s : samples) remove_base(thumbDir, s.d.base);
  }
};

std::vector<float> sound_levels(const fs::path& wav) {
  std::ifstream in(wav, std::ios::binary);
  std::vector<std::int16_t> frame(16 * LEVEL_MS);
  std::streamsize bytes = std::streamsize(frame.size() * sizeof frame[0]);
  std::vector<float> levels;
  // The first frame holds the WAV header, which would count as a loud sound.
  in.seekg(bytes);
  while (in.read(reinterpret_cast<char*>(frame.data()), bytes)) {
    double sum = 0;
    for (double v : frame) sum += v * v;
    levels.push_back(float(10 * std::log10(sum / double(frame.size()) + 1e-3)));
  }
  if (!in.eof()) throw std::runtime_error("the extracted audio could not be read");
  return levels;
}

// Syllables raise the level several times per second; silence, steady noise and held tones do not.
// Element i is the number of rises before frame i.
std::vector<std::uint32_t> count_rises(const std::vector<float>& levels) {
  std::vector<std::uint32_t> rises(levels.size() + 1);
  if (levels.empty()) return rises;
  float silence = *std::max_element(levels.begin(), levels.end()) - SILENCE_BELOW_PEAK_DB;
  float edge = levels[0];
  bool up = false;
  for (std::size_t i = 0; i < levels.size(); i++) {
    float v = (levels[i ? i - 1 : 0] + levels[i] + levels[std::min(i + 1, levels.size() - 1)]) / 3;
    rises[i + 1] = rises[i];
    if (up ? v < edge - LEVEL_RISE_DB : v > edge + LEVEL_RISE_DB) {
      up = !up;
      edge = v;
      if (up && v > silence) rises[i + 1]++;
    } else {
      edge = up ? std::max(edge, v) : std::min(edge, v);
    }
  }
  return rises;
}

std::size_t sample_count(long long audioMs) {
  std::size_t wanted = std::clamp(std::size_t(audioMs / LANG_SAMPLE_EVERY_MS), LANG_MIN_SAMPLES, LANG_MAX_SAMPLES);
  return std::clamp<std::size_t>(std::size_t(audioMs / LANG_MIN_REGION_MS), 1, wanted);
}

// The start of the window with the most rises that lies inside the region and outside the windows already tried, or -1.
long long best_window(const std::vector<std::uint32_t>& rises, std::size_t region, std::size_t regions, const std::vector<long long>& tried) {
  long long total = (long long)(rises.size() - 1) * LEVEL_MS;
  long long from = total * (long long)region / (long long)regions, to = total * (long long)(region + 1) / (long long)regions;
  long long best = -1;
  std::uint32_t most = 0;
  for (long long at = from; at == from || at + LANG_SAMPLE_MS <= to; at += 1000) {
    if (std::any_of(tried.begin(), tried.end(), [&](long long t) { return std::abs(t - at) < LANG_SAMPLE_MS; })) continue;
    std::uint32_t n = rises[std::size_t(std::min(at + LANG_SAMPLE_MS, to) / LEVEL_MS)] - rises[std::size_t(at / LEVEL_MS)];
    if (n <= most) continue;
    most = n;
    best = at;
  }
  return best;
}

// The window to try next in a region, or -1 when speech in a sure language was already found there or no window is left.
long long next_window(const std::vector<LangSample>& samples, const std::vector<std::uint32_t>& rises, std::size_t file, std::size_t region,
                      std::size_t regions) {
  std::vector<long long> tried;
  for (const LangSample& s : samples) {
    if (s.file != file || s.region != region) continue;
    if (s.spoken() && s.sure()) return -1;
    tried.push_back(s.fromMs);
  }
  return best_window(rises, region, regions, tried);
}

// The gaps between the DTW times of the tokens, without pauses. A run without DTW only has the length of the cue.
long long cue_speech_ms(const Cue& c, const Json* seg) {
  if (!seg) return std::llround(cue_seconds(c) * 1000);
  const Json* tokens = seg->get("tokens");
  long long ms = 0, last = -1;
  if (!tokens || tokens->kind != Json::Arr) return ms;
  for (const Json& t : tokens->a) {
    if (!speech_token(t)) continue;
    long long at = std::llround(t.get("t_dtw")->n * 10);
    if (last >= 0) ms += std::clamp(at - last, 0LL, LANG_MAX_GAP_MS);
    last = at;
  }
  return ms;
}

// On music and noise Whisper makes up text whose tokens all get nearly the same time, so text faster than speech is no speech.
long long sample_speech_ms(const Vtt& v, const std::string& json) {
  Json j;
  const Json* segs = json_parse(json, j) ? j.get("transcription") : nullptr;
  if (segs && (segs->kind != Json::Arr || segs->a.size() != v.cues.size())) segs = nullptr;
  std::map<std::string, std::size_t> seen;
  long long sum = 0;
  for (std::size_t i = 0; i < v.cues.size(); i++) {
    const Cue& c = v.cues[i];
    if (no_letter_or_digit(c) || gibberish(c) || tags_only(c) || stretched_phrase(c) || repeated_syllable(c.text) ||
        ++seen[repeat_key(c.text)] > REPEAT_KEEP)
      continue;
    long long ms = cue_speech_ms(c, segs ? &segs->a[i] : nullptr);
    if (ms * LANG_MAX_LETTERS_PER_SEC >= (long long)cue_letters(c).size() * 1000) sum += ms;
  }
  return sum;
}

double detection_confidence(const std::string& log) {
  constexpr std::string_view KEY = "(p = ";
  std::size_t p = log.find(KEY, std::min(log.find("auto-detected language: "), log.size()));
  return p == std::string::npos ? 0 : std::strtod(log.c_str() + p + KEY.size(), nullptr);
}

void run_samples(Run& r, std::vector<LangSample>& samples, std::size_t first) {
  std::vector<Decode*> files;
  for (std::size_t i = first; i < samples.size(); i++) files.push_back(&samples[i].d);
  Timer t(r.times.whisper);
  const char* dtw = usable_dtw(r.s, false);
  os::RunResult res;
  while ((res = os::run(whisper_args(r.s, files, "auto", false, dtw), os::Capture::All, r.thumbDir)).code != 0) {
    if (!runs_on_gpu(r.s) || !out_of_vram(res.out))
      throw std::runtime_error("whisper-cli failed (exit code " + std::to_string(res.code) + "): " + tail(res.out, 400));
    if (!switch_model(r)) throw std::runtime_error("whisper-cli ran out of GPU memory (VRAM)");
    dtw = usable_dtw(r.s, false);
  }
  for (std::size_t i = first; i < samples.size(); i++) {
    LangSample& s = samples[i];
    std::string log = log_of(res.out, s.d.base);
    s.d.detected = detected_lang(log);
    s.confidence = detection_confidence(log);
    if (s.d.detected.empty() || !read_output(r.thumbDir, s.d, false))
      throw std::runtime_error("whisper-cli gave no result for a language sample: " + tail(res.out, 400));
    s.speechMs = sample_speech_ms(s.d.vtt, dtw ? read_file(r.thumbDir / (s.d.base + ".json")) : std::string());
  }
}

void decide_language(Decode& d, const std::vector<const LangSample*>& samples) {
  std::map<std::string, long long> speech;
  long long total = 0;
  std::printf("  language check, %zu samples:\n", samples.size());
  for (const LangSample* s : samples) {
    std::printf("    %s - %s  %s  confidence %.2f  speech %.1f s%s\n", timestamp(s->fromMs).c_str(),
                timestamp(std::min(s->fromMs + LANG_SAMPLE_MS, d.audioMs)).c_str(), s->d.detected.c_str(), s->confidence,
                double(s->speechMs) / 1000, !s->spoken() ? "  (no speech, not counted)" : !s->sure() ? "  (counted as unclear)" : "");
    if (!s->spoken()) continue;
    speech[s->sure() ? s->d.detected : "unclear"] += s->speechMs;
    total += s->speechMs;
  }
  if (!total) {
    std::printf("  no speech in the samples, so the language is not known and not guessed\n");
    d.noSpeech = true;
    d.error = std::string("the language check found no speech. ") + CHOOSE_LANGUAGE;
    return;
  }
  std::string shares;
  for (const auto& [lang, ms] : speech) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f%%", 100.0 * double(ms) / double(total));
    shares += (shares.empty() ? "" : ", ") + lang + " " + b;
    if (lang != "unclear" && ms * 100 > total * LANG_DOMINANT_PERCENT) d.detected = lang;
  }
  std::printf("  share of %.1f s of speech: %s\n", double(total) / 1000, shares.c_str());
  if (!d.detected.empty()) {
    std::printf("  language chosen: %s\n", d.detected.c_str());
    return;
  }
  std::printf("  language not sure: none has more than %lld%%\n", LANG_DOMINANT_PERCENT);
  d.error = "the spoken language is not clear (" + shares + "). Choose it in Source language (--lang), for one video with sub --redo ID";
}

void sample_languages(Run& r, const std::vector<Decode*>& files) {
  std::vector<LangSample> samples;
  SampleFiles cleanup{r.thumbDir, samples};
  std::vector<std::vector<std::uint32_t>> rises;
  for (Decode* d : files) {
    fs::path wav = r.thumbDir / (d->base + ".wav");
    d->audioMs = (long long)(fs::file_size(wav) / 32);
    rises.push_back(count_rises(sound_levels(wav)));
  }
  for (int round = 0; round < LANG_ROUNDS; round++) {
    std::size_t first = samples.size();
    for (std::size_t f = 0; f < files.size(); f++) {
      if (files[f]->audioMs < LANG_MIN_SPEECH_MS) continue;
      std::size_t regions = sample_count(files[f]->audioMs);
      for (std::size_t k = 0; k < regions; k++) {
        long long at = next_window(samples, rises[f], f, k, regions);
        if (at < 0) continue;
        samples.push_back({f, k, at, {}});
        Decode& d = samples.back().d;
        d.base = "sub-" + os::unique_suffix();
        Timer t(r.times.extract);
        if (extract_audio(r.s.ffmpeg, r.thumbDir / (files[f]->base + ".wav"), r.thumbDir / (d.base + ".wav"), at, LANG_SAMPLE_MS) <= 0)
          throw std::runtime_error("FFmpeg could not cut out a language sample");
      }
    }
    if (samples.size() == first) break;
    std::printf("[INFO] %s the spoken language, samples of up to 30 s: %zu...\n", round ? "Checking again" : "Checking", samples.size() - first);
    std::fflush(stdout);
    run_samples(r, samples, first);
  }
  for (std::size_t f = 0; f < files.size(); f++) {
    std::vector<const LangSample*> own;
    for (const LangSample& s : samples)
      if (s.file == f) own.push_back(&s);
    std::sort(own.begin(), own.end(), [](const LangSample* a, const LangSample* b) { return a->fromMs < b->fromMs; });
    if (!files[f]->label.empty()) show(r, files[f]->label);
    decide_language(*files[f], own);
  }
  std::fflush(stdout);
}

// Sets `detected`, or `error` when the language is not clear, no speech was found or the check failed.
void detect_languages(Run& r, const std::vector<Decode*>& files) {
  if (files.empty()) return;
  try {
    sample_languages(r, files);
    return;
  } catch (const std::exception& e) {
    warn(std::string("The spoken language could not be checked: ") + e.what());
    if (files.size() == 1) {
      files[0]->error = std::string("the spoken language could not be checked: ") + e.what();
      return;
    }
  }
  for (Decode* d : files) detect_languages(r, {d});
}

std::string run_lang(const Decode& d, const std::string& lang) {
  return lang == "auto" && !d.detected.empty() ? d.detected : lang;
}

// Writes a track before the other videos of the batch are done, so that Stop loses little. Only for a video that has no file in
// the place of the new one yet: what is already there is replaced at the end of the batch, as a whole.
bool keep_result(Run& r, Job& j, Decode& d) {
  const bool original = &d == &j.orig;
  const std::string code = original ? "orig" : r.o.translate;
  if (r.o.force) return false;
  try {
    for (const auto& e : fs::directory_iterator(r.thumbDir)) {
      std::string name = u8s(e.path().filename());
      if (name.starts_with(original ? j.hash + "." : j.hash + "." + code + ".") && (name.ends_with(".vtt") || name.ends_with(".skip")))
        return false;
    }
    show(r, j.orig.label);
    if (original) save_original(r, j);
    else save_translation(r, j, d.vtt);
    fs::path p = r.thumbDir / (j.hash + "." + code + ".vtt");
    d.savedSha = fs::exists(p) ? sha256_hex(read_bytes(p)) : "-";
    return true;
  } catch (const std::exception& e) {
    warn(j.hash + ": " + e.what());
    return false;
  }
}

// The version of Whisper is only proven when its run has ended, so a track that was saved before gets it now.
void add_version(Run& r, Job& j, Decode& d, const std::string& code) {
  fs::path p = r.thumbDir / (j.hash + "." + code + ".vtt");
  if (d.vtt.whisper.empty() || d.savedSha == "-") return;
  std::string data = read_bytes(p);
  Vtt now;
  if (sha256_hex(data) != d.savedSha || !parse_vtt(data, now) || !now.whisper.empty()) return;
  data.insert(data.find("\n\n") + 2, std::string(MARKER_BLOCK) + d.vtt.whisper + "\n\n");
  write_atomic(p, data);
  if (&d == &j.orig) j.sourceSha = sha256_hex(data);
}

void finish_batch(Run& r, std::vector<Job>& jobs) {
  Keep keep = [&](Decode& d) {
    for (Job& j : jobs)
      if (&d == &j.orig || &d == &j.english) return keep_result(r, j, d);
    return false;
  };
  std::vector<Decode*> unknown;
  for (Job& j : jobs) {
    if (j.needOrig && j.lang == "auto") unknown.push_back(&j.orig);
    if (!j.needOrig && j.orig.vtt.lang.empty()) unknown.push_back(&j.english);
  }
  detect_languages(r, unknown);
  std::map<std::string, std::vector<Decode*>> originals;
  for (Job& j : jobs)
    if (j.needOrig && j.orig.error.empty()) originals[run_lang(j.orig, j.lang)].push_back(&j.orig);
  for (const auto& [lang, files] : originals) transcribe(r, files, lang, false, keep);
  std::map<std::string, std::vector<Decode*>> english;
  for (Job& j : jobs)
    per_video(r, j, [&] {
      if (j.needOrig) {
        pass_done(r, j.hash);
        if (j.orig.savedSha.empty()) save_original(r, j);
        else add_version(r, j, j.orig, "orig");
      }
      if (!j.needTgt) return;
      if (r.o.translate != "en") translate_with_ollama(r, j);
      else if (j.english.error.empty())
        english[j.orig.vtt.lang.empty() ? run_lang(j.english, "auto") : j.orig.vtt.lang].push_back(&j.english);
    });
  for (const auto& [lang, files] : english) transcribe(r, files, lang, true, keep);
  if (r.o.translate == "en")
    for (Job& j : jobs)
      if (j.needTgt)
        per_video(r, j, [&] {
          pass_done(r, j.hash);
          if (!j.english.savedSha.empty()) add_version(r, j, j.english, r.o.translate);
          else if (j.english.ok) save_translation(r, j, j.english.vtt);
          else if (j.english.noSpeech) write_atomic(r.thumbDir / (j.hash + "." + r.o.translate + ".skip"), "");
          else fail(r, j.hash, j.english.error);
        });
  for (const Job& j : jobs) {
    remove_base(r.thumbDir, j.orig.base);
    video_done(r, j.hash);
  }
  jobs.clear();
  print_progress(r);
}

// Lengths come from the last scan, because asking FFmpeg about every video would delay the start.
std::map<std::string, long long> scanned_lengths(const fs::path& thumbDir) {
  std::map<std::string, long long> out;
  fs::path p = thumbDir / "index.json";
  Json j;
  if (!fs::exists(p) || !json_parse(read_file(p), j)) return out;
  for (const auto& [hash, e] : j.o)
    if (const Json* d = e.get("d"); d && d->kind == Json::Num && d->n > 0) out[hash] = std::llround(d->n * 1000);
  return out;
}

int passes_needed(const Run& r, const std::string& hash) {
  Need n = video_need(r, hash);
  if (n.noSpeech || n.noSpeechTarget) return 0;
  if (!n.target) return n.orig;
  auto pin = r.pins.find(hash);
  std::string lang = n.orig ? r.o.lang : sub_track_lang(read_file(r.thumbDir / (hash + ".orig.vtt")));
  if (pin != r.pins.end() && (n.orig || lang.empty())) lang = pin->second;
  return n.orig + (from_whisper_lang(lang) != r.o.translate);
}

void plan_progress(Run& r, const std::vector<SubVideo>& videos, const std::set<std::string>& blocked) {
  Progress& p = r.progress;
  std::map<std::string, long long> lengths = scanned_lengths(r.thumbDir);
  for (const SubVideo& v : videos) {
    if (blocked.count(v.hash)) continue;
    int passes = 0;
    try {
      passes = passes_needed(r, v.hash);
    } catch (const std::exception&) {
      continue;  // The run itself reports this video when it gets there.
    }
    if (!passes) continue;
    Work& w = p.left[v.hash];
    w.passes = passes;
    if (auto len = lengths.find(v.hash); len != lengths.end()) add_length(p, w, len->second);
  }
  p.videos = p.left.size();
  std::printf("[INFO] %zu of %zu videos need work.\n", p.videos, videos.size());
  std::fflush(stdout);
}

void subtitle_videos(Run& r, const std::vector<SubVideo>& videos, const std::set<std::string>& blocked) {
  std::vector<Job> jobs;
  std::uintmax_t bytes = 0;
  for (std::size_t i = 0; i < videos.size(); i++) {
    const std::string& hash = videos[i].hash;
    std::string label = "[" + std::to_string(i + 1) + "/" + std::to_string(videos.size()) + "] " + hash;
    show(r, label);
    if (blocked.count(hash)) {
      std::printf("  skipped: an interrupted fix or undo needs a manual check (see the warning above)\n");
      fail(r, hash, "an interrupted fix or undo needs a manual check");
      continue;
    }
    Job j;
    j.hash = hash;
    j.orig.label = j.english.label = label;
    j.orig.base = j.english.base = "sub-" + os::unique_suffix();
    bool waits = false;
    per_video(r, j, [&] { waits = prepare_video(r, videos[i], j); });
    if (!waits) {
      remove_base(r.thumbDir, j.orig.base);
      bool worked = r.progress.left.count(hash) != 0;
      video_done(r, hash);
      if (worked) print_progress(r);
      continue;
    }
    if (!jobs.empty() && bytes + j.wavBytes > BATCH_MAX_BYTES) {
      finish_batch(r, jobs);
      bytes = 0;
    }
    bytes += j.wavBytes;
    jobs.push_back(std::move(j));
    // On the CPU loading the model is a small part of the time, and a stopped batch would lose much more work.
    if (jobs.size() < (runs_on_gpu(r.s) ? BATCH_MAX_FILES : 1)) continue;
    finish_batch(r, jobs);
    bytes = 0;
  }
  if (!jobs.empty()) finish_batch(r, jobs);
}

long long cue_start(const Cue& c) {
  long long start = -1, end = 0;
  cue_times(c, start, end);
  return start;
}

bool shift_cue(Cue& c, long long offset) {
  long long start = 0, end = 0;
  if (!cue_times(c, start, end)) return false;
  c.timing = timestamp(start + offset) + " --> " + timestamp(end + offset);
  return true;
}

// A track is identified by its state (vtt or skip) and the SHA-256 of its bytes, never by the file name alone.
struct TrackId {
  std::string state, sha;
  bool operator==(const TrackId&) const = default;
};

struct FixTx {
  std::string id, video;
  long long fromMs = 0, toMs = 0, created = 0;
  TrackId pre, post;
  long long preMtime = 0, postMtime = 0;
  std::string body;
};

enum UndoPhase { PREPARED, RESTORED, OPPONENT_REMOVED, CATALOG_REBUILT, SNAPSHOT_CONSUMED };
constexpr const char* PHASE_NAMES[] = {"prepared", "restored", "opponent_removed", "catalog_rebuilt", "snapshot_consumed"};

struct UndoTx {
  std::string id, video, snapshot;
  TrackId pre, restore;
  int phase = PREPARED;
};

struct Tracks {
  std::vector<TrackId> found;
  std::string vtt;
  bool only(const TrackId& t) const { return found.size() == 1 && found[0] == t; }
  bool both(const TrackId& a, const TrackId& b) const {
    return found.size() == 2 && ((found[0] == a && found[1] == b) || (found[0] == b && found[1] == a));
  }
};

long long record_number(const std::string& v, std::string_view key) {
  if (v.empty() || v.size() > 18 || v.find_first_not_of("0123456789") != std::string::npos)
    throw std::runtime_error("the field " + std::string(key) + " is not a number");
  return std::stoll(v);
}

struct RecordReader {
  std::string_view s;

  std::string_view line() {
    std::size_t nl = s.find('\n');
    if (nl == std::string_view::npos) throw std::runtime_error("the record is cut off");
    std::string_view l = s.substr(0, nl);
    s.remove_prefix(nl + 1);
    return l;
  }
  std::string field(std::string_view key) {
    std::string_view l = line();
    if (l.size() < key.size() + 2 || l.substr(0, key.size()) != key || l[key.size()] != ' ')
      throw std::runtime_error("the field " + std::string(key) + " is missing or empty");
    return std::string(l.substr(key.size() + 1));
  }
  long long number(std::string_view key) {
    return record_number(field(key), key);
  }
  std::vector<std::string> words(std::string_view key, std::size_t n) {
    std::vector<std::string> out(1);
    for (char c : field(key)) {
      if (c == ' ') out.emplace_back();
      else out.back() += c;
    }
    if (out.size() != n) throw std::runtime_error("the field " + std::string(key) + " is not valid");
    return out;
  }
  std::string id(std::string_view key) {
    std::string v = field(key);
    if (v.size() > 80 || v.find_first_not_of("0123456789-") != std::string::npos)
      throw std::runtime_error("the field " + std::string(key) + " is not an ID");
    return v;
  }
  TrackId track(const std::string& prefix) {
    TrackId t;
    t.state = field(prefix + "_state");
    t.sha = field(prefix + "_hash");
    if ((t.state != "vtt" && t.state != "skip") || !is_sha256(t.sha))
      throw std::runtime_error("the " + prefix + " track is not valid");
    return t;
  }
};

std::string track_fields(const std::string& prefix, const TrackId& t) {
  return prefix + "_state " + t.state + "\n" + prefix + "_hash " + t.sha + "\n";
}

std::string new_tx_id() {
  return std::to_string(std::time(nullptr)) + "-" + os::unique_suffix();
}

fs::path track_path(const fs::path& thumbDir, const std::string& hash, const std::string& state) {
  return thumbDir / (hash + ".orig." + state);
}

fs::path undo_path(const fs::path& thumbDir, const std::string& hash, const char* ext) {
  return thumbDir / UNDO_DIR / (hash + ext);
}

fs::path tx_path(const fs::path& thumbDir, const std::string& hash) {
  return thumbDir / REGEN_DIR / (hash + TX_EXT);
}

// Empty when no change of the video was interrupted.
std::string unfinished(const fs::path& thumbDir, const std::string& hash) {
  if (fs::exists(tx_path(thumbDir, hash))) return "a restore or regeneration of this video is not finished";
  if (fs::exists(undo_path(thumbDir, hash, STAGE_EXT)) || fs::exists(undo_path(thumbDir, hash, JOURNAL_EXT)))
    return "a fix or undo of this video is not finished";
  return {};
}

void require_finished(const fs::path& thumbDir) {
  std::set<std::string> open;
  for (const char* sub : {UNDO_DIR, REGEN_DIR}) {
    if (!fs::exists(thumbDir / sub)) continue;
    for (const auto& e : fs::directory_iterator(thumbDir / sub)) {
      std::string hash = u8s(e.path().filename()).substr(0, 16);
      if (is_hex16(hash) && !unfinished(thumbDir, hash).empty()) open.insert(hash);
    }
  }
  if (!open.empty())
    throw std::runtime_error("A fix, undo, restore or regeneration of " + std::to_string(open.size()) +
                             " videos was interrupted. Run localreel sub --recover first.");
}

void sync_parent(const fs::path& p) {
  static bool warned = false;
  if (os::sync_dir(p.parent_path()) || warned) return;
  warned = true;
  warn("This drive cannot flush folder changes (" + os::last_error().message() +
       "); after a power failure an unfinished fix, undo or restore may need a manual check.");
}

void write_durable(const fs::path& p, const std::string& data) {
  write_atomic(p, data);
  sync_parent(p);
}

void remove_durable(const fs::path& p) {
  std::error_code ec;
  bool removed = fs::remove(p, ec);
  if (ec) throw std::runtime_error("cannot delete " + u8s(p.filename()) + ": " + ec.message());
  if (removed) sync_parent(p);
}

Tracks read_tracks(const fs::path& thumbDir, const std::string& hash) {
  Tracks t;
  for (const char* state : {"vtt", "skip"}) {
    fs::path p = track_path(thumbDir, hash, state);
    if (!fs::exists(p)) continue;
    std::string data = read_bytes(p);
    t.found.push_back({state, sha256_hex(data)});
    if (t.found.back().state == "vtt") t.vtt = std::move(data);
  }
  return t;
}

std::string fix_text(const FixTx& t) {
  return std::string(FIX_RECORD) + "\ntx_id " + t.id + "\nvideo " + t.video + "\nfrom_ms " + std::to_string(t.fromMs) + "\nto_ms " +
         std::to_string(t.toMs) + "\ncreated_at " + std::to_string(t.created) + "\n" + track_fields("pre", t.pre) +
         track_fields("post", t.post) + "pre_mtime " + std::to_string(t.preMtime) + "\npost_mtime " + std::to_string(t.postMtime) +
         "\nbody_size " + std::to_string(t.body.size()) + "\n\n" + t.body;
}

FixTx read_fix(const fs::path& p, const std::string& hash) {
  std::string data = read_bytes(p);
  try {
    RecordReader r{data};
    FixTx t;
    if (r.line() != FIX_RECORD) throw std::runtime_error("the record type is unknown");
    t.id = r.id("tx_id");
    t.video = r.field("video");
    t.fromMs = r.number("from_ms");
    t.toMs = r.number("to_ms");
    t.created = r.number("created_at");
    t.pre = r.track("pre");
    t.post = r.track("post");
    t.preMtime = r.number("pre_mtime");
    t.postMtime = r.number("post_mtime");
    long long size = r.number("body_size");
    if (!r.line().empty()) throw std::runtime_error("the header is not closed");
    if (t.video != hash) throw std::runtime_error("it belongs to another video");
    if ((unsigned long long)size != r.s.size()) throw std::runtime_error("body_size does not match the saved subtitles");
    t.body = std::string(r.s);
    if (sha256_hex(t.body) != t.pre.sha) throw std::runtime_error("the SHA-256 of the saved subtitles does not match");
    if (t.pre == t.post) throw std::runtime_error("the tracks before and after the fix are the same");
    return t;
  } catch (const std::exception& e) {
    throw std::runtime_error(u8s(p.filename()) + " is damaged: " + e.what());
  }
}

void save_undo(const fs::path& thumbDir, const UndoTx& j) {
  write_durable(undo_path(thumbDir, j.video, JOURNAL_EXT),
                std::string(UNDO_RECORD) + "\ntx_id " + j.id + "\nvideo " + j.video + "\n" + track_fields("pre", j.pre) +
                    track_fields("restore", j.restore) + "snapshot_id " + j.snapshot + "\nphase " + PHASE_NAMES[j.phase] + "\n");
}

UndoTx read_undo(const fs::path& p, const std::string& hash) {
  std::string data = read_bytes(p);
  try {
    RecordReader r{data};
    UndoTx j;
    if (r.line() != UNDO_RECORD) throw std::runtime_error("the record type is unknown");
    j.id = r.id("tx_id");
    j.video = r.field("video");
    j.pre = r.track("pre");
    j.restore = r.track("restore");
    j.snapshot = r.id("snapshot_id");
    std::string phase = r.field("phase");
    auto at = std::find(std::begin(PHASE_NAMES), std::end(PHASE_NAMES), phase);
    if (at == std::end(PHASE_NAMES)) throw std::runtime_error("the phase is unknown");
    j.phase = int(at - std::begin(PHASE_NAMES));
    if (!r.s.empty()) throw std::runtime_error("it has extra data");
    if (j.video != hash) throw std::runtime_error("it belongs to another video");
    if (j.pre == j.restore) throw std::runtime_error("the tracks before and after the undo are the same, so its progress is unknown");
    return j;
  } catch (const std::exception& e) {
    throw std::runtime_error(u8s(p.filename()) + " is damaged: " + e.what());
  }
}

void drop_if_untouched(const fs::path& thumbDir, const std::string& hash, const TrackId& pre, const char* ext) {
  try {
    if (read_tracks(thumbDir, hash).only(pre)) remove_durable(undo_path(thumbDir, hash, ext));
  } catch (const std::exception& e) {
    warn(hash + ": " + e.what());
  }
}

void note_unfinished(const fs::path& record) {
  std::error_code ec;
  if (fs::exists(record, ec))
    std::printf("[INFO] The change is not finished yet. Close the player or phone server that uses this video, then run sub, sub --fix "
                "or sub --undo; it is finished first.\n");
}

void finish_fix(const fs::path& thumbDir, FixTx t) {
  if (t.pre.state != t.post.state) remove_durable(track_path(thumbDir, t.video, t.pre.state));
  t.postMtime = os::mtime_ticks(track_path(thumbDir, t.video, t.post.state));
  write_durable(undo_path(thumbDir, t.video, SNAPSHOT_EXT), fix_text(t));
  remove_durable(undo_path(thumbDir, t.video, STAGE_EXT));
}

void commit_fix(const fs::path& thumbDir, const FixTx& t, const std::string& post) {
  fs::path dir = thumbDir / UNDO_DIR;
  if (fs::create_directories(dir)) sync_parent(dir);
  write_durable(undo_path(thumbDir, t.video, STAGE_EXT), fix_text(t));
  try {
    write_durable(track_path(thumbDir, t.video, t.post.state), post);
  } catch (const std::exception&) {
    drop_if_untouched(thumbDir, t.video, t.pre, STAGE_EXT);
    throw;
  }
  finish_fix(thumbDir, t);
}

void update_catalog(const fs::path& root) {
  if (!fs::exists(root / TEMPLATE_HTML)) return;
  std::printf("[INFO] Updating the catalog so the player lists the current subtitles...\n");
  Manifest m = read_manifest(root);
  Tree t = collect_tree(root);
  sync_manifest(t, m);
  // names_ready was true at the start, but a run can take hours.
  if (!check_names(root, t, m, "sub", true)) throw std::runtime_error("the catalog page was not replaced, because the original names are missing");
  generate_catalog(root, m, false);
}

// For commands that end with a new catalog page, before they change anything. Names that only the files still carry are saved first,
// so that every later step finds them in manifest.json.
bool names_ready(const fs::path& root) {
  Manifest m = read_manifest(root);
  Tree t = collect_tree(root);
  sync_manifest(t, m);
  m.changed = false;
  if (!check_names(root, t, m, "sub")) return false;
  if (m.changed && t.complete) write_manifest(root, m);
  return true;
}

void advance_undo(const fs::path& thumbDir, UndoTx& j, UndoPhase phase) {
  j.phase = phase;
  save_undo(thumbDir, j);
}

void remove_undone_track(const fs::path& thumbDir, UndoTx& j) {
  if (j.pre.state != j.restore.state) remove_durable(track_path(thumbDir, j.video, j.pre.state));
  advance_undo(thumbDir, j, OPPONENT_REMOVED);
}

void close_undo(const fs::path& thumbDir, UndoTx& j) {
  if (j.phase < CATALOG_REBUILT) advance_undo(thumbDir, j, CATALOG_REBUILT);
  fs::path snap = undo_path(thumbDir, j.video, SNAPSHOT_EXT);
  if (fs::exists(snap) && read_fix(snap, j.video).id == j.snapshot) remove_durable(snap);
  advance_undo(thumbDir, j, SNAPSHOT_CONSUMED);
  remove_durable(undo_path(thumbDir, j.video, JOURNAL_EXT));
}

void undo_fix(const fs::path& root, const std::string& hash) {
  fs::path thumbDir = root / THUMB_DIR;
  FixTx s = read_fix(undo_path(thumbDir, hash, SNAPSHOT_EXT), hash);
  if (!read_tracks(thumbDir, hash).only(s.post))
    throw std::runtime_error("the subtitles changed after the last fix, so Undo would overwrite newer work. Nothing was changed.");
  UndoTx j{new_tx_id(), hash, s.id, s.post, s.pre};
  save_undo(thumbDir, j);
  if (s.pre.state == "vtt") warn_times(hash + ".orig.vtt", s.body);
  try {
    write_durable(track_path(thumbDir, hash, s.pre.state), s.body);
  } catch (const std::exception&) {
    drop_if_untouched(thumbDir, hash, j.pre, JOURNAL_EXT);
    throw;
  }
  advance_undo(thumbDir, j, RESTORED);
  remove_undone_track(thumbDir, j);
  update_catalog(root);
  close_undo(thumbDir, j);
  std::printf("[DONE] Put back the subtitles of %s from before the fix of %s - %s.\n", hash.c_str(), timestamp(s.fromMs).c_str(),
              timestamp(s.toMs).c_str());
}

bool recover_fix(const fs::path& thumbDir, const std::string& hash) {
  FixTx t = read_fix(undo_path(thumbDir, hash, STAGE_EXT), hash);
  Tracks now = read_tracks(thumbDir, hash);
  if (now.only(t.pre)) {
    remove_durable(undo_path(thumbDir, hash, STAGE_EXT));
    std::printf("[INFO] %s: an interrupted fix had not changed the subtitles; it was discarded.\n", hash.c_str());
    return false;
  }
  if (!now.only(t.post) && !now.both(t.pre, t.post)) throw std::runtime_error("the subtitles match neither side of an interrupted fix");
  finish_fix(thumbDir, t);
  std::printf("[INFO] %s: finished an interrupted fix.\n", hash.c_str());
  return true;
}

bool recover_undo(const fs::path& thumbDir, const std::string& hash, UndoTx& j) {
  j = read_undo(undo_path(thumbDir, hash, JOURNAL_EXT), hash);
  Tracks now = read_tracks(thumbDir, hash);
  if (now.only(j.pre)) {
    remove_durable(undo_path(thumbDir, hash, JOURNAL_EXT));
    std::printf("[INFO] %s: an interrupted undo had not changed the subtitles; it was discarded.\n", hash.c_str());
    return false;
  }
  bool both = now.both(j.pre, j.restore);
  if (!both && !now.only(j.restore)) throw std::runtime_error("the subtitles match neither side of an interrupted undo");
  fs::path snap = undo_path(thumbDir, hash, SNAPSHOT_EXT);
  if (fs::exists(snap)) read_fix(snap, hash);
  else if (both || j.phase < CATALOG_REBUILT) throw std::runtime_error("the saved subtitles of an interrupted undo are missing");
  if (both || j.phase < OPPONENT_REMOVED) remove_undone_track(thumbDir, j);
  return true;
}

// A record ends with the SHA-256 of everything above it, so a cut or changed one is never used.
std::string sealed(const std::string& text) {
  return text + "sha256 " + sha256_hex(text) + "\n";
}

std::string_view unsealed(std::string_view data) {
  std::size_t at = data.ends_with('\n') ? data.substr(0, data.size() - 1).rfind('\n') : std::string_view::npos;
  std::string_view text = data.substr(0, at == std::string_view::npos ? 0 : at + 1);
  if (text.empty() || data != sealed(std::string(text))) throw std::runtime_error("the record is cut off or was changed");
  return text;
}

// UTC time to the microsecond, then a unique suffix, so the order by name is the order in time.
std::string new_regen_id() {
  using namespace std::chrono;
  auto now = floor<microseconds>(system_clock::now());
  auto day = floor<days>(now);
  year_month_day d{day};
  hh_mm_ss t{now - day};
  char buf[48];
  std::snprintf(buf, sizeof buf, "%04d%02u%02u-%02d%02d%02d-%06d-", int(d.year()), unsigned(d.month()), unsigned(d.day()),
                int(t.hours().count()), int(t.minutes().count()), int(t.seconds().count()), int(t.subseconds().count()));
  return buf + os::unique_suffix();
}

bool is_regen_id(std::string_view s) {
  constexpr std::string_view SHAPE = "########-######-######-#";
  if (s.size() < SHAPE.size() || s.size() > 64) return false;
  for (std::size_t i = 0; i < s.size(); i++) {
    bool digit = s[i] >= '0' && s[i] <= '9';
    if ((!digit && s[i] != '-') || (i < SHAPE.size() && digit != (SHAPE[i] == '#'))) return false;
  }
  return true;
}

std::string regen_time(const std::string& id) {
  return id.substr(0, 4) + "-" + id.substr(4, 2) + "-" + id.substr(6, 2) + "T" + id.substr(9, 2) + ":" + id.substr(11, 2) + ":" +
         id.substr(13, 2) + "." + id.substr(16, 6) + "Z";
}

// The only names a record may hold. None of them has a folder in it.
bool is_regen_file(const std::string& name, const std::string& hash) {
  std::string owner, code;
  return name == hash + SNAPSHOT_EXT || name == hash + ".orig.skip" || (sub_track_name(name, owner, code) && owner == hash);
}

fs::path active_path(const fs::path& thumbDir, const std::string& name) {
  return name.ends_with(SNAPSHOT_EXT) ? thumbDir / UNDO_DIR / name : thumbDir / name;
}

using Files = std::map<std::string, std::string>;

// The whole subtitle state of a video: its tracks and its undo record, by name.
Files read_video_files(const fs::path& thumbDir, const std::string& hash) {
  Files out;
  for (const auto& e : fs::directory_iterator(thumbDir)) {
    std::string name = u8s(e.path().filename());
    if (is_regen_file(name, hash) && !name.ends_with(SNAPSHOT_EXT)) out[name] = read_bytes(e.path());
  }
  fs::path snap = undo_path(thumbDir, hash, SNAPSHOT_EXT);
  if (fs::exists(snap)) out[hash + SNAPSHOT_EXT] = read_bytes(snap);
  return out;
}

// A negative size means that the file is not there. The path of the copy is relative to the regen folder.
struct FileImage {
  long long size = -1;
  std::string sha, copy;
};

struct TxFile {
  std::string name;
  FileImage pre, post;
};

enum TxPhase { TX_PREPARED, TX_APPLIED, TX_ROLLED_BACK };
constexpr const char* TX_PHASE_NAMES[] = {"prepared", "applied", "rolled_back"};

struct RegenTx {
  std::string id, video, operation;
  int phase = TX_PREPARED;
  std::vector<TxFile> files;
};

struct Backup {
  std::string id, video;
  std::map<std::string, FileImage> files;
};

fs::path make_regen_dir(const fs::path& thumbDir, const std::string& id) {
  fs::path dir = thumbDir / REGEN_DIR;
  if (fs::create_directory(dir)) sync_parent(dir);
  dir /= id;
  if (!fs::create_directory(dir)) throw std::runtime_error(id + " already exists in " + REGEN_DIR);
  sync_parent(dir);
  return dir;
}

FileImage store_copy(const fs::path& dir, const std::string& name, const std::string& data) {
  FileImage f{static_cast<long long>(data.size()), sha256_hex(data), u8s(dir.filename()) + "/" + name};
  write_durable(dir / name, data);
  if (sha256_hex(read_bytes(dir / name)) != f.sha) throw std::runtime_error("the copy " + f.copy + " differs from its source");
  return f;
}

std::string load_copy(const fs::path& thumbDir, const FileImage& f) {
  std::string data = read_bytes(thumbDir / REGEN_DIR / f.copy);
  if (static_cast<long long>(data.size()) != f.size) throw std::runtime_error("the size of " + f.copy + " does not match");
  if (sha256_hex(data) != f.sha) throw std::runtime_error("the SHA-256 of " + f.copy + " does not match");
  return data;
}

std::string image_field(const char* key, const FileImage& f) {
  return std::string(key) + (f.size < 0 ? " absent\n" : " " + std::to_string(f.size) + " " + f.sha + " " + f.copy + "\n");
}

FileImage read_image(RecordReader& r, std::string_view key, const std::string& name) {
  RecordReader probe{r.s};
  if (probe.field(key) == "absent") {
    r = probe;
    return {};
  }
  std::vector<std::string> w = r.words(key, 3);
  std::size_t slash = w[2].find('/');
  std::string file = slash == std::string::npos ? std::string() : w[2].substr(slash + 1);
  if (!is_sha256(w[1]) || !is_regen_id(w[2].substr(0, slash)) || (file != name + PRE_EXT && file != name + NEW_EXT && file != name + BACKUP_EXT))
    throw std::runtime_error("the field " + std::string(key) + " of " + name + " is not valid");
  return {record_number(w[0], key), w[1], w[2]};
}

void save_tx(const fs::path& thumbDir, const RegenTx& t) {
  std::string s = std::string(TX_RECORD) + "\ntx_id " + t.id + "\nvideo_id " + t.video + "\noperation " + t.operation + "\nphase " +
                  TX_PHASE_NAMES[t.phase] + "\nfiles " + std::to_string(t.files.size()) + "\n";
  for (const TxFile& f : t.files) s += "file " + f.name + "\n" + image_field("pre", f.pre) + image_field("post", f.post);
  write_durable(tx_path(thumbDir, t.video), sealed(s));
}

RegenTx read_tx(const fs::path& thumbDir, const std::string& hash) {
  std::string data = read_bytes(tx_path(thumbDir, hash));
  try {
    RecordReader r{unsealed(data)};
    RegenTx t;
    if (r.line() != TX_RECORD) throw std::runtime_error("the record type is unknown");
    t.id = r.field("tx_id");
    t.video = r.field("video_id");
    t.operation = r.field("operation");
    std::string phase = r.field("phase");
    auto at = std::find(std::begin(TX_PHASE_NAMES), std::end(TX_PHASE_NAMES), phase);
    if (!is_regen_id(t.id)) throw std::runtime_error("the field tx_id is not valid");
    if (t.video != hash) throw std::runtime_error("it belongs to another video");
    if (t.operation != "restore" && t.operation != "regen") throw std::runtime_error("the operation is unknown");
    if (at == std::end(TX_PHASE_NAMES)) throw std::runtime_error("the phase is unknown");
    t.phase = int(at - std::begin(TX_PHASE_NAMES));
    long long count = r.number("files");
    while (!r.s.empty()) {
      TxFile f{r.field("file"), {}, {}};
      if (!is_regen_file(f.name, hash) || (!t.files.empty() && f.name <= t.files.back().name))
        throw std::runtime_error("the file name " + f.name + " is not allowed here");
      f.pre = read_image(r, "pre", f.name);
      f.post = read_image(r, "post", f.name);
      if (f.pre.size < 0 && f.post.size < 0) throw std::runtime_error(f.name + " is on neither side");
      t.files.push_back(std::move(f));
    }
    if (t.files.empty() || count != static_cast<long long>(t.files.size())) throw std::runtime_error("the number of files does not match");
    return t;
  } catch (const std::exception& e) {
    throw std::runtime_error(hash + TX_EXT + " is damaged: " + e.what());
  }
}

// A folder with a batch file is a backup and stays. A folder that a journal names is in use, so an unreadable journal keeps them all.
void clean_regen(const fs::path& thumbDir) {
  fs::path dir = thumbDir / REGEN_DIR;
  if (!fs::exists(dir)) return;
  try {
    std::set<std::string> used;
    std::vector<fs::path> folders;
    for (const auto& e : fs::directory_iterator(dir)) {
      std::string name = u8s(e.path().filename());
      if (name.ends_with(TX_EXT)) {
        RegenTx t = read_tx(thumbDir, name.substr(0, name.size() - std::string_view(TX_EXT).size()));
        used.insert(t.id);
        for (const TxFile& f : t.files)
          for (const FileImage* i : {&f.pre, &f.post}) used.insert(i->copy.substr(0, i->copy.find('/')));
      } else if (is_regen_id(name) && e.symlink_status().type() == fs::file_type::directory) {
        folders.push_back(e.path());
      }
    }
    for (const fs::path& f : folders)
      if (!used.count(u8s(f.filename())) && fs::symlink_status(f / BATCH_FILE).type() == fs::file_type::not_found) fs::remove_all(f);
  } catch (const std::exception& e) {
    warn(std::string("Unfinished folders in ") + THUMB_DIR + "/" + REGEN_DIR + " were not all deleted: " + e.what());
  }
}

// Both sides are copied and checked before the journal exists, and the journal is on the drive before an active file changes.
RegenTx start_tx(const fs::path& thumbDir, const std::string& hash, const char* operation, const Files& now, const Files& target) {
  RegenTx t{new_regen_id(), hash, operation, TX_PREPARED, {}};
  try {
    fs::path dir = make_regen_dir(thumbDir, t.id);
    std::map<std::string, TxFile> files;
    for (const auto& [name, data] : now) files[name].pre = store_copy(dir, name + PRE_EXT, data);
    for (const auto& [name, data] : target) files[name].post = store_copy(dir, name + NEW_EXT, data);
    for (const auto& [name, f] : files) t.files.push_back({name, f.pre, f.post});
    if (read_video_files(thumbDir, hash) != now) throw std::runtime_error("the subtitles were changed by another program meanwhile");
    save_tx(thumbDir, t);
  } catch (const std::exception& e) {
    clean_regen(thumbDir);
    throw std::runtime_error("the " + t.operation + " could not be prepared, so nothing was changed: " + e.what());
  }
  return t;
}

bool on_side(const Files& now, const std::string& name, const FileImage& side) {
  auto it = now.find(name);
  return it == now.end() ? side.size < 0 : side.sha == sha256_hex(it->second);
}

// A file that matches neither side is newer work of another program, so nothing is overwritten then.
void switch_files(const fs::path& thumbDir, RegenTx& t, FileImage TxFile::*side, const Files& data, TxPhase done) {
  Files now = read_video_files(thumbDir, t.video), rest = now;
  for (const TxFile& f : t.files) {
    if (!on_side(now, f.name, f.pre) && !on_side(now, f.name, f.post))
      throw std::runtime_error(f.name + " matches neither side of an interrupted " + t.operation);
    rest.erase(f.name);
  }
  if (!rest.empty()) throw std::runtime_error(rest.begin()->first + " is unknown to an interrupted " + t.operation);
  for (const TxFile& f : t.files) {
    if (on_side(now, f.name, f.*side)) continue;
    fs::path p = active_path(thumbDir, f.name);
    if ((f.*side).size < 0) {
      remove_durable(p);
      continue;
    }
    if (fs::create_directories(p.parent_path())) sync_parent(p.parent_path());
    if (f.name.ends_with(".vtt")) warn_times(f.name, data.at(f.name));
    write_durable(p, data.at(f.name));
  }
  if (read_video_files(thumbDir, t.video) != data) throw std::runtime_error("the subtitles are not as expected after the change");
  t.phase = done;
  save_tx(thumbDir, t);
}

std::optional<Files> load_side(const fs::path& thumbDir, const RegenTx& t, FileImage TxFile::*side, std::string& problem) {
  try {
    Files out;
    for (const TxFile& f : t.files)
      if ((f.*side).size >= 0) out[f.name] = load_copy(thumbDir, f.*side);
    return out;
  } catch (const std::exception& e) {
    problem = e.what();
    return std::nullopt;
  }
}

RegenTx recover_tx(const fs::path& thumbDir, const std::string& hash) {
  RegenTx t = read_tx(thumbDir, hash);
  if (t.phase != TX_PREPARED) return t;
  std::string newProblem, oldProblem;
  if (std::optional<Files> after = load_side(thumbDir, t, &TxFile::post, newProblem)) {
    switch_files(thumbDir, t, &TxFile::post, *after, TX_APPLIED);
  } else if (std::optional<Files> before = load_side(thumbDir, t, &TxFile::pre, oldProblem)) {
    warn(hash + ": " + newProblem + ", so the interrupted " + t.operation + " cannot be finished.");
    switch_files(thumbDir, t, &TxFile::pre, *before, TX_ROLLED_BACK);
  } else {
    throw std::runtime_error("an interrupted " + t.operation + " can be neither finished (" + newProblem + ") nor undone (" + oldProblem + ")");
  }
  return t;
}

// The journal goes first: without it the folder with the copies is only a leftover, but not the other way round.
void close_tx(const fs::path& thumbDir, const RegenTx& t) {
  remove_durable(tx_path(thumbDir, t.video));
  clean_regen(thumbDir);
}

struct Recovery {
  std::set<std::string> blocked, undone;
};

// Runs under sub.lock before any change to a track. The catalog is rebuilt at most once for all videos.
Recovery recover_all(const fs::path& root) {
  Recovery out;
  fs::path thumbDir = root / THUMB_DIR;
  std::map<std::string, std::set<std::string>> open;
  auto block = [&](const std::string& hash, const std::string& why) {
    out.blocked.insert(hash);
    warn(hash + ": " + why + ". Its subtitles are left alone until this is resolved, and its files in " + THUMB_DIR + "/" +
         (open[hash].count(TX_EXT) ? REGEN_DIR : UNDO_DIR) + " are kept.");
  };
  std::vector<fs::path> parts;
  for (const char* sub : {UNDO_DIR, REGEN_DIR}) {
    if (!fs::exists(thumbDir / sub)) continue;
    for (const auto& e : fs::directory_iterator(thumbDir / sub)) {
      std::string name = u8s(e.path().filename());
      if (name.size() < 17 || !is_hex16(name.substr(0, 16))) continue;
      std::string ext = name.substr(16);
      if (sub == REGEN_DIR ? ext == TX_EXT : ext == STAGE_EXT || ext == JOURNAL_EXT) open[name.substr(0, 16)].insert(ext);
      else if (ext.ends_with(".part")) parts.push_back(e.path());
    }
  }
  bool rebuild = false;
  std::vector<UndoTx> undos;
  std::vector<RegenTx> txs;
  for (const auto& [hash, exts] : open) {
    try {
      if (exts.size() > 1)
        throw std::runtime_error(exts.count(TX_EXT) ? "a restore or regeneration and another change were both interrupted"
                                                    : "both a fix and an undo were interrupted");
      if (exts.count(TX_EXT)) {
        txs.push_back(recover_tx(thumbDir, hash));
        rebuild = true;
      } else if (exts.count(STAGE_EXT)) {
        rebuild = recover_fix(thumbDir, hash) || rebuild;
      } else if (UndoTx j; recover_undo(thumbDir, hash, j)) {
        rebuild = rebuild || j.phase < CATALOG_REBUILT;
        undos.push_back(std::move(j));
      }
    } catch (const std::exception& e) {
      block(hash, e.what());
    }
  }
  try {
    if (rebuild) update_catalog(root);
  } catch (const std::exception& e) {
    warn(std::string("The catalog could not be updated: ") + e.what());
    for (const UndoTx& j : undos) block(j.video, "an interrupted undo waits for the catalog update");
    for (const RegenTx& t : txs) block(t.video, "an interrupted " + t.operation + " waits for the catalog update");
    undos.clear();
    txs.clear();
  }
  for (UndoTx& j : undos) {
    try {
      close_undo(thumbDir, j);
      out.undone.insert(j.video);
      std::printf("[INFO] %s: finished an interrupted undo.\n", j.video.c_str());
    } catch (const std::exception& e) {
      block(j.video, e.what());
    }
  }
  for (const RegenTx& t : txs) {
    try {
      close_tx(thumbDir, t);
      std::printf(t.phase == TX_APPLIED ? "[INFO] %s: finished an interrupted %s.\n"
                                        : "[INFO] %s: put back the subtitles from before an interrupted %s.\n",
                  t.video.c_str(), t.operation.c_str());
    } catch (const std::exception& e) {
      block(t.video, e.what());
    }
  }
  for (const fs::path& p : parts) {
    std::string name = u8s(p.filename());
    std::error_code ec;
    if (!out.blocked.count(name.substr(0, 16)) && !fs::remove(p, ec) && ec) warn("Cannot delete " + name + ": " + ec.message());
  }
  clean_regen(thumbDir);
  std::fflush(stdout);
  return out;
}

bool lock_ready(const os::FileLock& lock) {
  if (!lock.held()) std::printf(lock.busy ? LOCK_BUSY : "[ERROR] Cannot create %s/%s.\n", THUMB_DIR, SUB_LOCK);
  return lock.held();
}

int run_undo(const fs::path& root, const std::string& hash) {
  Recovery rec = recover_all(root);
  if (rec.blocked.count(hash)) return 1;
  if (rec.undone.count(hash)) {
    std::printf("[DONE] The undo of %s that was interrupted earlier is now complete.\n", hash.c_str());
    return 0;
  }
  if (!fs::exists(undo_path(root / THUMB_DIR, hash, SNAPSHOT_EXT))) {
    std::printf("[ERROR] %s has no fix to undo.\n", hash.c_str());
    return 1;
  }
  try {
    undo_fix(root, hash);
    return 0;
  } catch (const std::exception& e) {
    std::printf("[ERROR] %s: %s\n", hash.c_str(), e.what());
    note_unfinished(undo_path(root / THUMB_DIR, hash, JOURNAL_EXT));
    return 1;
  }
}

int run_recover(const fs::path& root) {
  std::size_t blocked = recover_all(root).blocked.size();
  if (blocked) std::printf("[ERROR] %zu videos need a manual check, see the warnings above.\n", blocked);
  else std::printf("[DONE] No interrupted change of subtitles is left.\n");
  return blocked ? 1 : 0;
}

Backup read_batch(const fs::path& dir) {
  std::string data = read_bytes(dir / BATCH_FILE);
  RecordReader r{unsealed(data)};
  Backup b;
  if (r.line() != BATCH_RECORD) throw std::runtime_error("the record type is unknown");
  b.id = r.field("tx_id");
  b.video = r.field("video_id");
  if (!is_regen_id(b.id) || b.id != u8s(dir.filename())) throw std::runtime_error("its tx_id does not match its folder");
  if (!is_hex16(b.video)) throw std::runtime_error("the field video_id is not valid");
  if (r.field("created_at") != regen_time(b.id)) throw std::runtime_error("its time does not match its tx_id");
  r.field("whisper");
  r.field("model");
  r.field("language");
  std::string snap = r.field("snap");
  long long count = r.number("files");
  while (!r.s.empty()) {
    std::vector<std::string> w = r.words("file", 4);
    if (!is_regen_file(w[0], b.video) || w[0].ends_with(".skip") || w[1] != w[0] + BACKUP_EXT || !is_sha256(w[3]) ||
        (!b.files.empty() && w[0] <= b.files.rbegin()->first))
      throw std::runtime_error("the file entry " + w[0] + " is not allowed");
    b.files[w[0]] = {record_number(w[2], "file"), w[3], b.id + "/" + w[1]};
  }
  if (count != static_cast<long long>(b.files.size())) throw std::runtime_error("the number of files does not match");
  if (!b.files.count(b.video + ".orig.vtt")) throw std::runtime_error("the original track is not in it");
  if (snap != (b.files.count(b.video + SNAPSHOT_EXT) ? "present" : "absent"))
    throw std::runtime_error("the field snap does not match the files");
  return b;
}

Files load_backup(const fs::path& thumbDir, const Backup& b) {
  Files out;
  for (const auto& [name, f] : b.files) out[name] = load_copy(thumbDir, f);
  return out;
}

// The name of the newest backup folder that is not certainly of another video. A damaged one counts too, so it is never passed over.
std::string newest_backup(const fs::path& thumbDir, const std::string& hash) {
  std::pair<bool, std::string> best;
  if (!fs::exists(thumbDir / REGEN_DIR)) return {};
  for (const auto& e : fs::directory_iterator(thumbDir / REGEN_DIR)) {
    if (e.symlink_status().type() != fs::file_type::directory || !fs::exists(e.path() / BATCH_FILE)) continue;
    std::string video;
    try {
      video = read_batch(e.path()).video;
    } catch (const std::exception&) {
      video.clear();
    }
    bool mine = video == hash, other = !video.empty();
    for (const auto& c : fs::directory_iterator(e.path())) {
      std::string name = u8s(c.path().filename());
      if (name.starts_with(hash + ".")) mine = true;
      else if (name.size() > 16 && name[16] == '.' && is_hex16(name.substr(0, 16))) other = true;
    }
    std::string name = u8s(e.path().filename());
    // A folder that was renamed has no known age, so it counts as the newest and is then refused.
    if (mine || !other) best = std::max(best, {!is_regen_id(name), name});
  }
  return best.second;
}

// Changes the files of a video from one checked state to another. After an error the old files are back, unless the journal is still
// there; then the next command finishes the change.
void replace_files(const fs::path& root, const std::string& hash, const char* operation, const Files& now, const Files& target) {
  fs::path thumbDir = root / THUMB_DIR;
  RegenTx t = start_tx(thumbDir, hash, operation, now, target);
  try {
    switch_files(thumbDir, t, &TxFile::post, target, TX_APPLIED);
  } catch (const std::exception& e) {
    warn(hash + ": " + e.what() + ". Putting back the subtitles from before the " + operation + ".");
    switch_files(thumbDir, t, &TxFile::pre, now, TX_ROLLED_BACK);
    close_tx(thumbDir, t);
    throw std::runtime_error(std::string("The ") + operation + " failed and the subtitles are as they were before it.");
  }
  update_catalog(root);
  close_tx(thumbDir, t);
}

int run_restore(const fs::path& root, const std::string& hash) {
  fs::path thumbDir = root / THUMB_DIR;
  if (recover_all(root).blocked.count(hash)) return 1;
  try {
    std::string id = newest_backup(thumbDir, hash);
    if (id.empty()) {
      std::printf("[ERROR] %s has no backup to restore.\n", hash.c_str());
      return 1;
    }
    Files target;
    try {
      Backup b = read_batch(thumbDir / REGEN_DIR / u8p(id));
      if (b.video != hash) throw std::runtime_error("it belongs to another video");
      target = load_backup(thumbDir, b);
      std::printf("[INFO] %s: the newest backup is %s, of %s.\n", hash.c_str(), id.c_str(), regen_time(id).c_str());
      std::fflush(stdout);
    } catch (const std::exception& e) {
      throw std::runtime_error("the newest backup " + id + " cannot be used: " + e.what() +
                               ". Nothing was changed, and no older backup was used instead.");
    }
    Files now = read_video_files(thumbDir, hash);
    if (now == target) {
      std::printf("[DONE] The subtitles of %s already match that backup; nothing was changed.\n", hash.c_str());
      return 0;
    }
    replace_files(root, hash, "restore", now, target);
    std::printf("[DONE] Restored %zu files of %s from the backup %s. The backup is kept.\n", target.size(), hash.c_str(), id.c_str());
    return 0;
  } catch (const std::exception& e) {
    std::printf("[ERROR] %s: %s\n", hash.c_str(), e.what());
    note_unfinished(tx_path(thumbDir, hash));
    return 1;
  }
}

struct Pruned {
  std::string text;
  std::vector<Cue> removed;
};

// Copies the blocks that stay byte for byte. Only no_letter_or_digit is used: the other rules judged whole cues with their raw times
// and neighbours, and a saved cue can be a piece of a longer one with a later start.
Pruned prune_track(const std::string& data) {
  Vtt v;
  if (!parse_vtt(data.starts_with("\xEF\xBB\xBF") ? data.substr(3) : data, v)) throw std::runtime_error("orig.vtt is not WebVTT");
  std::vector<std::size_t> starts;
  bool blank = true;
  for (std::size_t pos = 0; pos < data.size();) {
    std::size_t eol = data.find('\n', pos), end = eol == std::string::npos ? data.size() : eol + 1;
    bool empty = std::string_view(data).substr(pos, end - pos).find_first_not_of("\r\n") == std::string_view::npos;
    if (blank && !empty) starts.push_back(pos);
    blank = empty;
    pos = end;
  }
  starts.push_back(data.size());
  Pruned p;
  p.text = data.substr(0, starts[1]);
  for (std::size_t i = 1; i + 1 < starts.size(); i++) {
    std::string block = data.substr(starts[i], starts[i + 1] - starts[i]);
    long long start = 0, end = 0;
    parse_vtt("WEBVTT\n\n" + block, v);
    if (v.markerOk && v.cues.size() == 1 && cue_times(v.cues[0], start, end) && no_letter_or_digit(v.cues[0]))
      p.removed.push_back(std::move(v.cues[0]));
    else p.text += block;
  }
  return p;
}

// A translation records the SHA-256 of its original, so a changed original makes it stale without any new mark.
void print_translations(const fs::path& thumbDir, const std::string& hash) {
  std::set<std::string> codes;
  for (const auto& e : fs::directory_iterator(thumbDir)) {
    std::string owner, code;
    if (sub_track_name(u8s(e.path().filename()), owner, code) && owner == hash && code != "orig") codes.insert(code);
  }
  for (const std::string& code : codes) {
    SubSource state = sub_source_state(thumbDir, hash, code);
    if (state == SubSource::Fresh) std::printf("  the %s translation no longer matches afterwards and is listed as outdated\n", code.c_str());
    if (state == SubSource::Legacy) std::printf("  the %s translation has no record of its original, so it cannot be listed as outdated\n", code.c_str());
  }
}

int refilter(const fs::path& root, bool dryRun) {
  fs::path thumbDir = root / THUMB_DIR;
  std::set<std::string> hashes;
  if (!dryRun) recover_all(root);
  for (const auto& e : fs::directory_iterator(thumbDir)) {
    std::string hash, code;
    if (sub_track_name(u8s(e.path().filename()), hash, code) && code == "orig") hashes.insert(hash);
  }
  std::size_t cues = 0, tracks = 0, failed = 0;
  for (const std::string& hash : hashes) {
    try {
      if (std::string open = unfinished(thumbDir, hash); !open.empty()) throw std::runtime_error(open);
      Tracks now = read_tracks(thumbDir, hash);
      if (now.found.size() != 1) throw std::runtime_error(now.found.empty() ? "orig.vtt is missing" : "orig.vtt and orig.skip both exist");
      Pruned p = prune_track(now.vtt);
      if (p.removed.empty()) continue;
      std::printf("%s: %zu cues without a letter or digit\n", hash.c_str(), p.removed.size());
      for (const Cue& c : p.removed) std::printf("  %s  %s\n", c.timing.c_str(), c.text.empty() ? "(empty)" : one_line(c.text).c_str());
      print_translations(thumbDir, hash);
      warn_times(hash + ".orig.vtt", p.text);
      if (!dryRun) write_durable(track_path(thumbDir, hash, "vtt"), p.text);
      cues += p.removed.size();
      tracks++;
    } catch (const std::exception& e) {
      warn(hash + ": " + e.what() + " (this track was not changed)");
      failed++;
    }
  }
  if (dryRun)
    std::printf("[DONE] Dry run: %zu cues in %zu of %zu tracks would be removed, %zu tracks could not be checked. Nothing was changed.\n", cues,
                tracks, hashes.size(), failed);
  else
    std::printf("[DONE] Removed %zu cues from %zu of %zu tracks, %zu tracks failed.\n", cues, tracks, hashes.size(), failed);
  if (tracks && !dryRun) update_catalog(root);
  return failed ? 1 : 0;
}

// Read-only commands must not create the lock file. A file that can be opened is a leftover of a power loss, not a running command.
bool folder_free(const fs::path& root) {
  fs::path lock = root / THUMB_DIR / SUB_LOCK;
  if (!fs::exists(lock) || std::ifstream(lock)) return true;
  std::printf("%s", LOCK_BUSY);
  return false;
}

int run_refilter(const fs::path& root, bool dryRun) {
  if (!fs::exists(root / THUMB_DIR)) {
    std::printf("[INFO] There are no subtitle tracks in this folder.\n");
    return 0;
  }
  if (dryRun) return folder_free(root) ? refilter(root, true) : 1;
  os::FileLock lock(root / THUMB_DIR / SUB_LOCK);
  return lock_ready(lock) && names_ready(root) ? refilter(root, false) : 1;
}

std::map<std::string, std::set<std::string>> list_tracks(const fs::path& thumbDir) {
  std::map<std::string, std::set<std::string>> out;
  for (const auto& e : fs::directory_iterator(thumbDir)) {
    std::string hash, code;
    if (sub_track_name(u8s(e.path().filename()), hash, code)) out[hash].insert(code);
  }
  return out;
}

std::string translation_list(const fs::path& thumbDir, const std::string& hash, const std::set<std::string>& codes) {
  std::string out;
  for (const std::string& code : codes) {
    if (code == "orig") continue;
    SubSource state = sub_source_state(thumbDir, hash, code);
    out += (out.empty() ? "" : ",") + code +
           (state == SubSource::Stale ? "(outdated)" : state == SubSource::Fresh ? "" : "(unchecked)");
  }
  return out.empty() ? "-" : out;
}

enum class TrackVersion { NoTrack, NoSpeech, Unknown, Legacy, Outdated, Current, Newer };
constexpr const char* VERSION_NAMES[] = {"-", "-", "Unknown", "Legacy", "Outdated", "Current", "Newer"};

struct ListedVideo {
  std::string rel, hash, name, lang, whisper, problem;
  TrackId track;
  TrackVersion version = TrackVersion::Unknown;
  bool unread = false;
};

// Empty, with the reason, when it cannot be compared with the version in a track.
std::string local_release(const fs::path& root, std::string& why) {
  fs::path cli = os::find_program(root / WHISPER_DIR, "whisper-cli");
  if (cli.empty()) {
    why = "whisper-cli was not found";
    return {};
  }
  WhisperVersion v = whisper_version(cli);
  if (v.known && !v.dev) return v.text;
  why = v.known ? "whisper-cli is the development build " + v.text : v.problem;
  return {};
}

// The order of the checks is the priority: a video marked as no speech stays out, and a file that cannot be read is never Legacy.
void classify_track(const fs::path& root, const std::string& local, ListedVideo& v) {
  fs::path thumbDir = root / THUMB_DIR, vttPath = track_path(thumbDir, v.hash, "vtt");
  bool skip = false;
  try {
    skip = fs::exists(track_path(thumbDir, v.hash, "skip"));
    if (skip) v.version = TrackVersion::NoSpeech;
    if (!fs::exists(vttPath)) {
      v.lang = skip ? "no speech" : "none";
      if (!skip) v.version = TrackVersion::NoTrack;
      return;
    }
    std::string data = read_bytes(vttPath);
    v.track = {"vtt", sha256_hex(data)};
    Vtt t;
    bool isVtt = parse_vtt(data.starts_with("\xEF\xBB\xBF") ? data.substr(3) : data, t);
    v.lang = !isVtt ? "damaged" : t.lang.empty() ? "unknown" : t.lang;
    v.whisper = t.whisper;
    if (skip) {
      v.problem = "orig.vtt and orig.skip both exist";
    } else if (!isVtt) {
      v.problem = "orig.vtt is not WebVTT";
      v.unread = true;
    } else if (!std::ifstream(root / u8p(v.rel))) {
      v.problem = "the video file cannot be opened";
      v.unread = true;
    } else if (!t.markerOk) {
      v.problem = "the line NOTE LocalReel-Whisper-Version in orig.vtt is damaged, doubled or in the wrong place";
    } else if (t.whisper.empty()) {
      v.version = TrackVersion::Legacy;
    } else if (!local.empty()) {
      auto made = release_numbers(t.whisper), now = release_numbers(local);
      v.version = made < now ? TrackVersion::Outdated : made == now ? TrackVersion::Current : TrackVersion::Newer;
    }
  } catch (const std::exception& e) {
    v.lang = "unreadable";
    v.problem = e.what();
    v.unread = !skip;
  }
}

std::vector<ListedVideo> classify_videos(const fs::path& root, const std::string& local) {
  Manifest m = read_manifest(root);
  std::vector<ListedVideo> videos;
  for (const SubVideo& v : list_videos(root, m)) {
    ListedVideo& x = videos.emplace_back();
    x.rel = v.rel;
    x.hash = v.hash;
    x.name = original_name(m, v.rel);
    classify_track(root, local, x);
  }
  std::sort(videos.begin(), videos.end(), [](const ListedVideo& a, const ListedVideo& b) { return a.name < b.name; });
  for (const ListedVideo& v : videos)
    if (!v.problem.empty()) warn(v.hash + ": " + v.problem);
  return videos;
}

std::map<std::string, std::string> translation_lists(const fs::path& thumbDir) {
  std::map<std::string, std::string> out;
  if (fs::exists(thumbDir))
    for (const auto& [hash, codes] : list_tracks(thumbDir)) out[hash] = translation_list(thumbDir, hash, codes);
  return out;
}

int list_languages(const fs::path& root) {
  if (!folder_free(root)) return 1;
  fs::path thumbDir = root / THUMB_DIR;
  std::map<std::string, std::string> pins = read_pins(thumbDir);
  std::string why, local = local_release(root, why);
  std::vector<ListedVideo> videos = classify_videos(root, local);
  std::map<std::string, std::string> translations = translation_lists(thumbDir);
  std::size_t width = std::string_view("Translations").size(), versionWidth = std::string_view("Whisper").size();
  for (const auto& [hash, list] : translations) width = std::max(width, list.size());
  auto version = [](const ListedVideo& v) { return VERSION_NAMES[int(v.version)] + (v.whisper.empty() ? "" : " " + v.whisper); };
  bool versioned = false, unreadable = false;
  for (const ListedVideo& v : videos) {
    versionWidth = std::max(versionWidth, version(v).size());
    versioned = versioned || !v.whisper.empty();
    unreadable = unreadable || v.lang == "unreadable";
  }
  if (versioned && local.empty()) warn("The local Whisper version is unknown (" + why + "), so no recorded version can be compared with it.");
  std::printf("%-16s  %-10s  %-6s  %-*s  %-*s  %s\n", "ID", "Subtitles", "Pinned", int(width), "Translations", int(versionWidth), "Whisper",
              "Video");
  for (const ListedVideo& v : videos) {
    auto pin = pins.find(v.hash);
    auto tr = translations.find(v.hash);
    std::printf("%s  %-10s  %-6s  %-*s  %-*s  %s\n", v.hash.c_str(), v.lang.c_str(), pin == pins.end() ? "-" : pin->second.c_str(),
                int(width), tr == translations.end() ? "-" : tr->second.c_str(), int(versionWidth), version(v).c_str(), v.name.c_str());
  }
  return unreadable ? 1 : 0;
}

// Only the last fix of a video is recorded, so an empty answer does not mean that the track was never fixed.
std::string last_fix(const fs::path& thumbDir, const ListedVideo& v) {
  try {
    if (std::string open = unfinished(thumbDir, v.hash); !open.empty()) return open;
    fs::path p = undo_path(thumbDir, v.hash, SNAPSHOT_EXT);
    if (!fs::exists(p)) return {};
    FixTx t = read_fix(p, v.hash);
    std::string part = timestamp(t.fromMs) + " - " + timestamp(t.toMs);
    return t.post == v.track ? "the last fix (" + part + ") is in this track" : "the track changed after its last fix (" + part + ")";
  } catch (const std::exception& e) {
    return std::string("the record of its last fix cannot be used: ") + e.what();
  }
}

struct Candidates {
  std::vector<ListedVideo> videos;
  std::size_t tracks = 0, unread = 0, counts[std::size(VERSION_NAMES)]{};
};

// A video marked as no speech or without subtitles is not a track.
constexpr TrackVersion TRACK_VERSIONS[] = {TrackVersion::Current, TrackVersion::Outdated, TrackVersion::Legacy, TrackVersion::Newer,
                                           TrackVersion::Unknown};

Candidates print_candidates(const fs::path& root, const std::string& local, const std::string& which) {
  fs::path thumbDir = root / THUMB_DIR;
  std::vector<ListedVideo> videos = classify_videos(root, local);
  std::map<std::string, std::string> translations = translation_lists(thumbDir);
  Candidates out;
  for (const ListedVideo& v : videos) {
    out.counts[int(v.version)]++;
    out.unread += v.unread;
    if (v.version == TrackVersion::Outdated || (v.version == TrackVersion::Legacy && which == "all")) out.videos.push_back(v);
  }
  auto count = [&](TrackVersion s) { return out.counts[int(s)]; };
  out.tracks = videos.size() - count(TrackVersion::NoSpeech) - count(TrackVersion::NoTrack);
  for (TrackVersion s : TRACK_VERSIONS)
    std::printf("%-8s  %zu\n", VERSION_NAMES[int(s)], count(s));
  std::printf("[INFO] Left out: %zu videos marked as no speech, %zu videos without subtitles.\n", count(TrackVersion::NoSpeech),
              count(TrackVersion::NoTrack));
  std::printf("[INFO] Candidates for --regenerate %s: %zu\n", which.c_str(), out.videos.size());
  std::size_t unchecked = 0, fixes = 0;
  for (const ListedVideo& v : out.videos) {
    std::printf("%s  %-8s  %-7s  %s\n", v.hash.c_str(), VERSION_NAMES[int(v.version)], v.whisper.empty() ? "-" : v.whisper.c_str(),
                v.name.c_str());
    const std::string& list = translations[v.hash];
    if (list.find("(unchecked)") != std::string::npos) {
      std::printf("  translations: %s\n", list.c_str());
      unchecked++;
    }
    std::string fix = last_fix(thumbDir, v);
    if (fix.empty()) continue;
    std::printf("  %s\n", fix.c_str());
    fixes++;
  }
  if (unchecked)
    std::printf("[INFO] %zu candidates have an unchecked translation, so it is not known whether it matches its original.\n", unchecked);
  if (fixes)
    std::printf("[INFO] %zu candidates have a record of a fix. Only the last fix of a video is recorded, so this does not count every fixed "
                "video.\n",
                fixes);
  return out;
}

std::string srt_text(const std::vector<Cue>& cues) {
  std::string o;
  std::size_t n = 0;
  for (const Cue& c : cues) {
    long long start = 0, end = 0;
    if (c.text.empty() || !cue_times(c, start, end)) continue;
    o += std::to_string(++n) + "\n" + replace_all(timestamp(start) + " --> " + timestamp(end), ".", ",") + "\n" + c.text + "\n\n";
  }
  return o;
}

std::string ass_time(long long ms) {
  long long cs = (ms + 5) / 10;
  char b[32];
  std::snprintf(b, sizeof b, "%lld:%02lld:%02lld.%02lld", cs / 360000, cs / 6000 % 60, cs / 100 % 60, cs % 100);
  return b;
}

// In ASS braces hold style commands and a backslash with N, n or h is a code. An invisible word joiner after the backslash keeps it text.
std::string ass_escape(const std::string& text) {
  std::string o = replace_all(text, "\\", "\\\xE2\x81\xA0");
  return replace_all(replace_all(replace_all(o, "{", "\\{"), "}", "\\}"), "\n", "\\N");
}

std::string ass_text(const std::vector<Cue>& cues) {
  std::string o =
      "[Script Info]\nScriptType: v4.00+\nPlayResX: 1920\nPlayResY: 1080\nWrapStyle: 0\nScaledBorderAndShadow: yes\n\n"
      "[V4+ Styles]\n"
      "Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, "
      "ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding\n"
      "Style: Default,Arial,64,&H00FFFFFF,&H00FFFFFF,&H00000000,&H80000000,0,0,0,0,100,100,0,0,1,3,1,2,60,60,50,1\n\n"
      "[Events]\nFormat: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n";
  for (const Cue& c : cues) {
    long long start = 0, end = 0;
    if (c.text.empty() || !cue_times(c, start, end)) continue;
    o += "Dialogue: 0," + ass_time(start) + "," + ass_time(end) + ",Default,,0,0,0,," + ass_escape(c.text) + "\n";
  }
  return o;
}

struct Exported {
  std::size_t written = 0, same = 0, kept = 0, outdated = 0, failed = 0;
};

// The original name comes from manifest.json, so it must not lead out of the export folder.
fs::path export_base(const std::string& name) {
  fs::path p = u8p(name).lexically_normal();
  if (p.empty() || p.has_root_path() || *p.begin() == "..") throw std::runtime_error("its original name in manifest.json is not a path inside the collection");
  return p;
}

void export_track(const fs::path& thumbDir, const std::string& hash, const std::string& code, const std::set<std::string>& codes,
                  const fs::path& base, const SubOptions& o, Exported& sum) {
  std::string data = read_file(thumbDir / (hash + "." + code + ".vtt"));
  Vtt v;
  if (!parse_vtt(data, v)) throw std::runtime_error(code + ".vtt is not WebVTT");
  std::size_t untimed = std::size_t(std::count_if(v.cues.begin(), v.cues.end(), [](const Cue& c) {
    long long start = 0, end = 0;
    return !cue_times(c, start, end);
  }));
  if (untimed) warn(hash + ": " + std::to_string(untimed) + " lines of " + code + ".vtt have an unreadable time and are left out.");
  if (code != "orig" && sub_source_state(thumbDir, hash, code) == SubSource::Stale) sum.outdated++;
  std::string lang = code != "orig" ? code : v.lang.empty() || codes.count(v.lang) ? "orig" : v.lang;
  fs::path out = base;
  out += u8p("." + lang + "." + o.exportAs);
  std::string text = o.exportAs == "srt" ? srt_text(v.cues) : ass_text(v.cues);
  if (fs::exists(out)) {
    if (read_bytes(out) == text) {
      sum.same++;
      return;
    }
    if (!o.force) {
      std::printf("  kept, because it differs: %s\n", u8s(out.lexically_relative(thumbDir.parent_path())).c_str());
      sum.kept++;
      return;
    }
  }
  fs::create_directories(out.parent_path());
  write_atomic(out, text);
  sum.written++;
}

int export_tracks(const fs::path& root, const SubOptions& o) {
  fs::path thumbDir = root / THUMB_DIR;
  if (!fs::exists(thumbDir)) {
    std::printf("[INFO] There are no subtitle tracks in this folder.\n");
    return 0;
  }
  os::FileLock lock(thumbDir / SUB_LOCK);
  if (!lock_ready(lock)) return 1;
  std::map<std::string, std::set<std::string>> tracks = list_tracks(thumbDir);
  Manifest m = read_manifest(root);
  std::vector<SubVideo> videos = list_videos(root, m);
  // Players find a subtitle file by the name without extension. a.mp4 and a.webm in one folder keep their extension instead.
  auto stem_key = [](const std::string& name) { return lower_ascii(u8s(u8p(name).replace_extension())); };
  std::map<std::string, int> stems;
  for (const SubVideo& v : videos)
    if (tracks.count(v.hash)) stems[stem_key(original_name(m, v.rel))]++;
  Exported sum;
  for (const SubVideo& v : videos) {
    auto codes = tracks.find(v.hash);
    if (codes == tracks.end()) continue;
    std::string name = original_name(m, v.rel);
    for (const std::string& code : codes->second) {
      try {
        if (std::string open = unfinished(thumbDir, v.hash); !open.empty()) throw std::runtime_error(open + "; run sub again");
        fs::path base = root / EXPORT_DIR / export_base(name);
        if (stems[stem_key(name)] == 1) base.replace_extension();
        export_track(thumbDir, v.hash, code, codes->second, base, o, sum);
      } catch (const std::exception& e) {
        warn(v.hash + " (" + code + "): " + e.what() + " (not exported)");
        sum.failed++;
      }
    }
  }
  if (sum.outdated) warn(std::to_string(sum.outdated) + " exported translations are outdated; their original subtitles changed afterwards.");
  if (sum.kept) std::printf("[INFO] Files that differ were not replaced. Add --force to replace them.\n");
  std::printf("[DONE] Export to %s: %zu files written, %zu unchanged, %zu kept, %zu failed.\n", EXPORT_DIR, sum.written, sum.same, sum.kept,
              sum.failed);
  return sum.failed ? 1 : 0;
}

bool fix_part(Run& r, const std::vector<SubVideo>& videos, const std::string& base) {
  const SubOptions& o = r.o;
  auto v = std::find_if(videos.begin(), videos.end(), [&](const SubVideo& x) { return x.hash == o.fix; });
  if (v == videos.end()) {
    warn(o.fix + ": no video with this id in the collection.");
    return false;
  }
  long long fromMs = 0, toMs = 0;
  if (!parse_clock(o.from, fromMs) || !parse_clock(o.to, toMs)) throw std::logic_error("unchecked --from or --to");
  Tracks before = read_tracks(r.thumbDir, v->hash);
  if (before.found.size() > 1) {
    warn(v->hash + ": orig.vtt and orig.skip both exist, so the current subtitles are unclear. Delete the wrong one, or run sub --force.");
    return false;
  }
  if (before.found.empty()) {
    warn(v->hash + ": this video has no subtitle track yet; run Auto Subtitles (sub) for the whole video first.");
    return false;
  }
  bool hasOrig = before.found[0].state == "vtt";
  Vtt orig;
  if (hasOrig && !parse_vtt(before.vtt.starts_with("\xEF\xBB\xBF") ? before.vtt.substr(3) : before.vtt, orig)) {
    warn(v->hash + ": orig.vtt is not WebVTT; run sub --force to rebuild it.");
    return false;
  }
  if (!orig.markerOk) {
    warn(v->hash + ": the line NOTE LocalReel-Whisper-Version in orig.vtt is damaged, doubled or in the wrong place, and a fix would "
                   "lose it. Nothing was changed. Correct or delete that line, then fix the part again.");
    return false;
  }
  auto pin = r.pins.find(v->hash);
  std::string lang = o.lang != "auto" ? o.lang : pin != r.pins.end() ? pin->second : is_whisper_lang(orig.lang) ? orig.lang : "auto";
  if (!hasOrig && lang == "auto") {
    warn(v->hash + ": this video is marked as no speech, so its language is unknown. Choose the spoken language in Source "
                   "language instead of Auto-detect, then fix the part again.");
    return false;
  }
  std::printf("[INFO] Part %s - %s, source language %s.\n", timestamp(fromMs).c_str(), timestamp(toMs).c_str(), lang.c_str());
  std::fflush(stdout);
  fs::path wav = r.thumbDir / (base + ".wav");
  int a = extract_timed(r, r.root / u8p(v->rel), wav, fromMs, toMs - fromMs);
  if (a < 0) warn(v->hash + ": the video has no audio stream.");
  if (a <= 0) return false;
  if (fs::file_size(wav) < MIN_PART_WAV_BYTES) {
    warn("The part starts at or after the end of the video; pick a start time inside the video.");
    return false;
  }
  Decode d;
  d.base = base;
  if (lang == "auto") detect_languages(r, {&d});
  if (!d.error.empty()) {
    warn(v->hash + ": " + d.error + ". Nothing was changed.");
    return false;
  }
  if (!run_whisper(r, d, run_lang(d, lang), false)) return false;
  Timer t(r.times.post);
  Vtt& part = d.vtt;
  drop_bad_cues(part, fromMs);
  move_to_speech(part.cues, toMs - fromMs);
  std::erase_if(part.cues, [&](Cue& c) { return !shift_cue(c, fromMs); });
  check_times(part.cues, std::min(toMs, fromMs + wav_ms(wav)), "the new part");
  std::vector<Cue> cues, added = screen_cues(part.cues);
  if (hasOrig) check_times(orig.cues, 0, "the old track");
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
  auto after = std::find_if(cues.begin(), cues.end(), [&](const Cue& c) { return cue_start(c) >= toMs; });
  cues.insert(after, added.begin(), added.end());
  orig.cues = std::move(cues);
  if (std::string fault = time_fault(orig.cues, 0); !fault.empty()) throw std::runtime_error("the fixed track has a wrong time: " + fault);
  if (!hasOrig) orig.whisper = part.whisper;
  if (orig.lang.empty()) orig.lang = lang != "auto" ? from_whisper_lang(lang) : d.detected;
  if (removed)
    std::printf("  removed %zu old cues between %s and %s\n", removed, timestamp(removedFrom).c_str(), timestamp(removedTo).c_str());
  std::printf("  added %zu new cues\n", added.size());
  std::string text = orig.cues.empty() ? std::string() : vtt_text(orig);
  FixTx tx{new_tx_id(), v->hash, fromMs, toMs, std::time(nullptr), before.found[0], {orig.cues.empty() ? "skip" : "vtt", sha256_hex(text)}};
  if (tx.post == tx.pre || (!hasOrig && orig.cues.empty())) {
    std::printf("[DONE] The part %s - %s of %s gave the same subtitles; nothing was changed.\n", timestamp(fromMs).c_str(),
                timestamp(toMs).c_str(), v->hash.c_str());
    return true;
  }
  if (!read_tracks(r.thumbDir, v->hash).only(tx.pre)) {
    warn(v->hash + ": the subtitles were changed by another program during the fix. Nothing was changed; fix the part again.");
    return false;
  }
  tx.preMtime = os::mtime_ticks(track_path(r.thumbDir, v->hash, tx.pre.state));
  if (hasOrig) tx.body = std::move(before.vtt);
  else tx.body = read_bytes(track_path(r.thumbDir, v->hash, "skip"));
  commit_fix(r.thumbDir, tx, text);
  if (hasOrig && orig.cues.empty()) std::printf("  no cue left in the track; the video is now marked as no speech\n");
  std::printf("[DONE] Fixed the part %s - %s of %s.\n", timestamp(fromMs).c_str(), timestamp(toMs).c_str(), v->hash.c_str());
  return true;
}

void print_status(const SubStatus& s, bool ollamaUp, bool ollamaModel, const std::string& model) {
  std::printf("RAM         : %llu MB\n", (unsigned long long)s.hw.ramMB);
  std::printf("CPU threads : %u\n", s.hw.threads);
  if (!s.vramMB) std::printf("NVIDIA GPU  : not detected%s\n", s.gpuProblem.empty() ? " (nvidia-smi not found on PATH)" : "");
  else std::printf("NVIDIA GPU  : %s, %llu MB VRAM, %s\n", s.gpu.c_str(), (unsigned long long)s.vramMB,
                   s.vramFreeMB < 0 ? "free VRAM unknown" : (std::to_string(s.vramFreeMB) + " MB free").c_str());
  if (!s.gpuProblem.empty()) std::printf("GPU problem : %s\n", s.gpuProblem.c_str());
  std::printf("Hardware    : %s\n", s.gpuOk ? "eligible (GPU mode)" : s.cpuOk ? "eligible (CPU-only mode)" : "not eligible");
  std::printf("ffmpeg      : %s\n", s.ffmpeg.empty() ? "not found" : "found");
  WhisperVersion v;
  if (!s.whisper.empty()) v = whisper_version(s.whisper);
  std::printf("whisper-cli : %s\n", s.whisper.empty() ? "not found"
                                   : v.known        ? ("found, its library reports version " + v.text).c_str()
                                                    : ("found, version " + v.text + " (" + v.problem + ")").c_str());
  std::printf("Model in use: %s\n", s.model.empty() ? "not found" : u8s(s.model.filename()).c_str());
  for (const SubModel& m : s.models)
    std::printf("  %-14s: %s%s%s%s\n", m.name.c_str(), m.installed ? "ready" : "not downloaded",
                m.supported || !(s.gpuOk || s.cpuOk) ? "" : (", not for this PC: needs " + model_needs(m.name)).c_str(),
                m.name == sub_recommended_model(s) ? ", recommended for this PC" : "", m.translates ? "" : ", cannot translate to English");
  std::printf("Ollama      : %s\n", !ollamaUp ? "not running (only needed for --translate other than en)"
                                     : ollamaModel ? "running, model installed" : "running, model not installed");
  std::printf("Ollama model: %s\n", model.c_str());
}

void print_mode(const SubStatus& s, bool gpu) {
  if (gpu) std::printf("[INFO] GPU mode: %s, %llu MB VRAM.\n", s.gpu.c_str(), (unsigned long long)s.vramMB);
  else std::printf("[INFO] CPU-only mode: %u threads, %llu MB RAM.\n", s.hw.threads, (unsigned long long)s.hw.ramMB);
}

struct Regen {
  enum State { Waiting, Done, Failed, Skipped };
  ListedVideo video;
  std::string lang, backup, reason, source;
  std::map<std::string, std::string> files;
  State state = Waiting;
};
constexpr const char* REGEN_NAMES[] = {"not processed", "done", "failed", "skipped"};

std::vector<Regen> regen_list(Candidates& c, const SubOptions& o, const std::map<std::string, std::string>& pins) {
  std::vector<Regen> list;
  for (ListedVideo& v : c.videos) {
    Regen& g = list.emplace_back();
    auto pin = pins.find(v.hash);
    g.lang = o.lang != "auto" ? o.lang : pin != pins.end() ? pin->second : is_whisper_lang(v.lang) ? v.lang : "auto";
    g.video = std::move(v);
  }
  return list;
}

void print_regen_settings(const std::string& model, const std::vector<Regen>& list) {
  std::map<std::string, std::size_t> langs;
  for (const Regen& g : list)
    if (g.state != Regen::Skipped) langs[g.lang]++;
  std::string spoken;
  for (const auto& [lang, n] : langs) spoken += (spoken.empty() ? "" : ", ") + lang + " (" + std::to_string(n) + ")";
  std::printf("[INFO] Whisper model: %s. Source language: %s.\n", model.empty() ? "-" : model.c_str(), spoken.empty() ? "-" : spoken.c_str());
  std::printf("[INFO] Backups: %s/%s\n", THUMB_DIR, REGEN_DIR);
}

// The ID of a video comes from its path, so its content is bound here. Eight parts are read, because hashing whole videos would take
// minutes for a long list.
std::string video_state(const fs::path& p) {
  constexpr std::uintmax_t PARTS = 8, PART_BYTES = 256u << 10;
  std::string state = file_state(p), data;
  std::vector<char> buf(PART_BYTES);
  std::uintmax_t size = fs::file_size(p), last = size > PART_BYTES ? size - PART_BYTES : 0;
  std::ifstream in(p, std::ios::binary);
  for (std::uintmax_t i = 0; i < PARTS; i++) {
    std::uintmax_t at = last / (PARTS - 1) * i, want = std::min(size, PART_BYTES);
    if (i == PARTS - 1) at = last;
    if (!in.seekg(std::streamoff(at)) || !in.read(buf.data(), std::streamsize(want))) throw std::runtime_error("the video file cannot be read");
    data.append(buf.data(), std::size_t(want));
  }
  return state + " " + sha256_hex(data);
}

std::map<std::string, std::string> file_hashes(const Files& files) {
  std::map<std::string, std::string> out;
  for (const auto& [name, data] : files) out[name] = sha256_hex(data);
  return out;
}

void read_state(const fs::path& root, Regen& g) {
  g.source = video_state(root / u8p(g.video.rel));
  g.files = file_hashes(read_video_files(root / THUMB_DIR, g.video.hash));
}

// Everything that a regeneration was approved for. The videos keep the state that went into the hash.
std::string plan_sha(const fs::path& root, const SubOptions& o, const std::string& version, const RunFiles& files, const Candidates& c,
                     std::vector<Regen>& list) {
  if (list.empty()) throw std::runtime_error("There are no candidates.");
  std::string s = "LOCALREEL-PLAN 1\nscope " + o.regenerate + "\nwhisper " + version + "\n";
  for (const auto& [name, state] : files) s += "program " + name + " " + state + "\n";
  for (TrackVersion v : TRACK_VERSIONS) s += std::string(VERSION_NAMES[int(v)]) + " " + std::to_string(c.counts[int(v)]) + "\n";
  s += "unread " + std::to_string(c.unread) + "\n";
  for (Regen& g : list) {
    read_state(root, g);
    s += "video " + g.video.hash + " " + VERSION_NAMES[int(g.video.version)] + " " + (g.video.whisper.empty() ? "-" : g.video.whisper) + " " +
         g.lang + "\npath " + g.video.rel + "\nsource " + g.source + "\n";
    for (const auto& [name, sha] : g.files) s += "file " + name + " " + sha + "\n";
  }
  return sha256_hex(s);
}

int list_regeneration(const fs::path& root, const SubOptions& o) {
  if (!folder_free(root)) return 1;
  std::string why, local = local_release(root, why);
  if (local.empty()) warn("The local Whisper version is unknown (" + why + "), so no recorded version can be compared with it.");
  else std::printf("[INFO] Local Whisper version: %s.\n", local.c_str());
  SubStatus s = sub_status(root);
  warn_gpu_problem(s);
  std::string problem = sub_problem(s, o.model, {}), sha;
  if (problem.empty()) s.model = sub_run_model(s, o.model, {});
  else s.model.clear();
  std::map<std::string, std::string> pins;
  try {
    pins = read_pins(root / THUMB_DIR);
  } catch (const std::exception& e) {
    if (problem.empty()) problem = e.what();
  }
  Candidates c = print_candidates(root, local, o.regenerate);
  std::vector<Regen> list = regen_list(c, o, pins);
  print_regen_settings(u8s(s.model.filename()), list);
  try {
    require_finished(root / THUMB_DIR);
    if (!problem.empty()) throw std::runtime_error(problem);
    if (!is_release(local)) throw std::runtime_error("The local Whisper has no release version X.Y.Z that can be proven.");
    sha = plan_sha(root, o, local, read_run_files(root, s), c, list);
  } catch (const std::exception& e) {
    problem = e.what();
  }
  std::printf("[DONE] Dry run: %zu of %zu tracks are candidates, %zu tracks could not be checked. Nothing was changed.\n", list.size(),
              c.tracks, c.unread);
  if (sha.empty()) std::printf("[INFO] No plan, so --regenerate cannot start: %s\n", problem.c_str());
  else std::printf("[PLAN] %s\n", sha.c_str());
  return c.unread ? 1 : 0;
}

std::string backup_model(const fs::path& model) {
  std::string name = u8s(model.filename()).substr(0, 64);
  std::replace_if(name.begin(), name.end(), [](char c) { return c <= ' ' || c > '~'; }, '_');
  return name;
}

void check_new_track(const std::string& text, const std::string& version, const TimeCheck& times, long long mediaMs) {
  if (times.reversed || times.backward)
    throw std::runtime_error("the new subtitles have cues without a valid time: " + std::to_string(times.reversed) +
                             " end before they start, " + std::to_string(times.backward) + " start before the cue in front of them");
  Vtt v;
  if (!parse_vtt(text, v) || !v.markerOk || v.whisper != version || v.cues.empty())
    throw std::runtime_error("the new subtitles are not a complete track of Whisper " + version);
  for (const Cue& c : v.cues) {
    long long start = 0, end = 0;
    if (!is_timing(c.timing) || !cue_times(c, start, end)) throw std::runtime_error("the new subtitles have a cue without a valid time");
  }
  if (std::string fault = time_fault(v.cues, mediaMs); !fault.empty()) throw std::runtime_error("the new subtitles have a wrong time: " + fault);
}

// Another program changed something that the run depends on. Then the video keeps its files, and the run goes on or stops here.
struct Changed : std::runtime_error {
  Regen::State state;
  bool stop;
  Changed(const std::string& why, Regen::State s, bool all) : std::runtime_error(why), state(s), stop(all) {}
};

// Called right before Whisper starts and right before its result is used. Returns the files of the video, which match their backup.
Files check_unchanged(const Run& r, const Regen& g, bool started) {
  try {
    RunFiles now = read_run_files(r.root, r.s);
    for (const auto& [name, state] : r.files)
      if (now[name] != state) throw std::runtime_error(name + " changed during this run");
  } catch (const std::exception& e) {
    throw Changed(e.what(), started ? Regen::Failed : Regen::Waiting, true);
  }
  try {
    Files now = read_video_files(r.thumbDir, g.video.hash);
    if (load_backup(r.thumbDir, read_batch(r.thumbDir / REGEN_DIR / g.backup)) != now)
      throw std::runtime_error("the subtitles no longer match their backup");
    if (video_state(r.root / u8p(g.video.rel)) != g.source) throw std::runtime_error("the video file changed during this run");
    return now;
  } catch (const std::exception& e) {
    if (started) throw Changed(e.what(), Regen::Failed, false);
    throw Changed(std::string(e.what()) + ", so Whisper was not started for it", Regen::Skipped, false);
  }
}

void regenerate_video(Run& r, const Regen& g, const std::string& base) {
  const std::string& hash = g.video.hash;
  int a = extract_timed(r, r.root / u8p(g.video.rel), r.thumbDir / (base + ".wav"));
  if (a <= 0) throw std::runtime_error(a < 0 ? "the video has no audio stream" : "FFmpeg could not extract the audio");
  check_unchanged(r, g, false);
  Decode d;
  d.base = base;
  if (g.lang == "auto") detect_languages(r, {&d});
  if (!d.error.empty() || !run_whisper(r, d, run_lang(d, g.lang), false)) throw std::runtime_error(d.error);
  if (d.vtt.whisper.empty()) throw std::runtime_error("it is not proven which Whisper version made the new subtitles");
  Timer t(r.times.post);
  d.vtt.lang = g.lang != "auto" ? from_whisper_lang(g.lang) : d.detected;
  std::size_t saved = 0;
  TimeCheck times;
  const long long mediaMs = wav_ms(r.thumbDir / (base + ".wav"));
  std::string text = speech_text(d.vtt, mediaMs, saved, times);
  if (text.empty()) throw std::runtime_error("the new subtitles are empty or noise");
  check_new_track(text, d.vtt.whisper, times, mediaMs);
  Files now = check_unchanged(r, g, true), target = now;
  target[hash + ".orig.vtt"] = std::move(text);
  replace_files(r.root, hash, "regen", now, target);
  std::printf("  original: %zu cues, language %s\n", saved, d.vtt.lang.empty() ? "unknown" : d.vtt.lang.c_str());
}

// Every backup is complete before the first whisper-cli run, so one that fails leaves all subtitles as they are.
bool backup_all(const Run& r, std::vector<Regen>& list, const os::FileLock& lock) {
  for (Regen& g : list) {
    if (g.state == Regen::Skipped) continue;
    const std::string& hash = g.video.hash;
    try {
      if (g.source.empty()) read_state(r.root, g);
      if (!read_tracks(r.thumbDir, hash).only(g.video.track)) throw std::runtime_error("the subtitles changed after the list above was made");
      g.backup = sub_backup(r.root, hash, {r.backend.version, backup_model(r.s.model), g.lang}, lock);
      if (file_hashes(load_backup(r.thumbDir, read_batch(r.thumbDir / REGEN_DIR / g.backup))) != g.files)
        throw std::runtime_error("its files changed between the check and the backup");
    } catch (const std::exception& e) {
      g.state = Regen::Failed;
      g.reason = (g.backup.empty() ? "no backup: " : "") + std::string(e.what());
      std::printf("[ERROR] %s: %s. No subtitles were changed; the finished backups are kept.\n", hash.c_str(), g.reason.c_str());
      return false;
    }
    std::printf("[INFO] %s: backup %s\n", hash.c_str(), g.backup.c_str());
    std::fflush(stdout);
  }
  return true;
}

void regenerate_all(Run& r, std::vector<Regen>& list) {
  for (std::size_t i = 0; i < list.size(); i++) {
    Regen& g = list[i];
    if (g.state == Regen::Skipped) continue;
    const std::string& hash = g.video.hash;
    std::printf("[%zu/%zu] %s\n  source language %s\n", i + 1, list.size(), hash.c_str(), g.lang.c_str());
    std::fflush(stdout);
    std::string base = "sub-" + os::unique_suffix();
    bool stop = false;
    try {
      regenerate_video(r, g, base);
      g.state = Regen::Done;
    } catch (const Changed& e) {
      g.state = e.state;
      g.reason = e.what();
      stop = e.stop;
    } catch (const std::exception& e) {
      g.state = Regen::Failed;
      g.reason = e.what();
    }
    if (g.state != Regen::Done) warn(hash + ": " + g.reason);
    remove_base(r.thumbDir, base);
    if (stop) {
      std::printf("[ERROR] The run stops here, because %s.\n", g.reason.c_str());
      return;
    }
    if (r.backend.version.empty()) {
      std::printf("[ERROR] The run stops here, because the Whisper version is no longer certain.\n");
      return;
    }
    if (fs::exists(tx_path(r.thumbDir, hash))) {
      std::printf("[ERROR] The run stops here, because the change of %s could not be finished.\n", hash.c_str());
      note_unfinished(tx_path(r.thumbDir, hash));
      return;
    }
  }
}

// Exit code 3 means only that the plan given with --expect does not apply. After the first backup it is never used.
int refuse_plan(const SubOptions& o, const std::string& why) {
  std::printf("[ERROR] %s\n", why.c_str());
  if (o.expect.empty()) return 1;
  std::printf("[ERROR] The approved plan does not apply, so nothing was changed. Run the dry run again and confirm its new result.\n");
  return 3;
}

int run_regeneration(const fs::path& root, const SubOptions& o) {
  fs::path thumbDir = root / THUMB_DIR;
  if (!fs::exists(thumbDir)) {
    if (!o.expect.empty()) return refuse_plan(o, "There are no subtitle tracks in this folder.");
    std::printf("[INFO] There are no subtitle tracks in this folder.\n");
    return 0;
  }
  os::FileLock lock(thumbDir / SUB_LOCK);
  if (!lock_ready(lock) || !names_ready(root)) return 1;
  std::set<std::string> blocked;
  if (o.expect.empty()) {
    remove_sub_temp(thumbDir);
    blocked = recover_all(root).blocked;
  }
  SubStatus s;
  Run r{s, o, root, thumbDir};
  // The model of the summary is used for every video, so none is offered when it runs out of VRAM.
  r.oomHandled = true;
  Candidates c;
  std::vector<Regen> list;
  try {
    if (!o.expect.empty()) require_finished(thumbDir);
    s = sub_status(root);
    warn_gpu_problem(s);
    if (std::string problem = sub_problem(s, o.model, {}); !problem.empty()) throw std::runtime_error(problem);
    s.model = sub_run_model(s, o.model, {});
    r.pins = read_pins(thumbDir);
    r.backend = read_backend(s.whisper);
    if (!is_release(r.backend.version))
      throw std::runtime_error("--regenerate needs a whisper-cli with a release version X.Y.Z that can be proven. Nothing was made again.");
    r.files = read_run_files(root, s);
    print_mode(s, runs_on_gpu(s));
    std::printf("[INFO] Local Whisper version: %s.\n", r.backend.version.c_str());
    c = print_candidates(root, r.backend.version, o.regenerate);
    list = regen_list(c, o, r.pins);
    if (!o.expect.empty() && plan_sha(root, o, r.backend.version, r.files, c, list) != o.expect)
      throw std::runtime_error("The videos, subtitles, languages, model or Whisper are not the ones of the approved plan.");
  } catch (const std::exception& e) {
    return refuse_plan(o, e.what());
  }
  if (!o.expect.empty()) remove_sub_temp(thumbDir);
  std::size_t open = list.size();
  for (Regen& g : list) {
    if (!blocked.count(g.video.hash)) continue;
    g.state = Regen::Skipped;
    g.reason = "an interrupted change needs a manual check, see the warning above";
    open--;
  }
  print_regen_settings(u8s(s.model.filename()), list);
  if (open) {
    check_free_vram(s, {});
    if (!o.yes && !_isatty(_fileno(stdin))) {
      std::printf("[INFO] No backup was made and no subtitles were made again, because there is no terminal to ask in. Add --yes to skip the "
                  "question.\n");
      return 1;
    }
    if (!o.yes && !confirm("Back up these " + std::to_string(open) + " videos and make their subtitles again?")) {
      std::printf("[INFO] Cancelled; no backup was made and no subtitles were made again.\n");
      return 1;
    }
    r.times.start = Clock::now();
    if (backup_all(r, list, lock)) regenerate_all(r, list);
  }
  std::size_t counts[std::size(REGEN_NAMES)]{};
  for (const Regen& g : list) {
    counts[g.state]++;
    std::printf("%s  %-13s  backup %s  %s%s%s\n", g.video.hash.c_str(), REGEN_NAMES[g.state], g.backup.empty() ? "-" : g.backup.c_str(),
                g.video.name.c_str(), g.reason.empty() ? "" : ": ", g.reason.c_str());
  }
  std::printf("[DONE] Subtitles made again: %zu, failed: %zu, skipped: %zu, not processed: %zu.\n", counts[Regen::Done],
              counts[Regen::Failed], counts[Regen::Skipped], counts[Regen::Waiting]);
  if (counts[Regen::Done]) std::printf("[INFO] localreel sub --restore-regen ID puts back the files of a video from its newest backup.\n");
  if (r.times.videos) print_times(r.times);
  return counts[Regen::Done] == list.size() && !c.unread ? 0 : 1;
}

const Download* primary_build(const SubStatus& s) {
#if defined(_WIN32) && defined(_M_X64)
  return s.gpuOk ? &BUILD_CUDA : &BUILD_CPU;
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
      if (m.name == (model.empty() ? sub_recommended_model(s) : model)) p.model = &m.file;
  return p;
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

std::vector<std::string> build_files(const Download& d) {
  std::vector<std::string> out(std::begin(LIBRARIES), std::end(LIBRARIES));
#if defined(_WIN32) && defined(_M_X64)
  if (&d == &BUILD_CUDA) out.insert(out.end(), std::begin(CUDA_LIBRARIES), std::end(CUDA_LIBRARIES));
#else
  (void)d;
#endif
  out.push_back(CLI_NAME);
  return out;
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
  std::vector<std::string> files = build_files(d), args{u8s(tar), "-xf", u8s(part.filename()), "-C", EXTRACT_DIR};
  for (const std::string& f : files) args.push_back(std::string(BUILD_DIR) + "/" + f);
  os::RunResult r = os::run(args, os::Capture::All, dir);
  fs::path from = tmp / BUILD_DIR, cli = from / CLI_NAME;
  std::string missing;
  for (const std::string& f : files)
    if (!fs::is_regular_file(from / f, ec)) missing += (missing.empty() ? "" : ", ") + f;
  os::RunResult probe;
  if (r.code == 0 && missing.empty()) probe = os::run({u8s(cli), "-h"}, os::Capture::All);
  bool ok = probe.code == 0;
  if (!missing.empty()) {
    warn(u8s(part.filename()) + " did not give these required files: " + missing + ". Nothing was installed from it. tar (exit code " +
         std::to_string(r.code) + "): " + tail(r.out, 300));
  } else if (r.code != 0) {
    warn("tar could not extract " + u8s(part.filename()) + " (exit code " + std::to_string(r.code) + "): " + tail(r.out, 300));
  } else if (!ok) {
    char code[16];
    std::snprintf(code, sizeof code, "0x%08X", unsigned(probe.code));
    std::string msg = std::string(d.label) + ": whisper-cli does not start (exit code " + code + ").";
    if (unsigned(probe.code) == 0xC0000135u)
      msg += " A DLL is missing: install the Microsoft Visual C++ Redistributable (x64), then run sub --setup again.";
    warn(msg);
  }
  // whisper-cli comes last in the list: its presence marks a complete install.
  if (ok)
    for (const std::string& f : files) fs::rename(from / f, dir / f);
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

void print_translate_note(const SubStatus& s, const std::string& file) {
  const WhisperModel* m = model_family(file);
  if (m && !m->translates && s.englishModel.empty())
    std::printf("[INFO] %s Add one with: localreel sub --setup --model small\n", sub_translate_note(m->name).c_str());
}

int setup(const fs::path& root, const SubOptions& o) {
  SubStatus s = sub_status(root);
  std::string limit = model_limit(s, o.model, {});
  if (!limit.empty()) {
    std::printf("[ERROR] %s Nothing was downloaded.\n", limit.c_str());
    return 1;
  }
  warn_gpu_problem(s);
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
    print_translate_note(s, u8s(sub_run_model(s, o.model, {}).filename()));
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
    print_translate_note(s, url_file(p.model ? p.model->url : ""));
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

bool is_sha256(std::string_view s) {
  return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string_view::npos;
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

// The source is compared by content, so a fix, an undo or an edit by another program is noticed without any extra record.
SubSource sub_source_state(const fs::path& thumbDir, const std::string& hash, const std::string& code) {
  try {
    std::string sha = source_header(read_file(thumbDir / (hash + "." + code + ".vtt")));
    if (sha.empty()) return SubSource::Legacy;
    Tracks now = read_tracks(thumbDir, hash);
    if (now.found.size() != 1)
      throw std::runtime_error(now.found.empty() ? "orig.vtt is missing" : "orig.vtt and orig.skip both exist");
    return now.only({"vtt", sha}) ? SubSource::Fresh : SubSource::Stale;
  } catch (const std::exception& e) {
    warn(hash + ": cannot check whether the " + code + " translation matches the original subtitles: " + e.what());
    return SubSource::Unknown;
  }
}

std::string sub_track_lang(const std::string& data) {
  Vtt v;
  return parse_vtt(data, v) ? v.lang : std::string();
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

void move_fix_start(long long& fromMs, long long& toMs, long long earlierMs) {
  fromMs = std::max(0LL, fromMs - earlierMs);
  toMs = std::min(toMs, fromMs + FIX_MAX_MS);
}

// All or nothing. The messages never repeat the pasted text, because a clipboard can hold something private.
FixPaste parse_fix_paste(std::string_view text) {
  constexpr std::string_view SPACE = " \t\r\n";
  auto fail = [](std::string why) { return FixPaste{std::move(why), {}, {}}; };
  std::size_t b = text.find_first_not_of(SPACE);
  if (b == std::string_view::npos) return fail("The clipboard has no text.");
  text = text.substr(b, text.find_last_not_of(SPACE) + 1 - b);

  FixPaste p;
  std::string from, to, model, lang;
  bool single = false;
  if (text.find_first_not_of("0123456789:- ") == std::string_view::npos) {
    std::size_t dash = text.find('-');
    single = dash == std::string_view::npos;
    from = std::string(text.substr(0, dash));
    if (!single) to = std::string(text.substr(dash + 1));
  } else {
    std::vector<std::string> words;
    bool quoted = false, inWord = false;
    for (char c : text) {
      if (!quoted && SPACE.find(c) != std::string_view::npos) {
        inWord = false;
        continue;
      }
      if (!inWord) words.emplace_back();
      inWord = true;
      if (c == '"') quoted = !quoted;
      else words.back() += c;
    }
    if (quoted) return fail("The pasted command has an unclosed quote.");
    std::string_view program = words[0];
    program.remove_prefix(program.find_last_of("\\/") + 1);
    std::size_t i = ieq(program, "localreel") || ieq(program, "localreel.exe") ? 1 : 0;
    if (i == words.size() || words[i] != "sub")
      return fail("The clipboard has no time like 02:35, 1:02:35 or 02:35-02:55, and no sub --fix command.");
    for (i++; i < words.size(); i += 2) {
      const std::string& key = words[i];
      std::string* value = key == "--fix"     ? &p.hash
                           : key == "--from"  ? &from
                           : key == "--to"    ? &to
                           : key == "--model" ? &model
                           : key == "--lang"  ? &lang
                                              : nullptr;
      if (!value) return fail("The pasted command has something other than --fix, --from, --to, --model and --lang.");
      if (!value->empty()) return fail("The pasted command has " + key + " twice.");
      if (i + 1 == words.size() || words[i + 1].empty() || words[i + 1].starts_with("--"))
        return fail("The pasted command has no value after " + key + ".");
      *value = words[i + 1];
    }
    if (p.hash.empty() || from.empty() || to.empty()) return fail("The pasted command needs --fix, --from and --to.");
    if (!is_hex16(p.hash)) return fail("The video ID in the pasted command is not 16 lowercase hex characters.");
    if (!model.empty() && !is_sub_model(model)) return fail("The --model in the pasted command is not known.");
    if (!lang.empty() && lang != "auto" && !is_whisper_lang(lang)) return fail("The --lang in the pasted command is not known.");
    p.ignored = model.empty() ? (lang.empty() ? "" : "--lang") : lang.empty() ? "--model" : "--model and --lang";
  }
  if (!parse_clock(from, p.fromMs) || (!single && !parse_clock(to, p.toMs)))
    return fail("A pasted time is not minutes:seconds like 02:35 or hours:minutes:seconds like 1:02:35.");
  if (single) return p;
  std::string why = fix_range_problem(from, to);
  return why.empty() ? p : fail(why);
}

std::vector<SubVideoName> sub_fixable_videos(const fs::path& root, const std::atomic<bool>* stop) {
  Manifest m = read_manifest(root);
  std::vector<SubVideoName> out;
  fs::path thumbDir = root / THUMB_DIR;
  for (const SubVideo& v : list_videos(root, m, stop)) {
    std::error_code ec;
    if (fs::exists(thumbDir / (v.hash + ".orig.vtt"), ec) || fs::exists(thumbDir / (v.hash + ".orig.skip"), ec))
      out.push_back({v.hash, orig_rel(m, v.rel, false)});
  }
  std::sort(out.begin(), out.end(), [](const SubVideoName& a, const SubVideoName& b) { return a.name < b.name; });
  return out;
}

SubCues sub_read_cues(const fs::path& root, const std::string& hash) {
  SubCues c;
  c.state = SubCues::Failed;
  fs::path thumbDir = root / THUMB_DIR, vttPath = track_path(thumbDir, hash, "vtt");
  try {
    std::map<std::string, std::string> pins = read_pins(thumbDir);
    if (auto pin = pins.find(hash); pin != pins.end()) c.pin = pin->second;
  } catch (const std::exception& e) {
    c.pinProblem = e.what();
  }
  try {
    // These records are written before the track is replaced, and an open read handle would make that replacement fail.
    c.problem = unfinished(thumbDir, hash);
    if (!c.problem.empty()) return c;
    bool hasVtt = fs::exists(vttPath);
    std::string data = hasVtt ? read_file(vttPath) : std::string();
    // Checked after the read: a track that turned into skip meanwhile must not pass as current.
    bool hasSkip = fs::exists(track_path(thumbDir, hash, "skip"));
    Vtt v;
    if (hasVtt && hasSkip) {
      c.problem = "orig.vtt and orig.skip both exist";
    } else if (hasSkip) {
      c.state = SubCues::NoSpeech;
    } else if (!hasVtt) {
      c.problem = "the video has no subtitle track now";
    } else if (!parse_vtt(data, v)) {
      c.problem = "orig.vtt is not WebVTT";
    } else {
      c.lang = v.lang;
      for (const Cue& cue : v.cues) {
        long long start = 0, end = 0;
        if (cue_times(cue, start, end) && start >= 0) c.spans.push_back({start, end});
        else c.untimed++;
      }
      if (c.spans.empty()) c.problem = "orig.vtt has no line with a readable time";
      else c.state = SubCues::Ready;
    }
  } catch (const std::exception& e) {
    c.problem = std::string("orig.vtt cannot be read now (") + e.what() + ")";
  }
  return c;
}

// Same overlap rule as fix_part: a cue that ends at fromMs or starts at toMs is kept, so it crosses nothing.
CueCrossing sub_cue_crossing(const SubCues& c, long long fromMs, long long toMs) {
  auto crosses = [](const std::pair<long long, long long>& s, long long at) { return s.first < at && s.second > at; };
  CueCrossing x;
  for (const auto& s : c.spans) {
    bool atStart = crosses(s, fromMs), atEnd = crosses(s, toMs);
    x.atStart += atStart;
    x.atEnd += atEnd;
    x.cues += atStart || atEnd;
  }
  if (!x.cues || c.untimed) return x;
  x.safeFrom = fromMs;
  x.safeTo = toMs;
  // Rounding to the whole seconds that parse_clock accepts can land inside another cue, so repeat until nothing crosses.
  for (bool moved = true; moved && x.safeTo - x.safeFrom <= FIX_MAX_MS;) {
    moved = false;
    for (const auto& s : c.spans) {
      if (crosses(s, x.safeFrom)) {
        x.safeFrom = s.first / 1000 * 1000;
        moved = true;
      }
      if (crosses(s, x.safeTo)) {
        x.safeTo = (s.second + 999) / 1000 * 1000;
        moved = true;
      }
    }
  }
  x.hasSafe = x.safeTo - x.safeFrom <= FIX_MAX_MS;
  return x;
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

std::string sub_whisper_files(const fs::path& cli) {
  fs::path dir = cli.parent_path();
  std::size_t cpu = 0, cuda = 0;
  try {
    cpu = pinned_files(dir, CPU_PINS);
    cuda = pinned_files(dir, CUDA_PINS);
  } catch (const std::exception& e) {
    return std::string("LocalReel could not check whether whisper-cli.exe and its DLLs belong together: ") + e.what() + ".";
  }
  std::string build = std::string("the whisper.cpp ") + WHISPER_TESTED;
  if (cpu + cuda == 0)
    return "whisper-cli.exe and its DLLs are not from " + build +
           " package that Setup installs, so LocalReel cannot tell whether they belong together.";
  bool gpu = cuda > cpu;
  std::size_t same = std::max(cpu, cuda);
  std::string files = std::to_string(N_PINS) + " compared files (whisper-cli.exe and " + std::to_string(std::size(LIBRARIES)) +
                      " DLLs) have the size and CRC-32 of " + build + (gpu ? " CUDA" : " CPU") + " package that Setup installs";
  if (same < N_PINS)
    return "Only " + std::to_string(same) + " of " + files + ", so some are missing, changed or from another build." +
           gpu_library_note(dir, gpu);
  return "All " + files + "." + gpu_library_note(dir, gpu);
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

std::string sub_translate_note(const std::string& model) {
  for (const WhisperModel& m : MODELS)
    if (model == m.name && !m.translates) return model + " cannot translate. Translating to English needs small or medium; other languages need Ollama.";
  return {};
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
           " folder cannot translate to English; that needs small or medium. Download one with Setup (GUI) or localreel sub --setup --model small.";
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
  if (p.model) {
    out += std::string(out.empty() ? "" : "\n") + p.model->label + ", " + mb_text(p.model->size) +
           ", from Hugging Face (ggerganov/whisper.cpp)";
    std::string note = sub_translate_note(model_family(url_file(p.model->url))->name);
    if (!note.empty()) out += "\n\n" + note;
  }
  return out;
}

std::string mb_text(std::uint64_t bytes) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.1f MB", double(bytes) / 1048576.0);
  return buf;
}

SetupBytes sub_setup_bytes(const SubStatus& s, const std::string& model) {
  Plan p = setup_plan(s, model);
  return {p.build ? p.build->size : 0, p.model ? p.model->size : 0};
}

std::vector<PartStatus> part_status(const fs::path& root, const SubStatus& s) {
  std::vector<PartStatus> out(N_PARTS);
  fs::path dir = s.whisper.empty() ? root / WHISPER_DIR : s.whisper.parent_path();
  PartStatus &whisper = out[PART_WHISPER], &model = out[PART_MODEL], &cuda = out[PART_CUDA], &ffmpeg = out[PART_FFMPEG], &ollama = out[PART_OLLAMA];
  auto set = [](PartStatus& p, PartStatus::State state, std::string text) {
    p.state = state;
    p.text = std::move(text);
  };

  std::string tested = std::string("build ") + WHISPER_TESTED + " that Setup installs";
  if (s.whisper.empty()) {
    set(whisper, PartStatus::Missing, "not installed");
  } else {
    WhisperVersion v = whisper_version(s.whisper);
    if (v.known) whisper.version = version_number(v.text);
    std::string files;
    try {
      std::size_t same = std::max(pinned_files(dir, CPU_PINS), pinned_files(dir, CUDA_PINS));
      files = same == N_PINS ? "the " + tested : same ? "only some files are from the " + tested : "not the " + tested;
      if (same && same < N_PINS) whisper.state = PartStatus::Incomplete;
      else whisper.state = PartStatus::Found;
    } catch (const std::exception& e) {
      whisper.state = PartStatus::Incomplete;
      files = std::string("its files could not be checked: ") + e.what();
    }
    whisper.text = (v.known ? v.text : "version unknown (" + v.problem + ")") + ", " + files;
  }

  for (const SubModel& m : s.models)
    if (m.installed) model.text += (model.text.empty() ? "" : ", ") + m.name;
  if (model.text.empty() && !s.model.empty()) model.text = u8s(s.model.filename());
  if (model.text.empty()) set(model, PartStatus::Missing, "not downloaded");
  else model.state = PartStatus::Found;

  std::size_t found = 0;
  std::error_code ec;
  for (const char* name : CUDA_LIBRARIES) found += fs::is_regular_file(dir / name, ec);
  std::string count = std::to_string(found) + " of " + std::to_string(std::size(CUDA_LIBRARIES)) + " files";
  if (!found && s.vramMB < GPU_MIN_VRAM_MB) {
    set(cuda, PartStatus::NotNeeded, "not needed, this PC has no NVIDIA GPU that Whisper can use");
  } else if (!found) {
    set(cuda, PartStatus::Missing, "not installed, so Whisper runs on the CPU");
  } else {
    // NVIDIA writes CUDA 12.4.0 as 12040 at the end of the file version.
    unsigned v = os::file_version(dir / CUDA_LIBRARIES[1]) & 0xFFFF;
    if (v >= 1000) cuda.version = std::to_string(v / 1000) + "." + std::to_string(v % 1000 / 10);
    bool all = found == std::size(CUDA_LIBRARIES);
    set(cuda, all ? PartStatus::Found : PartStatus::Incomplete,
        (cuda.version.empty() ? "version unknown" : "CUDA " + cuda.version) + ", " + count + (all ? "" : ", so Whisper cannot use the GPU"));
  }

  auto version_of = [](const fs::path& exe, std::string_view key) {
    os::RunResult r = os::run({u8s(exe), "-version"}, os::Capture::Stdout, {}, VERSION_TIMEOUT_MS);
    std::string line = clean_inline(r.out.substr(0, r.out.find_first_of("\r\n")));
    if (r.code != 0 || !line.starts_with(key)) return std::string();
    line.erase(0, key.size());
    return line.substr(0, line.find(' '));
  };
  fs::path probe = os::find_program(root, "ffprobe");
  if (s.ffmpeg.empty()) {
    set(ffmpeg, PartStatus::Missing, probe.empty() ? "not found" : "ffmpeg not found, only ffprobe");
  } else {
    std::string a = version_of(s.ffmpeg, "ffmpeg version "), b = probe.empty() ? std::string() : version_of(probe, "ffprobe version ");
    ffmpeg.version = version_number(a);
    std::string shown = a.empty() ? "version unknown" : ffmpeg.version.empty() ? a : ffmpeg.version;
    set(ffmpeg, probe.empty() || a.empty() ? PartStatus::Incomplete : PartStatus::Found,
        shown + (probe.empty() ? ", ffprobe not found" : a == b ? ", ffprobe has the same version" : ", ffprobe " + (b.empty() ? "version unknown" : b)));
  }

  std::string body, name = ollama_default_model(s);
  Json j;
  bool up = os::net_init() && ollama_http("GET", "/api/version", "", body, OLLAMA_STATUS_SEC) == 200 && json_parse(body, j);
  if (up) {
    bool running = false, has = ollama_has_model(name, running);
    std::string v = clean_inline(j.str("version"));
    ollama.version = version_number(v);
    set(ollama, PartStatus::Found, (v.empty() ? "version unknown" : v) + ", running, model " + name + (has ? " installed" : " not installed"));
  } else if (!os::find_program({}, "ollama").empty()) {
    set(ollama, PartStatus::Incomplete, "installed, but not running");
  } else {
    set(ollama, PartStatus::NotNeeded, "not installed, only for translations other than English");
  }
  return out;
}

std::string ollama_default_model(const SubStatus& s) {
  return s.vramMB > OLLAMA_SMALL_MAX_VRAM_MB ? OLLAMA_LARGE_MODEL : OLLAMA_SMALL_MODEL;
}

std::string sub_backup(const fs::path& root, const std::string& hash, const SubBackupInfo& info, const os::FileLock& lock) {
  fs::path thumbDir = root / THUMB_DIR;
  if (!lock.held()) throw std::runtime_error(std::string(SUB_LOCK) + " is not held, so no backup was made");
  if (std::string open = unfinished(thumbDir, hash); !open.empty()) throw std::runtime_error(open);
  for (const std::string& s : {info.whisper, info.model, info.lang})
    if (s.empty() || s.size() > 64 || std::any_of(s.begin(), s.end(), [](char c) { return c <= ' ' || c > '~'; }))
      throw std::runtime_error("the Whisper version, model or language of the backup is not valid");
  Files files = read_video_files(thumbDir, hash);
  if (!files.count(hash + ".orig.vtt")) throw std::runtime_error("orig.vtt is missing, so there is nothing to back up");
  if (files.count(hash + ".orig.skip")) throw std::runtime_error("orig.vtt and orig.skip both exist");
  std::string id = new_regen_id();
  fs::path batch = thumbDir / REGEN_DIR / id / BATCH_FILE;
  bool written = false;
  try {
    fs::path dir = make_regen_dir(thumbDir, id);
    std::string s = std::string(BATCH_RECORD) + "\ntx_id " + id + "\nvideo_id " + hash + "\ncreated_at " + regen_time(id) + "\nwhisper " +
                    info.whisper + "\nmodel " + info.model + "\nlanguage " + info.lang + "\nsnap " +
                    (files.count(hash + SNAPSHOT_EXT) ? "present" : "absent") + "\nfiles " + std::to_string(files.size()) + "\n";
    for (const auto& [name, data] : files) {
      FileImage f = store_copy(dir, name + BACKUP_EXT, data);
      s += "file " + name + " " + name + BACKUP_EXT + " " + std::to_string(f.size) + " " + f.sha + "\n";
    }
    if (read_video_files(thumbDir, hash) != files) throw std::runtime_error("the subtitles were changed by another program meanwhile");
    written = true;
    write_durable(batch, sealed(s));
    if (load_backup(thumbDir, read_batch(dir)) != files) throw std::runtime_error("the finished backup differs from the subtitles");
  } catch (const std::exception&) {
    std::error_code ec;
    if (written) fs::remove(batch, ec);
    clean_regen(thumbDir);
    throw;
  }
  return id;
}

int subtitles(const fs::path& root, const SubOptions& opts) {
  if (opts.setup) return setup(root, opts);
  if (opts.languages) return list_languages(root);
  if (opts.refilter) return run_refilter(root, opts.dryRun);
  if (opts.recover) {
    if (!fs::exists(root / THUMB_DIR)) {
      std::printf("[INFO] There are no subtitle tracks in this folder.\n");
      return 0;
    }
    os::FileLock lock(root / THUMB_DIR / SUB_LOCK);
    return lock_ready(lock) && names_ready(root) ? run_recover(root) : 1;
  }
  if (!opts.regenerate.empty()) return opts.dryRun ? list_regeneration(root, opts) : run_regeneration(root, opts);
  if (!opts.exportAs.empty()) return export_tracks(root, opts);
  if (!opts.undo.empty()) {
    if (!fs::exists(root / THUMB_DIR)) {
      std::printf("[ERROR] %s has no fix to undo.\n", opts.undo.c_str());
      return 1;
    }
    os::FileLock lock(root / THUMB_DIR / SUB_LOCK);
    return lock_ready(lock) && names_ready(root) ? run_undo(root, opts.undo) : 1;
  }
  if (!opts.restoreRegen.empty()) {
    if (!fs::exists(root / THUMB_DIR)) {
      std::printf("[ERROR] %s has no backup to restore.\n", opts.restoreRegen.c_str());
      return 1;
    }
    os::FileLock lock(root / THUMB_DIR / SUB_LOCK);
    return lock_ready(lock) && names_ready(root) ? run_restore(root, opts.restoreRegen) : 1;
  }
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
  warn_gpu_problem(s);
  if (!problem.empty()) {
    std::printf("[ERROR] %s\n", problem.c_str());
    return 1;
  }
  print_mode(s, runs_on_gpu(s));
  std::printf("[INFO] Whisper model: %s. Source language: %s. Translation: %s%s.\n", u8s(s.model.filename()).c_str(),
              o.lang.c_str(), o.translate.empty() ? "none" : o.translate.c_str(),
              viaOllama ? (" (Ollama " + o.ollamaModel + ")").c_str() : "");
  check_free_vram(s, o.translate);

  Run r{s, o, root, root / THUMB_DIR};
  // Asked before the folder is made, so that stopping here leaves no empty folder.
  if (!fs::exists(r.thumbDir) && !names_ready(root)) return 1;
  fs::create_directories(r.thumbDir);
  os::FileLock lock(r.thumbDir / SUB_LOCK);
  if (!lock_ready(lock) || !names_ready(root)) return 1;
  remove_sub_temp(r.thumbDir);
  Recovery rec = recover_all(root);
  Manifest m = read_manifest(root);
  std::vector<SubVideo> videos = list_videos(root, m);
  r.pins = read_pins(r.thumbDir);
  if (!o.redo.empty()) {
    std::erase_if(videos, [&](const SubVideo& v) { return v.hash != o.redo; });
    if (videos.empty()) {
      std::printf("[ERROR] %s: no video with this ID in the collection.\n", o.redo.c_str());
      return 1;
    }
    o.force = true;
    if (o.lang == "auto") r.pins.erase(o.redo);
    else r.pins[o.redo] = from_whisper_lang(o.lang);
  }
  r.times.start = Clock::now();
  r.backend = read_backend(s.whisper);
  if (!o.fix.empty()) {
    if (rec.blocked.count(o.fix)) return 1;
    std::string base = "sub-" + os::unique_suffix();
    bool ok = false;
    try {
      ok = fix_part(r, videos, base);
    } catch (const std::exception& e) {
      warn(o.fix + ": " + e.what());
      note_unfinished(undo_path(r.thumbDir, o.fix, STAGE_EXT));
    }
    remove_base(r.thumbDir, base);
    if (r.times.videos) print_times(r.times);
    if (!ok) return 1;
  } else {
    std::printf("[INFO] Found %zu video files.\n", videos.size());
    plan_progress(r, videos, rec.blocked);
    subtitle_videos(r, videos, rec.blocked);
    std::printf("[DONE] Subtitles: %zu files written, %zu tracks discarded as noise, %zu videos already done, "
                "%zu marked as no speech, %zu without audio, %zu failed.\n",
                r.written, r.noise, r.skipped, r.marked, r.noAudio, r.failures.size());
    if (!r.failures.empty()) std::printf("[ERROR] What failed in this run:\n");
    for (const Failure& f : r.failures) {
      auto v = std::find_if(videos.begin(), videos.end(), [&](const SubVideo& x) { return x.hash == f.hash; });
      std::string name = v != videos.end() ? original_name(m, v->rel) : "video not in the list";
      std::printf("  %s  %s: %s\n", f.hash.c_str(), name.c_str(), f.reason.c_str());
    }
    if (!r.noLanguage.empty()) {
      std::printf("[WARN] The language check found no speech in these videos, so no subtitles were made and no language was guessed:\n");
      for (const std::string& hash : r.noLanguage) {
        auto v = std::find_if(videos.begin(), videos.end(), [&](const SubVideo& x) { return x.hash == hash; });
        std::printf("  %s  %s\n", hash.c_str(), original_name(m, v->rel).c_str());
      }
      std::printf("[INFO] If someone talks in one of them, choose the spoken language in Source language (--lang) and run again. For one video: "
                  "localreel sub --redo ID --lang CODE\n");
    }
    if (r.times.videos || r.times.ollama.count()) print_times(r.times);
  }
  // Before the page, which another program can keep from being replaced.
  if (!o.redo.empty() && r.written + r.noise + r.noLanguage.size()) write_pins(r.thumbDir, r.pins);
  update_catalog(root);
  return r.failures.empty() ? 0 : 1;
}

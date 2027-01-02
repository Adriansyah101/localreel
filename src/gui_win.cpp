#ifndef UNICODE
#define UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <io.h>
#include <uxtheme.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>

#include "core.hpp"

namespace {

constexpr UINT WM_APP_LOG = WM_APP + 1;
constexpr UINT WM_APP_DONE = WM_APP + 2;
constexpr UINT WM_APP_SUBCHECK = WM_APP + 3;
constexpr UINT WM_APP_UPDCHECK = WM_APP + 4;
constexpr UINT WM_APP_UPDDONE = WM_APP + 5;
constexpr UINT WM_APP_WHISPER = WM_APP + 6;
constexpr UINT WM_APP_PARTS = WM_APP + 7;
constexpr UINT WM_APP_LATEST = WM_APP + 8;

constexpr COLORREF C_BG = RGB(9, 9, 11);
constexpr COLORREF C_PANEL = RGB(18, 18, 21);
constexpr COLORREF C_BORDER = RGB(40, 41, 46);
constexpr COLORREF C_SEL = RGB(43, 44, 50);
constexpr COLORREF C_HOVER = RGB(29, 30, 34);
constexpr COLORREF C_ICONBOX = RGB(36, 37, 42);
constexpr COLORREF C_TEXT = RGB(242, 242, 244);
constexpr COLORREF C_LOG = RGB(214, 214, 220);
constexpr COLORREF C_MUTED = RGB(150, 151, 158);
// Secondary text on the pages in the new style, about 9:1 on the panel.
constexpr COLORREF C_NOTE = RGB(186, 187, 195);
constexpr COLORREF C_GOOD = RGB(104, 211, 145);
constexpr COLORREF C_WAIT = RGB(246, 190, 88);
constexpr COLORREF C_BAD = RGB(255, 128, 128);
constexpr COLORREF C_CARD = RGB(27, 28, 32);
constexpr COLORREF C_ACCENT = RGB(168, 186, 255);
constexpr COLORREF C_ACCENT_HOT = RGB(192, 206, 255);
constexpr COLORREF C_ON_ACCENT = RGB(20, 22, 40);
constexpr COLORREF C_CMD = RGB(138, 170, 255);
constexpr COLORREF C_OUT = RGB(6, 6, 8);
constexpr COLORREF C_DISABLED = RGB(38, 39, 44);
constexpr COLORREF C_DISABLED_TEXT = RGB(120, 121, 128);
constexpr COLORREF C_RULE = RGB(58, 59, 64);

constexpr wchar_t ICON_SEARCH = 0xE721, ICON_WIFI = 0xE701, ICON_UNDO = 0xE7A7, ICON_PLAY = 0xE768, ICON_STOP = 0xE71A,
                  ICON_CC = 0xE7F0, ICON_DOWNLOAD = 0xE896, ICON_EDIT = 0xE70F, ICON_PARTS = 0xE950, ICON_REFRESH = 0xE72C;

struct Action {
  const char* arg;
  wchar_t icon;
  const wchar_t* title;
  const wchar_t* meta;
  const wchar_t* desc;
  const wchar_t* cmd;
};

constexpr int N_ACTIONS = 6;
constexpr int SCAN = 0;
constexpr int SERVE = 1;
constexpr int SUB = 3;
constexpr int FIX = 4;
constexpr int COMPONENTS = 5;
// Set in lParam of WM_KEYDOWN while a key is held down.
constexpr LPARAM KEY_REPEATED = 1 << 30;
constexpr int HIT_BUTTON = N_ACTIONS;
constexpr int HIT_ALL = N_ACTIONS + 1;
constexpr int HIT_DEFAULT = N_ACTIONS + 2;
constexpr int HIT_UPDATE = N_ACTIONS + 3;
constexpr int HIT_PASTE = N_ACTIONS + 4;
constexpr int HIT_REDO = N_ACTIONS + 5;
constexpr int HIT_WHISPER = N_ACTIONS + 6;
constexpr int HIT_WHISPER_BUTTON = N_ACTIONS + 7;
constexpr int HIT_REGEN = N_ACTIONS + 8;
constexpr int HIT_PREVIEW = N_ACTIONS + 9;
constexpr int HIT_SETUP = N_ACTIONS + 10;
constexpr int HIT_PAGE = N_ACTIONS + 11;
constexpr int HIT_SHIFT = HIT_PAGE + N_PARTS;

struct Shift {
  long long ms;
  const wchar_t* label;
};
constexpr int N_SHIFTS = 2;
const Shift SHIFTS[N_SHIFTS] = {{2000, L"-2 s"}, {5000, L"-5 s"}};
constexpr const wchar_t* REDO_LABEL = L"Redo video";
constexpr const wchar_t* REGEN_LABEL = L"Regenerate";
constexpr const wchar_t* PREVIEW_LABEL = L"Preview";
constexpr const wchar_t* ALL_LABEL = L"Select all";
constexpr const wchar_t* DEFAULT_LABEL = L"Default";
constexpr const wchar_t* PASTE_LABEL = L"Paste";
constexpr const wchar_t* DETAILS_LABEL = L"Details";
constexpr const wchar_t* PAGE_LABEL = L"Release page";
constexpr std::size_t PASTE_MAX_CHARS = 1024;
// Longer text on the Fix page ends in an ellipsis, so the log keeps its place at the minimum window size.
constexpr int FIX_CARD_LINES = 3;
constexpr int FIX_NOTE_LINES = 3;
// DrawText puts the ellipsis on the last of several lines only with DT_EDITCONTROL.
constexpr UINT FIX_WRAP = DT_WORDBREAK | DT_EDITCONTROL;

enum { UPD_IDLE, UPD_CHECKING, UPD_CURRENT, UPD_FAILED, UPD_AVAILABLE, UPD_INSTALLING };
constexpr int ID_UPDATE_NOW = 1000, ID_UPDATE_LATER = 1001, ID_UPDATE_SKIP = 1002;
constexpr int ID_GO = 1003, ID_OTHER_SCOPE = 1004;
const Action ACTIONS[N_ACTIONS] = {
    {"scan", ICON_SEARCH, L"Scan & Open Catalog", L"Renames files · Opens the browser",
     L"Disguises new files, makes the previews and opens the catalog. Preview only lists the new names.",
     nullptr},
    {"serve", ICON_WIFI, L"Run Local Phone Server", L"Runs until stopped · Port 8080",
     L"Opens the catalog for phones on the same Wi-Fi. The address for the phone appears in the output.",
     L"localreel.exe serve --port 8080"},
    {"restore", ICON_UNDO, L"Restore Original Names", L"Renames files · No browser",
     L"Gives disguised files and folders their original names back. Nothing is overwritten.",
     L"localreel.exe restore"},
    {"sub", ICON_CC, L"Auto Subtitles", L"Optional · Needs Whisper and a capable PC",
     L"Writes subtitles for every video that has none yet. It keeps the GPU or CPU busy, and a large collection takes hours.",
     nullptr},
    {"fix", ICON_EDIT, L"Fix Subtitle Part", L"One video · Up to 30 seconds",
     L"Transcribes up to 30 seconds of one video again and replaces only the subtitles in it. Read the times from the player.",
     nullptr},
    {"components", ICON_PARTS, L"Components", L"Versions of Whisper, FFmpeg and Ollama",
     L"What LocalReel uses on this PC. Nothing is installed from here.",
     L"localreel.exe components --latest"},
};

struct Language {
  const char* code;
  const wchar_t* label;
};

constexpr int N_TARGETS = 3;
constexpr int ID_RADIO = 200;
const Language TARGETS[N_TARGETS] = {{"", L"None"}, {"en", L"English (Whisper)"}, {"id", L"Indonesian (Ollama)"}};

constexpr int ID_SOURCE = 400;
const Language SOURCES[] = {{"", L"Auto-detect"},    {"en", L"English (en)"}, {"id", L"Indonesian (id)"},
                            {"ja", L"Japanese (ja)"}, {"ko", L"Korean (ko)"},  {"zh", L"Chinese (zh)"},
                            {"es", L"Spanish (es)"},  {"fr", L"French (fr)"},  {"de", L"German (de)"}};

constexpr int ID_MODEL = 300;
constexpr int ID_VIDEO = 500;
constexpr ULONGLONG LIST_REFRESH_MS = 3000;

struct Option {
  unsigned bit;
  const wchar_t* label;
};

constexpr int N_OPTS = 6;
constexpr int ID_CHECK = 100;
const Option OPTS[N_OPTS] = {{D_WEBM, L".webm"},
                             {D_MP4, L".mp4"},
                             {D_OTHER_VIDEO, L"Other Video (.mkv/.avi/.mov/...)"},
                             {D_AUDIO, L"Audio (.mp3/.opus/.ogg/...)"},
                             {D_FOLDERS, L"Media Subfolders"},
                             {D_ARTIST, L"Artist-main & Images"}};

struct Button {
  const wchar_t* label;
  wchar_t icon;
  bool enabled;
};

// While the loader reads the folders they are open, and Windows does not rename a folder with an open one inside.
// The loader holds `reading` for that time and gives up soon after `stop` is set.
struct FolderWalk {
  std::timed_mutex reading;
  std::atomic<bool> stop{false};
};

// Owned by the loader thread until WM_APP_SUBCHECK hands it over, so a load that outlives the window never touches g.
struct VideoLoad {
  HWND wnd = nullptr;
  fs::path root;
  bool full = false, stopped = false;
  std::shared_ptr<FolderWalk> walk;
  SubStatus sub;
  std::vector<SubVideoName> videos;
  std::string videoError, statusError;
};

// Owned by its thread until WM_APP_WHISPER hands it over, for the same reason.
struct WhisperLoad {
  HWND wnd = nullptr;
  fs::path root;
  bool automatic = false;
  WhisperUpdate update;
};

// Both are owned by their thread until their message hands them over, for the same reason.
struct PartsLoad {
  HWND wnd = nullptr;
  fs::path root;
  SubStatus sub;
  std::vector<PartStatus> parts;
  std::string problem;
};
struct LatestLoad {
  HWND wnd = nullptr;
  LatestVersions latest;
};

// The status at the top of the pages Auto Subtitles and Fix Subtitle Part.
struct Card {
  COLORREF dot;
  std::wstring title, detail;
};

// What a job of the Regenerate control does; any other job is TASK_NONE.
enum Task { TASK_NONE, TASK_SCAN, TASK_REGEN, TASK_RECOVER };

enum { ST_CURRENT, ST_OUTDATED, ST_LEGACY, ST_NEWER, ST_UNKNOWN, N_STATUSES };
constexpr const char* STATUSES[N_STATUSES] = {"Current", "Outdated", "Legacy", "Newer", "Unknown"};
constexpr const char* NO_CANDIDATES = "There are no candidates.";
constexpr std::size_t RESULT_LINES = 8;

// What one dry run printed. The plan stays empty unless a regeneration can start.
struct RegenScan {
  struct Video {
    std::string status, version;
  };
  std::string local, unknown, settings, plan, problem;
  std::size_t counts[N_STATUSES]{}, candidates = 0, unchecked = 0, fixes = 0, unread = 0;
  std::map<std::string, Video> videos;
};

struct {
  HWND wnd = nullptr, edit = nullptr, checks[N_OPTS]{}, radios[N_TARGETS]{}, source = nullptr, video = nullptr, fromEdit = nullptr,
       toEdit = nullptr;
  std::vector<HWND> models;
  fs::path root;
  UINT dpi = 96;
  HFONT title = nullptr, body = nullptr, bold = nullptr, caption = nullptr, head = nullptr, mono = nullptr, icon = nullptr;
  RECT left{}, right{}, items[N_ACTIONS]{}, button{}, whisperButton{}, previewButton{}, head_r{}, desc_r{}, cmd_r{}, model_r{}, source_r{}, opts_r{}, all_r{}, default_r{}, rule{}, out{};
  RECT video_r{}, part_r{}, until_r{}, hint_r{}, fromBox{}, toBox{}, upd_r{}, paste_r{}, start_r{}, shift_r[N_SHIFTS]{}, note_r{}, redo_r{}, whisper_r{}, whisperNote_r{}, updNote_r{};
  RECT regen_r{}, card_r{}, cardText_r{}, setupButton{}, parts_r[N_PARTS]{}, pages_r[N_PARTS]{}, advice_r{};
  std::wstring scanCmd, subCmd, fixCmd;
  Card card{}, fixCard{};
  SubStatus sub;
  std::string subProblem, subModel, fixProblem, videoError, rangeVideo;
  std::vector<SubVideoName> videos;
  SubCues cues;
  std::wstring cueNote, pasteNote;
  bool cueAlert = false, pasteFailed = false;
  std::unique_ptr<VideoLoad> heldLoad;
  std::shared_ptr<FolderWalk> walk;
  ULONGLONG loadedAt = 0;
  std::vector<std::string> modelNames;
  bool subChecked = false, modelsSet = false, loading = false, recheck = false;
  int sel = 0, hover = -1, running = -1;
  // What Enter works on while the window itself has the focus: a HIT_ number, or -1 for the list of actions. `keys` is set while
  // the keyboard is used; only then the focus is shown, and it stays where it is after a choice.
  int key = -1;
  bool keys = false;
  HWND lastFocus = nullptr;
  bool tracking = false, stopping = false, closing = false, hasLog = false;
  const wchar_t* status = L"Ready";
  wchar_t failText[32]{};
  std::vector<std::string> jobArgs;
  HANDLE child = nullptr, childJob = nullptr;
  Task task = TASK_NONE;
  bool capture = false;
  std::string taskOut;
  std::vector<std::string> regenArgs;
  RegenScan scan;
  bool asking = false, doneHeld = false;
  int heldCode = 0;
  std::mutex mu;
  std::wstring pending;
  bool posted = false;
  int updState = UPD_IDLE;
  std::wstring updNote, updLabel, exePath;
  UpdateRelease upd, updNext;
  UpdateCheck updNextResult = UpdateCheck::Current;
  std::string updNextDetail, updNextSkipped;
  WhisperUpdate whisper;
  std::wstring whisperLabel;
  bool whisperChecking = false, whisperAgain = false;
  // `parts` is empty until the page Components was opened once. `partsOld` asks for a new look after a job or a hardware check.
  std::vector<PartStatus> parts;
  std::string partsProblem;
  LatestVersions latest;
  bool partsLoading = false, partsOld = true, latestChecking = false, latestKnown = false;
  // Explains what cannot be used now; `tipFor` is the part of the window it stands for.
  HWND tip = nullptr;
  RECT tip_r{};
  std::wstring tipText;
} g;

int px(int v) {
  return MulDiv(v, int(g.dpi), 96);
}

HFONT make_font(int size, int weight, const wchar_t* face) {
  return CreateFontW(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                     CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

HFONT icon_font(int size) {
  HFONT f = make_font(size, FW_NORMAL, L"Segoe Fluent Icons");
  HDC dc = GetDC(nullptr);
  HGDIOBJ old = SelectObject(dc, f);
  wchar_t face[LF_FACESIZE];
  GetTextFaceW(dc, LF_FACESIZE, face);
  SelectObject(dc, old);
  ReleaseDC(nullptr, dc);
  if (lstrcmpiW(face, L"Segoe Fluent Icons") == 0) return f;
  DeleteObject(f);
  return make_font(size, FW_NORMAL, L"Segoe MDL2 Assets");
}

void free_fonts() {
  for (HFONT f : {g.title, g.body, g.bold, g.caption, g.head, g.mono, g.icon})
    if (f) DeleteObject(f);
}

void make_fonts() {
  free_fonts();
  g.title = make_font(22, FW_SEMIBOLD, L"Segoe UI");
  g.body = make_font(13, FW_NORMAL, L"Segoe UI");
  g.bold = make_font(14, FW_SEMIBOLD, L"Segoe UI");
  g.caption = make_font(12, FW_NORMAL, L"Segoe UI");
  g.head = make_font(16, FW_SEMIBOLD, L"Segoe UI");
  g.mono = make_font(13, FW_NORMAL, L"Consolas");
  g.icon = icon_font(16);
  SendMessageW(g.edit, WM_SETFONT, WPARAM(g.mono), TRUE);
  for (HWND h : {g.source, g.video, g.fromEdit, g.toEdit}) SendMessageW(h, WM_SETFONT, WPARAM(g.body), TRUE);
  SendMessageW(g.edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(px(4), px(4)));
  SendMessageW(g.tip, WM_SETFONT, WPARAM(g.caption), TRUE);
  SendMessageW(g.tip, TTM_SETMAXTIPWIDTH, 0, px(360));
}

const char* sub_target() {
  for (int i = 0; i < N_TARGETS; i++)
    if (SendMessageW(g.radios[i], BM_GETCHECK, 0, 0) == BST_CHECKED) return TARGETS[i].code;
  return "";
}

const char* sub_source() {
  return SOURCES[SendMessageW(g.source, CB_GETCURSEL, 0, 0)].code;
}

bool sub_setup_state() {
  return g.subChecked && !g.subProblem.empty() && sub_setup_possible(g.sub, g.subModel, sub_target());
}

Button button_state() {
  if (g.updState == UPD_INSTALLING) return {L"Updating", 0, false};
  if (g.running < 0 && g.sel == FIX)
    return {g.subChecked ? L"Fix This Part" : L"Checking", g.subChecked ? ICON_EDIT : wchar_t(0), g.subChecked && g.fixProblem.empty()};
  if (g.running < 0 && g.sel == SUB) return {L"Run", ICON_PLAY, g.subChecked && g.subProblem.empty()};
  if (g.running < 0 && g.sel == COMPONENTS)
    return {g.latestChecking ? L"Checking" : L"Check latest versions", g.latestChecking ? wchar_t(0) : ICON_REFRESH,
            !g.latestChecking && !g.parts.empty()};
  if (g.running < 0) return {L"Run", ICON_PLAY, true};
  if (g.stopping) return {L"Stopping", 0, false};
  return {g.running == SERVE ? L"Stop Server" : L"Stop", ICON_STOP, true};
}

int check_index(HWND h) {
  for (int i = 0; i < N_OPTS; i++)
    if (g.checks[i] == h) return i;
  return -1;
}

int radio_index(HWND h) {
  for (int i = 0; i < N_TARGETS; i++)
    if (g.radios[i] == h) return i;
  return -1;
}

int model_index(HWND h) {
  for (std::size_t i = 0; i < g.models.size(); i++)
    if (g.models[i] == h) return int(i);
  return -1;
}

bool is_radio(HWND h) {
  return radio_index(h) >= 0 || model_index(h) >= 0;
}

std::wstring widen(const std::string& s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  std::wstring w(std::size_t(n > 0 ? n : 0), L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
  return w;
}

// What is known about the version, and the button next to it; without a label there is no button.
void set_update(int state) {
  g.updState = state;
  std::wstring ver = widen(LOCALREEL_VERSION), next = widen(g.upd.version);
  g.updNote = state == UPD_CHECKING     ? std::wstring(L"Checking for updates...")
              : state == UPD_CURRENT    ? L"Version " + ver + L" is the newest"
              : state == UPD_FAILED     ? std::wstring(L"Update check failed")
              : state == UPD_AVAILABLE  ? L"Version " + next + L" is available"
              : state == UPD_INSTALLING ? L"Updating to version " + next + L"..."
                                        : L"Version " + ver;
  g.updLabel = state == UPD_CHECKING || state == UPD_INSTALLING ? L""
               : state == UPD_CURRENT                           ? L"Check again"
               : state == UPD_FAILED                            ? L"Try again"
               : state == UPD_AVAILABLE                         ? L"Update"
                                                                : L"Check for updates";
}

// The button next to the version also checks Whisper, so it is locked with the other Whisper controls.
bool update_clickable() {
  return g.updState != UPD_CHECKING && g.updState != UPD_INSTALLING && g.task == TASK_NONE;
}

// Not during a check, because the check and a skipped version are saved in the same file.
bool whisper_ready() {
  return !g.whisperChecking && g.updState != UPD_INSTALLING && g.task == TASK_NONE;
}

bool whisper_clickable() {
  return !g.whisperLabel.empty() && whisper_ready();
}

const wchar_t* whisper_button_label() {
  return g.whisper.result == WhisperCheck::Newer ? L"View Whisper Update" : L"Check Whisper";
}

void show_log() {
  g.hasLog = true;
  ShowWindow(g.edit, SW_SHOW);
}

std::vector<std::string> sub_args() {
  bool setup = sub_setup_state();
  std::vector<std::string> a{"sub"};
  if (setup) a.push_back("--setup");
  if (!g.subModel.empty()) a.insert(a.end(), {"--model", g.subModel});
  if (setup) {
    a.push_back("--yes");
    return a;
  }
  if (*sub_source()) a.insert(a.end(), {"--lang", sub_source()});
  if (*sub_target()) a.insert(a.end(), {"--translate", sub_target()});
  return a;
}

std::string edit_text(HWND h) {
  wchar_t buf[32];
  int n = GetWindowTextW(h, buf, 32);
  std::string s;
  for (int i = 0; i < n; i++) s += buf[i] < 0x80 ? char(buf[i]) : '?';
  s.erase(0, s.find_first_not_of(' '));
  s.erase(s.find_last_not_of(' ') + 1);
  return s;
}

const SubVideoName* fix_video() {
  LRESULT i = SendMessageW(g.video, CB_GETCURSEL, 0, 0);
  return i >= 0 && std::size_t(i) < g.videos.size() ? &g.videos[std::size_t(i)] : nullptr;
}

std::vector<std::string> fix_args() {
  auto shown = [](std::string s) { return s.empty() ? std::string("MM:SS") : s; };
  std::vector<std::string> a{"sub", "--fix", fix_video() ? fix_video()->hash : "ID", "--from", shown(edit_text(g.fromEdit)), "--to",
                             shown(edit_text(g.toEdit))};
  if (!g.subModel.empty()) a.insert(a.end(), {"--model", g.subModel});
  if (*sub_source()) a.insert(a.end(), {"--lang", sub_source()});
  return a;
}

std::vector<std::string> redo_args() {
  std::vector<std::string> a{"sub", "--redo", fix_video()->hash, "--lang", *sub_source() ? sub_source() : "auto"};
  if (!g.subModel.empty()) a.insert(a.end(), {"--model", g.subModel});
  return a;
}

std::string fix_problem() {
  // Without models there was no check, and the reason is in subProblem.
  if (g.sub.models.empty()) return g.subProblem;
  std::string p = sub_problem(g.sub, g.subModel, {});
  if (!p.empty()) return p;
  if (!g.videoError.empty()) return "Cannot list the videos: " + g.videoError;
  if (g.videos.empty()) return "No video has subtitles yet. Run Auto Subtitles first; its videos are listed here afterwards.";
  if (!fix_video()) return "Choose a video.";
  return fix_range_problem(edit_text(g.fromEdit), edit_text(g.toEdit));
}

bool fix_range(long long& from, long long& to) {
  const SubVideoName* v = fix_video();
  std::string a = edit_text(g.fromEdit), b = edit_text(g.toEdit);
  return v && v->hash == g.rangeVideo && fix_range_problem(a, b).empty() && parse_clock(a, from) && parse_clock(b, to);
}

bool accepts_input() {
  return g.running < 0 && g.updState != UPD_INSTALLING;
}

bool can_paste() {
  return accepts_input() && g.subChecked;
}

bool can_redo() {
  return accepts_input() && g.subChecked && fix_video() && sub_problem(g.sub, g.subModel, {}).empty();
}

bool can_shift() {
  long long from = 0, to = 0;
  return accepts_input() && fix_range(from, to) && from > 0;
}

bool can_regen() {
  return accepts_input() && g.subChecked && whisper_ready();
}

std::wstring clock_text(long long ms) {
  long long s = ms / 1000;
  wchar_t b[32];
  if (s >= 3600) swprintf_s(b, L"%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60);
  else swprintf_s(b, L"%02lld:%02lld", s / 60, s % 60);
  return b;
}

void update_cue_note() {
  g.cueNote.clear();
  g.cueAlert = false;
  long long from = 0, to = 0;
  if (!g.subChecked || g.cues.state == SubCues::Unread || !fix_range(from, to)) return;
  if (g.cues.state == SubCues::NoSpeech) {
    g.cueNote = L"This video is marked as no speech, so it has no old line to cut.";
    return;
  }
  auto lines = [](std::size_t n) { return std::to_wstring(n) + (n == 1 ? L" old line" : L" old lines"); };
  std::wstring untimed = lines(g.cues.untimed) + (g.cues.untimed == 1 ? L" has" : L" have") + L" an unreadable time";
  CueCrossing x = sub_cue_crossing(g.cues, from, to);
  g.cueAlert = g.cues.state == SubCues::Failed || g.cues.untimed || x.cues;
  if (!g.cueAlert) {
    g.cueNote = L"No old line crosses the start or end of this part.";
  } else if (!x.cues) {
    g.cueNote = L"Not known whether this part cuts an old line: " +
                (g.cues.state == SubCues::Failed ? widen(g.cues.problem) : untimed) + L".";
  } else {
    std::size_t both = x.atStart + x.atEnd - x.cues;
    g.cueNote = lines(x.cues) + (x.cues == 1 ? L" crosses" : L" cross") + L" the edges and will be removed whole (start: " +
                std::to_wstring(x.atStart) + L", end: " + std::to_wstring(x.atEnd) +
                (both ? L", both: " + std::to_wstring(both) : std::wstring()) + L"). " +
                (x.hasSafe           ? L"Safe part: " + clock_text(x.safeFrom) + L" to " + clock_text(x.safeTo) + L"."
                 : g.cues.untimed    ? L"No safe part can be given: " + untimed + L"."
                                     : L"No safe part around it fits in " + std::to_wstring(FIX_MAX_MS / 1000) + L" seconds.");
  }
}

std::wstring track_language() {
  if (g.cues.state == SubCues::Unread) return {};
  std::wstring s = g.cues.state == SubCues::Ready ? L" Subtitle language: " + (g.cues.lang.empty() ? L"unknown" : widen(g.cues.lang)) + L"." : L"";
  if (!g.cues.pin.empty()) s += L" Pinned: " + widen(g.cues.pin) + L".";
  return g.cues.pinProblem.empty() ? s : s + L" " + widen(g.cues.pinProblem) + L".";
}

std::wstring scan_note() {
  const SubVideoName* v = fix_video();
  auto c = v ? g.scan.videos.find(v->hash) : g.scan.videos.end();
  if (g.scan.local.empty() || c == g.scan.videos.end()) return {};
  return L" Last Regenerate scan: " + widen(c->second.status) + L" (made by " +
         (c->second.version == "-" ? L"an unrecorded version" : widen(c->second.version)) + L", installed " + widen(g.scan.local) + L").";
}

// One note at a time: a failed Paste, then a warning about old lines, then the rest.
std::wstring fix_note() {
  if (g.pasteNote.empty()) return g.cueNote;
  return g.cueAlert && !g.pasteFailed ? g.cueNote + L" " + g.pasteNote : g.pasteNote;
}

Card fix_card() {
  std::wstring known = track_language() + scan_note();
  if (!g.subChecked) return {C_MUTED, L"Checking this PC...", L"Looking for Whisper, its models and FFmpeg."};
  if (g.fixProblem.empty()) return {C_GOOD, L"Ready to fix this part", sub_run_model(g.sub, g.subModel, {}).filename().wstring() + L"." + known};
  if (g.sub.models.empty() || !sub_problem(g.sub, g.subModel, {}).empty()) return {C_BAD, L"Whisper is not ready", widen(g.fixProblem)};
  if (!g.videoError.empty()) return {C_BAD, L"The videos cannot be listed", widen(g.videoError)};
  if (g.videos.empty()) return {C_WAIT, L"No video has subtitles yet", L"Run Auto Subtitles first; its videos are listed here afterwards."};
  if (!fix_video()) return {C_WAIT, L"Choose a video", L"The list holds the videos that Auto Subtitles has finished."};
  return {C_WAIT, L"Choose the part", widen(g.fixProblem) + known};
}

void update_fix() {
  update_cue_note();
  g.fixProblem = g.subChecked ? fix_problem() : std::string();
  g.fixCmd = L"localreel.exe";
  for (const std::string& a : fix_args()) g.fixCmd += L" " + widen(a);
  g.fixCard = fix_card();
}

void load_cues() {
  // A running job replaces subtitle files, and an open read handle would make that replacement fail.
  bool busy = g.running >= 0 && g.running != SERVE;
  g.cues = busy || g.rangeVideo.empty() ? SubCues{} : sub_read_cues(g.root, g.rangeVideo);
}

bool clear_stale_range() {
  const SubVideoName* cur = fix_video();
  std::string hash = cur ? cur->hash : std::string();
  if (hash == g.rangeVideo) return false;
  bool stale = !g.rangeVideo.empty();
  g.rangeVideo = hash;
  g.cues = {};
  g.pasteNote.clear();
  if (stale) {
    SetWindowTextW(g.fromEdit, L"");
    SetWindowTextW(g.toEdit, L"");
  }
  return true;
}

void fill_videos(VideoLoad& d) {
  g.videoError = std::move(d.videoError);
  if (!g.videoError.empty()) return;
  auto same = [](const SubVideoName& a, const SubVideoName& b) { return a.hash == b.hash && a.name == b.name; };
  if (std::equal(g.videos.begin(), g.videos.end(), d.videos.begin(), d.videos.end(), same)) return;
  const SubVideoName* cur = fix_video();
  std::string keep = cur ? cur->hash : std::string();
  g.videos = std::move(d.videos);
  SendMessageW(g.video, CB_RESETCONTENT, 0, 0);
  int sel = -1;
  for (std::size_t i = 0; i < g.videos.size(); i++) {
    SendMessageW(g.video, CB_ADDSTRING, 0, LPARAM(widen(g.videos[i].name).c_str()));
    if (g.videos[i].hash == keep) sel = int(i);
  }
  SendMessageW(g.video, CB_SETCURSEL, WPARAM(sel), 0);
  clear_stale_range();
}

Card sub_card() {
  const SubStatus& s = g.sub;
  if (!g.subChecked) return {C_MUTED, L"Checking this PC...", L"Looking for Whisper, its models and FFmpeg."};
  if (g.subProblem.empty())
    return {C_GOOD, L"Whisper is ready",
            sub_run_model(s, g.subModel, sub_target()).filename().wstring() + L"\n" +
                (s.gpu.empty() ? std::wstring(L"No NVIDIA GPU") : widen(s.gpu) + L", " + std::to_wstring(s.vramMB) + L" MB") + L" · " +
                std::to_wstring(s.hw.ramMB) + L" MB RAM · " + std::to_wstring(s.hw.threads) + L" threads"};
  if (sub_setup_state()) {
    SetupBytes b = sub_setup_bytes(s, g.subModel);
    std::string model = g.subModel.empty() ? std::string("model") : "model " + g.subModel;
    std::string parts = b.whisper && b.model ? " (Whisper " + mb_text(b.whisper) + ", " + model + " " + mb_text(b.model) + ")" : "";
    return {C_WAIT, s.whisper.empty() ? L"Whisper is not installed" : L"The " + widen(model) + L" is not downloaded",
            L"Setup downloads " + widen(mb_text(b.whisper + b.model) + parts) + L" and checks it by SHA-256." +
                (s.ffmpeg.empty() ? L" FFmpeg is missing too: put it next to localreel or on PATH." : L"")};
  }
  return {C_BAD, s.models.empty()                               ? L"This PC could not be checked"
                 : !s.gpuOk && !s.cpuOk                         ? L"This PC does not meet the requirements"
                 : !sub_problem(s, g.subModel, {}).empty()      ? (s.ffmpeg.empty() ? L"FFmpeg is missing" : L"Whisper cannot run")
                                                                : L"This model cannot translate to English",
          widen(g.subProblem)};
}

void update_sub() {
  update_fix();
  if (!g.sub.models.empty()) g.subProblem = sub_problem(g.sub, g.subModel, sub_target());
  g.subCmd = L"localreel.exe";
  for (const std::string& a : sub_args()) g.subCmd += L" " + widen(a);
  g.card = sub_card();
}

// A download shows its size; where two columns have no room for the long label, the short one is used.
std::wstring model_label(const SubModel& m, bool full) {
  std::wstring name = widen(m.name) + L" · ";
  if (m.installed) return name + L"ready";
  return name + std::to_wstring((m.bytes + (1u << 19)) >> 20) + (full ? L" MB download" : L" MB");
}

// A model that is not in the list of LocalReel keeps the label it got from its file.
std::wstring model_label(std::size_t i, bool full) {
  for (const SubModel& m : g.sub.models)
    if (m.name == g.modelNames[i]) return model_label(m, full);
  return g.sub.model.filename().wstring() + L" · ready";
}
void fill_models() {
  std::string preset;
  bool known = false, keep = false;
  g.modelNames.clear();
  for (const SubModel& m : g.sub.models) {
    bool chosen = g.sub.model.filename() == m.file;
    if (m.supported) {
      g.modelNames.push_back(m.name);
      if (chosen || (m.installed && !known)) preset = m.name;
    }
    known = known || chosen;
  }
  if (!g.modelNames.empty() && !g.sub.model.empty() && !known) {
    g.modelNames.push_back("");
  } else if (preset.empty()) {
    preset = sub_recommended_model(g.sub);
  }
  for (const std::string& n : g.modelNames) keep = keep || n == g.subModel;
  if (!g.modelsSet || !keep) g.subModel = preset;
  g.modelsSet = true;
  for (std::size_t i = 0; i < g.modelNames.size(); i++) {
    SetWindowTextW(g.models[i], model_label(i, true).c_str());
    SendMessageW(g.models[i], BM_SETCHECK, g.modelNames[i] == g.subModel ? BST_CHECKED : BST_UNCHECKED, 0);
  }
}

DWORD WINAPI load_videos(LPVOID p) {
  std::unique_ptr<VideoLoad> d(static_cast<VideoLoad*>(p));
  // An exception that leaves a thread would end the whole program.
  try {
    if (d->full) d->sub = sub_status(d->root);
  } catch (const std::exception& e) {
    d->sub = {};
    d->statusError = std::string("The hardware and tools could not be checked: ") + e.what();
  }
  {
    std::lock_guard<std::timed_mutex> lock(d->walk->reading);
    try {
      if (!d->walk->stop) d->videos = sub_fixable_videos(d->root, &d->walk->stop);
    } catch (const std::exception& e) {
      d->videoError = e.what();
    }
    d->stopped = d->walk->stop;
  }
  if (PostMessageW(d->wnd, WM_APP_SUBCHECK, 0, LPARAM(d.get()))) d.release();
  return 0;
}

bool start_load(bool full) {
  auto d = std::make_unique<VideoLoad>();
  d->wnd = g.wnd;
  d->root = g.root;
  d->full = full;
  d->walk = std::make_shared<FolderWalk>();
  g.walk = d->walk;
  HANDLE t = CreateThread(nullptr, 0, load_videos, d.get(), 0, nullptr);
  if (!t) return false;
  d.release();
  CloseHandle(t);
  g.loading = true;
  return true;
}

// Returns when no folder is open any more. A drive that does not answer is not waited for; then a rename may fail as before.
void stop_walk() {
  if (!g.walk) return;
  g.walk->stop = true;
  if (g.walk->reading.try_lock_for(std::chrono::seconds(2))) g.walk->reading.unlock();
}

bool only_lists_names(const std::vector<std::string>& args) {
  return args[0] == "scan" && std::find(args.begin(), args.end(), "--dry-run") != args.end();
}

bool renames_files(const std::vector<std::string>& args) {
  return (args[0] == "scan" || args[0] == "restore") && !only_lists_names(args);
}

DWORD WINAPI load_parts(LPVOID p) {
  std::unique_ptr<PartsLoad> d(static_cast<PartsLoad*>(p));
  try {
    d->parts = part_status(d->root, d->sub);
  } catch (const std::exception& e) {
    d->problem = std::string("The installed versions could not be read: ") + e.what();
  }
  if (PostMessageW(d->wnd, WM_APP_PARTS, 0, LPARAM(d.get()))) d.release();
  return 0;
}

// Only for the page Components, because it starts Whisper and FFmpeg for their versions.
void refresh_parts() {
  if (g.sel != COMPONENTS || !g.subChecked || !g.partsOld || g.partsLoading || !accepts_input()) return;
  auto d = std::make_unique<PartsLoad>();
  d->wnd = g.wnd;
  d->root = g.root;
  d->sub = g.sub;
  HANDLE t = CreateThread(nullptr, 0, load_parts, d.get(), 0, nullptr);
  if (!t) {
    g.partsProblem = "The installed versions could not be read (thread creation failed).";
    return;
  }
  d.release();
  CloseHandle(t);
  g.partsLoading = true;
  g.partsOld = false;
}

DWORD WINAPI load_latest(LPVOID p) {
  std::unique_ptr<LatestLoad> d(static_cast<LatestLoad*>(p));
  try {
    d->latest = latest_versions();
  } catch (const std::exception& e) {
    for (std::string& problem : d->latest.problem) problem = e.what();
  }
  if (PostMessageW(d->wnd, WM_APP_LATEST, 0, LPARAM(d.get()))) d.release();
  return 0;
}

// Runs only when its button is pressed.
void start_latest_check() {
  auto d = std::make_unique<LatestLoad>();
  d->wnd = g.wnd;
  HANDLE t = CreateThread(nullptr, 0, load_latest, d.get(), 0, nullptr);
  if (!t) {
    g.partsProblem = "The newest versions could not be checked (thread creation failed).";
    return;
  }
  d.release();
  CloseHandle(t);
  g.latestChecking = true;
}

void start_sub_check() {
  g.partsOld = true;
  g.subChecked = false;
  if (g.loading) {
    g.recheck = true;
  } else if (!start_load(true)) {
    g.subChecked = true;
    g.subProblem = "Hardware check could not start (thread creation failed).";
  }
  update_sub();
}

void refresh_videos() {
  if (g.sel != FIX || !g.subChecked || g.loading || g.running >= 0 || g.updState == UPD_INSTALLING) return;
  if (GetTickCount64() - g.loadedAt < LIST_REFRESH_MS) return;
  if (!start_load(false)) warn("The video list was not refreshed (thread creation failed).");
}

unsigned checked_options() {
  unsigned opts = 0;
  for (int i = 0; i < N_OPTS; i++)
    if (SendMessageW(g.checks[i], BM_GETCHECK, 0, 0) == BST_CHECKED) opts |= OPTS[i].bit;
  return opts;
}

void update_scan_cmd() {
  g.scanCmd = L"localreel.exe scan --disguise ";
  for (char c : disguise_list(checked_options())) g.scanCmd += wchar_t(c);
}

void set_options(unsigned opts) {
  for (int i = 0; i < N_OPTS; i++)
    SendMessageW(g.checks[i], BM_SETCHECK, (opts & OPTS[i].bit) ? BST_CHECKED : BST_UNCHECKED, 0);
  update_scan_cmd();
}

unsigned saved_options() {
  try {
    return read_disguise_options(g.root);
  } catch (const std::exception& e) {
    warn(std::string("Saved disguise options are unreadable: ") + e.what());
    return D_DEFAULT;
  }
}

const wchar_t* action_cmd(int i) {
  return i == SCAN ? g.scanCmd.c_str() : i == SUB ? g.subCmd.c_str() : i == FIX ? g.fixCmd.c_str() : ACTIONS[i].cmd;
}

int text_height(HDC dc, HFONT f, const wchar_t* s, int width, UINT flags = DT_WORDBREAK) {
  RECT r{0, 0, width, 0};
  SelectObject(dc, f);
  DrawTextW(dc, s, -1, &r, flags | DT_CALCRECT | DT_NOPREFIX);
  return r.bottom;
}

int fix_height(HDC dc, const wchar_t* s, int width, int maxLines) {
  int h = text_height(dc, g.caption, s, width, FIX_WRAP), most = maxLines * text_height(dc, g.caption, L"0", width);
  return h < most ? h : most;
}

std::wstring fix_hint() {
  return L"minutes:seconds, up to " + std::to_wstring(FIX_MAX_MS / 1000) + L" seconds";
}

// Without SWP_NOCOPYBITS Windows copies the old pixels of a control, which can already show the control moved there before it.
void place(HWND h, int x, int y, int w, int height) {
  SetWindowPos(h, nullptr, x, y, w, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
}

int text_width(HDC dc, HFONT f, const std::wstring& s) {
  SIZE size;
  SelectObject(dc, f);
  GetTextExtentPoint32W(dc, s.c_str(), int(s.size()), &size);
  return size.cx;
}

constexpr const wchar_t* SETUP_LABEL = L"Setup";

const Card& shown_card() {
  return g.sel == FIX ? g.fixCard : g.card;
}

int layout_card(HDC dc, int x, int y, int w) {
  const Card& card = shown_card();
  int pad = px(12), left = x + pad + px(18), right = x + w - pad;
  g.setupButton = {};
  bool setup = g.sel == SUB && sub_setup_state();
  int bw = text_width(dc, g.bold, SETUP_LABEL) + px(56), bh = px(34);
  if (setup) right -= bw + pad;
  int detail = g.sel == FIX ? fix_height(dc, card.detail.c_str(), right - left, FIX_CARD_LINES)
                            : text_height(dc, g.caption, card.detail.c_str(), right - left, FIX_WRAP);
  int h = text_height(dc, g.bold, card.title.c_str(), right - left) + px(2) + detail;
  if (h < bh) h = bh;
  g.card_r = {x, y, x + w, y + h + px(20)};
  g.cardText_r = {left, y + px(10), right, y + px(10) + h};
  int mid = (g.card_r.top + g.card_r.bottom) / 2;
  if (setup) g.setupButton = {right + pad, mid - bh / 2, right + pad + bw, mid - bh / 2 + bh};
  return g.card_r.bottom;
}

// Every button except the main ones: the same look, and as high as the row it is in.
RECT small_button(HDC dc, const wchar_t* label, int x, int y, int h) {
  return {x, y, x + text_width(dc, g.caption, label) + px(20), y + h};
}

RECT small_button_left_of(HDC dc, const wchar_t* label, int right, int y, int h) {
  return {right - text_width(dc, g.caption, label) - px(20), y, right, y + h};
}

// As high as a field, because most of them stand next to one.
int row_button_height() {
  RECT r;
  GetWindowRect(g.source, &r);
  return r.bottom - r.top;
}

std::wstring sentence(std::string s) {
  if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = char(s[0] - 'a' + 'A');
  return widen(s);
}

std::wstring part_text(int i) {
  if (g.parts.empty()) return g.partsProblem.empty() ? std::wstring(L"Checking...") : L"Not known";
  const PartStatus& p = g.parts[std::size_t(i)];
  std::wstring s = i == PART_MODEL && p.state == PartStatus::Found ? widen(p.text) : sentence(p.text);
  if (p.state == PartStatus::Missing && (i == PART_WHISPER || i == PART_MODEL)) s += L" · Setup is on the page Auto Subtitles";
  if (g.latestKnown) s += L"\nNewest: " + widen(part_latest_text(i, p, g.latest));
  return s;
}

std::wstring parts_note() {
  if (!g.partsProblem.empty()) return widen(g.partsProblem);
  if (g.latestKnown && g.latest.offline)
    return L"No connection to GitHub, so the newest versions are not known. Check the internet and try again. Everything else works without it.";
  return widen(parts_advice());
}

int layout_parts(HDC dc, int x, int y, int w) {
  int left = x + px(18), nameH = text_height(dc, g.bold, L"W", w), ch = row_button_height();
  for (int i = 0; i < N_PARTS; i++) {
    int h = nameH + px(1) + text_height(dc, g.caption, part_text(i).c_str(), x + w - left);
    g.parts_r[i] = {x, y, x + w, y + h};
    g.pages_r[i] = small_button_left_of(dc, PAGE_LABEL, x + w, y - px(3), ch);
    y += h + px(13);
  }
  g.advice_r = {x, y, x + w, y + text_height(dc, g.caption, parts_note().c_str(), w)};
  return g.advice_r.bottom;
}

void layout() {
  RECT c;
  GetClientRect(g.wnd, &c);
  HDC dc = GetDC(g.wnd);
  int m = px(8), ch = row_button_height(), edge = c.right - px(16);
  g.upd_r = {edge, px(14), edge, px(14) + ch};
  if (!g.updLabel.empty()) g.upd_r = small_button_left_of(dc, g.updLabel.c_str(), edge, px(14), ch);
  g.updNote_r = {px(180), px(14), g.upd_r.left - (g.updLabel.empty() ? 0 : px(10)), px(14) + ch};
  g.left = {m, px(76), m + px(290), c.bottom - m};
  g.right = {g.left.right + px(14), g.left.top, c.right - m, c.bottom - m};

  int y = g.left.top + px(6);
  int textW = g.left.right - g.left.left - px(12) - px(70);
  for (int i = 0; i < N_ACTIONS; i++) {
    int h = text_height(dc, g.bold, ACTIONS[i].title, textW) + px(2) + text_height(dc, g.caption, ACTIONS[i].meta, textW);
    int ih = (h > px(32) ? h : px(32)) + px(20);
    g.items[i] = {g.left.left + px(6), y, g.left.right - px(6), y + ih};
    y += ih + px(4);
  }

  Button b = button_state();
  int bw = text_width(dc, g.bold, b.label) + px(32) + (b.icon ? px(24) : 0), headH = px(34);
  g.button = {g.right.right - px(16) - bw, g.right.top + px(16), g.right.right - px(16), g.right.top + px(16) + headH};
  int headRight = g.button.left;
  if (g.sel == SUB || g.sel == SCAN) {
    RECT& second = g.sel == SUB ? g.whisperButton : g.previewButton;
    second = small_button_left_of(dc, g.sel == SUB ? whisper_button_label() : PREVIEW_LABEL, headRight - px(8), g.button.top, headH);
    headRight = second.left;
  }

  // Every page: title, description, status, choices, the command that they make, then the log.
  const Action& a = ACTIONS[g.sel];
  bool scan = g.sel == SCAN, sub = g.sel == SUB, fix = g.sel == FIX;
  int x = g.right.left + px(16), full = g.button.right - x, top = g.right.top + px(16);
  int headW = headRight - px(16) - x;
  g.head_r = {x, top, x + headW, top + text_height(dc, g.head, a.title, headW)};
  int descY = std::max(int(g.head_r.bottom) + px(4), int(g.button.bottom) + px(6));
  g.desc_r = {x, descY, x + full, descY + text_height(dc, g.caption, a.desc, full)};
  int bottom = g.desc_r.bottom;
  if (sub || fix) bottom = layout_card(dc, x, bottom + px(8), full);
  if (g.sel == COMPONENTS) bottom = layout_parts(dc, x, bottom + px(14), full);
  g.whisper_r = {};
  if (sub && !g.whisperLabel.empty()) {
    int ty = bottom + px(6), details = text_width(dc, g.caption, DETAILS_LABEL) + px(20);
    int tw = std::min(text_width(dc, g.caption, g.whisperLabel), full - details - px(10));
    g.whisperNote_r = {x, ty, x + tw, ty + ch};
    g.whisper_r = small_button(dc, DETAILS_LABEL, x + tw + px(10), ty, ch);
    bottom = g.whisper_r.bottom;
  }
  if (scan) {
    int ly = bottom + px(12);
    g.default_r = small_button_left_of(dc, DEFAULT_LABEL, x + full, ly, ch);
    g.all_r = small_button_left_of(dc, ALL_LABEL, g.default_r.left - px(8), ly, ch);
    g.opts_r = {x, ly, g.all_r.left - px(8), ly + ch};
    int col = full / 2, row = px(28), gy = ly + ch + px(6);
    for (int i = 0; i < N_OPTS; i++) place(g.checks[i], x + (i % 2) * col, gy + (i / 2) * row, col - px(8), row);
    bottom = gy + (N_OPTS + 1) / 2 * row;
  }
  if (sub || fix) {
    int gap = px(6), ly = bottom + px(10);
    int lh = text_height(dc, g.caption, L"Translate to", full), row = px(22);
    int n = int(g.modelNames.size());
    if (n) {
      auto columns = [&](bool longLabels) {
        int widest = 0;
        for (int i = 0; i < n; i++) widest = std::max(widest, text_width(dc, g.body, model_label(std::size_t(i), longLabels)));
        return full / (widest + px(36));
      };
      bool longLabels = columns(true) >= 2;
      int cols = columns(longLabels);
      // Set only when it differs, because a new text makes the button draw itself again.
      for (int i = 0; i < n; i++) {
        wchar_t now[128];
        GetWindowTextW(g.models[i], now, 128);
        if (std::wstring label = model_label(std::size_t(i), longLabels); label != now) SetWindowTextW(g.models[i], label.c_str());
      }
      cols = cols < 1 ? 1 : cols > n ? n : cols;
      g.model_r = {x, ly, x + full, ly + lh};
      int my = ly + lh + px(6);
      for (int i = 0; i < n; i++)
        place(g.models[i], x + i % cols * (full / cols), my + i / cols * row, full / cols - px(8), row);
      ly = my + (n + cols - 1) / cols * row + gap;
    }
    int labelW = text_width(dc, g.caption, L"Source language"), field = x + labelW + px(12);
    if (fix) {
      g.paste_r = small_button_left_of(dc, PASTE_LABEL, x + full, ly, ch);
      g.video_r = {x, ly, x + labelW, ly + ch};
      place(g.video, field, ly, g.paste_r.left - px(12) - field, ch);
      ly += ch + gap;
      // At the minimum window size this row has no room to spare.
      int tw = px(64), eh = text_height(dc, g.body, L"0", tw);
      g.part_r = {x, ly, x + labelW, ly + ch};
      g.fromBox = {field, ly, field + tw, ly + ch};
      g.until_r = {g.fromBox.right + px(8), ly, g.fromBox.right + px(8) + text_width(dc, g.caption, L"to"), ly + ch};
      g.toBox = {g.until_r.right + px(8), ly, g.until_r.right + px(8) + tw, ly + ch};
      g.start_r = {g.toBox.right + px(12), ly, g.toBox.right + px(12) + text_width(dc, g.caption, L"Start"), ly + ch};
      int sx = g.start_r.right + px(6);
      for (int i = 0; i < N_SHIFTS; i++) {
        g.shift_r[i] = small_button(dc, SHIFTS[i].label, sx, ly, ch);
        sx = g.shift_r[i].right + px(6);
      }
      g.hint_r = {};
      if (sx + px(6) + text_width(dc, g.caption, fix_hint()) <= x + full) g.hint_r = {sx + px(6), ly, x + full, ly + ch};
      place(g.fromEdit, g.fromBox.left + px(5), ly + (ch - eh) / 2, tw - px(10), eh);
      place(g.toEdit, g.toBox.left + px(5), ly + (ch - eh) / 2, tw - px(10), eh);
      ly += ch + gap;
      std::wstring note = fix_note();
      if (!note.empty()) {
        g.note_r = {x, ly, x + full, ly + fix_height(dc, note.c_str(), full, FIX_NOTE_LINES)};
        ly = g.note_r.bottom + gap;
      }
    }
    g.source_r = {x, ly, x + labelW, ly + ch};
    place(g.source, field, ly, px(180), ch);
    g.redo_r = small_button(dc, REDO_LABEL, field + px(192), ly, ch);
    g.regen_r = small_button(dc, REGEN_LABEL, field + px(192), ly, ch);
    ly += ch + gap;
    bottom = ly - gap;
    if (sub) {
      g.opts_r = {x, ly, x + full, ly + lh};
      int col = full / N_TARGETS, gy = ly + lh + px(6), sum = 0, widest = 0, at = x, wide[N_TARGETS];
      for (int i = 0; i < N_TARGETS; i++) {
        sum += wide[i] = text_width(dc, g.body, TARGETS[i].label) + px(30);
        widest = std::max(widest, wide[i]);
      }
      // Equal columns, or in a narrow window columns as wide as their text.
      bool equal = widest <= col - px(8);
      int space = std::max(0, (full - sum) / (N_TARGETS - 1));
      for (int i = 0; i < N_TARGETS; i++) {
        place(g.radios[i], at, gy, equal ? col - px(8) : wide[i], row);
        at += equal ? col : wide[i] + space;
      }
      bottom = gy + row;
    }
  }
  const wchar_t* cmd = action_cmd(g.sel);
  g.cmd_r = {x, bottom + px(8), x + full, bottom + px(8) + text_height(dc, g.mono, cmd, full)};
  for (HWND chk : g.checks) ShowWindow(chk, scan ? SW_SHOWNA : SW_HIDE);
  for (HWND r : g.radios) ShowWindow(r, sub ? SW_SHOWNA : SW_HIDE);
  ShowWindow(g.source, sub || fix ? SW_SHOWNA : SW_HIDE);
  for (HWND h : {g.video, g.fromEdit, g.toEdit}) ShowWindow(h, fix ? SW_SHOWNA : SW_HIDE);
  for (std::size_t i = 0; i < g.models.size(); i++)
    ShowWindow(g.models[i], (sub || fix) && i < g.modelNames.size() ? SW_SHOWNA : SW_HIDE);
  int ruleY = g.cmd_r.bottom + px(20);
  g.rule = {x, ruleY, x + full, ruleY + 1};
  g.out = {x, ruleY + px(16), x + full, g.right.bottom - px(16)};
  ReleaseDC(g.wnd, dc);

  int in = px(8);
  place(g.edit, g.out.left + in, g.out.top + in, g.out.right - g.out.left - 2 * in, g.out.bottom - g.out.top - 2 * in);
}

void refresh() {
  layout();
  // A control that is switched off or hidden would keep the keyboard for itself.
  HWND f = GetFocus();
  if (f && f != g.wnd && IsChild(g.wnd, f) && !(IsWindowEnabled(f) && IsWindowVisible(f))) {
    g.key = g.running >= 0 ? HIT_BUTTON : -1;
    SetFocus(g.wnd);
  }
  InvalidateRect(g.wnd, nullptr, FALSE);
}

void refresh_cues() {
  if (g.sel != FIX || !g.subChecked || g.running >= 0) return;
  load_cues();
  update_fix();
  refresh();
}

void set_time(HWND edit, long long ms) {
  SetWindowTextW(edit, clock_text(ms).c_str());
}

void shift_start(long long earlierMs) {
  long long from = 0, to = 0;
  if (!fix_range(from, to)) return;
  move_fix_start(from, to, earlierMs);
  set_time(g.fromEdit, from);
  set_time(g.toEdit, to);
}

std::string clipboard_text(std::string& problem) {
  std::string s;
  s.reserve(PASTE_MAX_CHARS);
  if (!OpenClipboard(g.wnd)) {
    problem = "The clipboard is in use by another program. Try again.";
    return s;
  }
  HANDLE h = GetClipboardData(CF_UNICODETEXT);
  const wchar_t* w = h ? static_cast<const wchar_t*>(GlobalLock(h)) : nullptr;
  if (w) {
    std::size_t n = wcsnlen(w, GlobalSize(h) / sizeof *w);
    for (std::size_t i = 0; i < n && i < PASTE_MAX_CHARS; i++) s += w[i] < 0x80 ? char(w[i]) : '?';
    if (n > PASTE_MAX_CHARS) problem = "The text on the clipboard is too long.";
    GlobalUnlock(h);
  } else {
    problem = "The clipboard has no text.";
  }
  CloseClipboard();
  return s;
}

void paste_fix() {
  FixPaste p;
  std::string clip = clipboard_text(p.problem);
  if (p.problem.empty()) p = parse_fix_paste(clip);
  auto v = std::find_if(g.videos.begin(), g.videos.end(), [&](const SubVideoName& x) { return x.hash == p.hash; });
  if (p.problem.empty() && !p.hash.empty() && v == g.videos.end())
    p.problem = "The video in the pasted command is not in this list. Only videos with subtitles in this folder are listed.";
  if (p.problem.empty()) {
    if (!p.hash.empty()) {
      SendMessageW(g.video, CB_SETCURSEL, WPARAM(v - g.videos.begin()), 0);
      if (clear_stale_range()) load_cues();
    }
    set_time(g.fromEdit, p.fromMs);
    if (p.toMs >= 0) set_time(g.toEdit, p.toMs);
    g.pasteNote = p.ignored.empty() ? std::wstring()
                                    : L"Pasted without " + widen(p.ignored) + L"; the choices here are unchanged.";
  } else {
    g.pasteNote = L"Nothing was pasted. " + widen(p.problem);
  }
  g.pasteFailed = !p.problem.empty();
  update_sub();
  refresh();
}

RECT hit_rect(int h) {
  if (h >= HIT_PAGE && h < HIT_SHIFT) return g.pages_r[h - HIT_PAGE];
  switch (h) {
    case HIT_SETUP: return g.setupButton;
    case -1: return g.items[g.sel];
    case HIT_BUTTON: return g.button;
    case HIT_ALL: return g.all_r;
    case HIT_DEFAULT: return g.default_r;
    case HIT_UPDATE: return g.upd_r;
    case HIT_PASTE: return g.paste_r;
    case HIT_REDO: return g.redo_r;
    case HIT_WHISPER: return g.whisper_r;
    case HIT_WHISPER_BUTTON: return g.whisperButton;
    case HIT_REGEN: return g.regen_r;
    case HIT_PREVIEW: return g.previewButton;
  }
  return h >= HIT_SHIFT ? g.shift_r[h - HIT_SHIFT] : g.items[h];
}

bool can_hit(int h);

void fill(HDC dc, const RECT& r, COLORREF c) {
  SetDCBrushColor(dc, c);
  FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void round_box(HDC dc, const RECT& r, int radius, COLORREF face, COLORREF edge) {
  SetDCBrushColor(dc, face);
  SetDCPenColor(dc, edge);
  RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
}

void text(HDC dc, HFONT f, COLORREF c, const wchar_t* s, int len, RECT r, UINT flags) {
  SelectObject(dc, f);
  SetTextColor(dc, c);
  DrawTextW(dc, s, len, &r, flags | DT_NOPREFIX);
}

// Every button that is not the main one of its page; `h` is its HIT_ number.
void second_button(HDC dc, int h, const wchar_t* label) {
  RECT r = hit_rect(h);
  bool enabled = can_hit(h);
  round_box(dc, r, px(8), !enabled ? C_DISABLED : g.hover == h ? C_SEL : C_ICONBOX, C_RULE);
  text(dc, g.caption, enabled ? C_TEXT : C_DISABLED_TEXT, label, -1, r, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
}

void main_button(HDC dc, const RECT& r, const Button& b, bool hot) {
  COLORREF face = !b.enabled ? C_DISABLED : hot ? C_ACCENT_HOT : C_ACCENT, ink = b.enabled ? C_ON_ACCENT : C_DISABLED_TEXT;
  round_box(dc, r, px(8), face, face);
  int iw = b.icon ? px(24) : 0, x = (r.left + r.right - iw - text_width(dc, g.bold, b.label)) / 2;
  if (b.icon) text(dc, g.icon, ink, &b.icon, 1, {x, r.top, x + px(16), r.bottom}, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
  text(dc, g.bold, ink, b.label, -1, {x + iw, r.top, r.right, r.bottom}, DT_SINGLELINE | DT_VCENTER);
}

void status_dot(HDC dc, int x, int middle, COLORREF c) {
  int r = px(5);
  round_box(dc, {x, middle - r, x + 2 * r, middle + r}, 2 * r, c, c);
}

void paint_card(HDC dc) {
  const Card& card = shown_card();
  round_box(dc, g.card_r, px(8), C_CARD, C_RULE);
  RECT r = g.cardText_r;
  int titleH = text_height(dc, g.bold, card.title.c_str(), r.right - r.left);
  status_dot(dc, g.card_r.left + px(12), r.top + text_height(dc, g.bold, L"W", r.right - r.left) / 2, card.dot);
  text(dc, g.bold, C_TEXT, card.title.c_str(), -1, r, DT_WORDBREAK);
  r.top += titleH + px(2);
  text(dc, g.caption, C_NOTE, card.detail.c_str(), -1, r, FIX_WRAP | DT_END_ELLIPSIS);
  if (g.sel == SUB && sub_setup_state()) main_button(dc, g.setupButton, {SETUP_LABEL, ICON_DOWNLOAD, accepts_input()}, g.hover == HIT_SETUP);
}

void paint_parts(HDC dc) {
  for (int i = 0; i < N_PARTS; i++) {
    RECT r = g.parts_r[i];
    PartStatus::State state = g.parts.empty() ? PartStatus::NotNeeded : g.parts[std::size_t(i)].state;
    int nameH = text_height(dc, g.bold, L"W", r.right - r.left);
    status_dot(dc, r.left, r.top + nameH / 2, state == PartStatus::Found ? C_GOOD : state == PartStatus::NotNeeded ? C_MUTED : C_WAIT);
    r.left += px(18);
    text(dc, g.bold, C_TEXT, widen(PART_LIST[i].name).c_str(), -1, {r.left, r.top, g.pages_r[i].left - px(8), r.top + nameH}, DT_SINGLELINE | DT_END_ELLIPSIS);
    second_button(dc, HIT_PAGE + i, PAGE_LABEL);
    r.top += nameH + px(1);
    text(dc, g.caption, C_NOTE, part_text(i).c_str(), -1, r, DT_WORDBREAK);
    if (i + 1 < N_PARTS) fill(dc, {g.parts_r[i].left, r.bottom + px(6), r.right, r.bottom + px(6) + 1}, C_BORDER);
  }
  bool problem = !g.partsProblem.empty() || (g.latestKnown && g.latest.offline);
  text(dc, g.caption, problem ? C_WAIT : C_NOTE, parts_note().c_str(), -1, g.advice_r, DT_WORDBREAK);
}

void focus_ring(HDC dc, RECT r, int radius) {
  SelectObject(dc, GetStockObject(NULL_BRUSH));
  SetDCPenColor(dc, C_TEXT);
  RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
  SelectObject(dc, GetStockObject(DC_BRUSH));
}

// Check boxes and radio buttons draw their own ring, see draw_check.
void paint_focus(HDC dc) {
  HWND f = GetFocus();
  if (!g.keys || !f) return;
  RECT r;
  if (f == g.wnd) {
    r = hit_rect(g.key);
    InflateRect(&r, px(2), px(2));
  } else if (f == g.fromEdit || f == g.toEdit) {
    r = f == g.fromEdit ? g.fromBox : g.toBox;
  } else if (f == g.edit) {
    r = g.out;
  } else if (f == g.source || f == g.video) {
    GetWindowRect(f, &r);
    MapWindowPoints(nullptr, g.wnd, reinterpret_cast<POINT*>(&r), 2);
    InflateRect(&r, px(2), px(2));
  } else {
    return;
  }
  focus_ring(dc, r, px(8));
}

void paint(HDC dc, const RECT& c) {
  fill(dc, c, C_BG);
  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, GetStockObject(DC_BRUSH));
  SelectObject(dc, GetStockObject(DC_PEN));

  text(dc, g.title, C_TEXT, L"LocalReel", -1, {px(16), px(10), c.right - px(16), px(42)}, DT_SINGLELINE);
  text(dc, g.caption, g.updState == UPD_AVAILABLE ? C_ACCENT : C_NOTE, g.updNote.c_str(), -1, g.updNote_r,
       DT_SINGLELINE | DT_RIGHT | DT_VCENTER | DT_END_ELLIPSIS);
  if (!g.updLabel.empty()) second_button(dc, HIT_UPDATE, g.updLabel.c_str());
  std::wstring sub = L"Collection folder: " + g.root.wstring();
  text(dc, g.caption, C_NOTE, sub.c_str(), -1, {px(16), px(44), c.right - px(16), px(64)}, DT_SINGLELINE | DT_END_ELLIPSIS);

  round_box(dc, g.left, px(10), C_PANEL, C_BORDER);
  for (int i = 0; i < N_ACTIONS; i++) {
    const RECT& r = g.items[i];
    bool sel = i == g.sel;
    if (sel || i == g.hover) round_box(dc, r, px(8), sel ? C_SEL : C_HOVER, sel ? C_SEL : C_HOVER);
    if (sel) {
      int cy = (r.top + r.bottom) / 2;
      round_box(dc, {r.left - px(3), cy - px(8), r.left, cy + px(8)}, px(3), C_ACCENT, C_ACCENT);
    }
    RECT ib{r.left + px(14), r.top + px(10), r.left + px(46), r.top + px(42)};
    round_box(dc, ib, px(8), C_ICONBOX, C_ICONBOX);
    text(dc, g.icon, C_TEXT, &ACTIONS[i].icon, 1, ib, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    RECT tr{r.left + px(60), r.top + px(10), r.right - px(10), r.bottom};
    tr.top += text_height(dc, g.bold, ACTIONS[i].title, tr.right - tr.left);
    text(dc, g.bold, C_TEXT, ACTIONS[i].title, -1, {tr.left, r.top + px(10), tr.right, tr.top}, DT_WORDBREAK);
    tr.top += px(2);
    text(dc, g.caption, C_NOTE, ACTIONS[i].meta, -1, tr, DT_WORDBREAK);
  }

  round_box(dc, g.right, px(10), C_PANEL, C_BORDER);
  const Action& a = ACTIONS[g.sel];
  text(dc, g.head, C_TEXT, a.title, -1, g.head_r, DT_WORDBREAK);
  text(dc, g.caption, C_NOTE, a.desc, -1, g.desc_r, DT_WORDBREAK);
  text(dc, g.mono, C_CMD, action_cmd(g.sel), -1, g.cmd_r, DT_WORDBREAK);
  auto label = [&](const wchar_t* s, const RECT& r) { text(dc, g.caption, C_NOTE, s, -1, r, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS); };
  if (g.sel == SCAN) {
    second_button(dc, HIT_PREVIEW, PREVIEW_LABEL);
    label(L"Disguise options (apply to new files)", g.opts_r);
    second_button(dc, HIT_ALL, ALL_LABEL);
    second_button(dc, HIT_DEFAULT, DEFAULT_LABEL);
  }
  if (g.sel == SUB || g.sel == FIX) {
    paint_card(dc);
    if (!g.modelNames.empty()) label((L"Whisper model (recommended for this PC: " + widen(sub_recommended_model(g.sub)) + L")").c_str(), g.model_r);
    label(L"Source language", g.source_r);
  }
  if (g.sel == COMPONENTS) paint_parts(dc);
  if (g.sel == SUB) {
    second_button(dc, HIT_WHISPER_BUTTON, whisper_button_label());
    if (!g.whisperLabel.empty()) {
      text(dc, g.caption, C_ACCENT, g.whisperLabel.c_str(), -1, g.whisperNote_r, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
      second_button(dc, HIT_WHISPER, DETAILS_LABEL);
    }
    second_button(dc, HIT_REGEN, REGEN_LABEL);
    label(sub_translate_note(g.subModel).empty() ? L"Translate to (a second pass per video)" : L"Translate to (English needs the model small or medium)", g.opts_r);
  }
  if (g.sel == FIX) {
    second_button(dc, HIT_PASTE, PASTE_LABEL);
    second_button(dc, HIT_REDO, REDO_LABEL);
    for (int i = 0; i < N_SHIFTS; i++) second_button(dc, HIT_SHIFT + i, SHIFTS[i].label);
    label(L"Video", g.video_r);
    label(L"Part", g.part_r);
    label(L"to", g.until_r);
    label(L"Start", g.start_r);
    label(fix_hint().c_str(), g.hint_r);
    std::wstring note = fix_note();
    if (!note.empty())
      text(dc, g.caption, g.cueAlert || !g.pasteNote.empty() ? C_TEXT : C_NOTE, note.c_str(), -1, g.note_r, FIX_WRAP | DT_END_ELLIPSIS);
    round_box(dc, g.fromBox, px(6), C_OUT, C_BORDER);
    round_box(dc, g.toBox, px(6), C_OUT, C_BORDER);
  }

  main_button(dc, g.button, button_state(), g.hover == HIT_BUTTON);

  SIZE ss;
  SelectObject(dc, g.bold);
  GetTextExtentPoint32W(dc, g.status, lstrlenW(g.status), &ss);
  RECT st{g.rule.right - ss.cx, g.rule.top - px(12), g.rule.right, g.rule.top + px(12)};
  fill(dc, {g.rule.left, g.rule.top, st.left - px(16), g.rule.bottom}, C_RULE);
  text(dc, g.bold, C_TEXT, g.status, -1, st, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);

  round_box(dc, g.out, px(10), C_OUT, C_BORDER);
  if (!g.hasLog)
    text(dc, g.body, C_NOTE, g.sel == COMPONENTS ? L"Messages appear here." : L"Pick an action and press Run; output appears here as it runs.", -1, g.out,
         DT_SINGLELINE | DT_CENTER | DT_VCENTER);
  paint_focus(dc);
}

LRESULT draw_check(const NMCUSTOMDRAW* cd) {
  if (cd->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
  HDC dc = cd->hdc;
  HWND h = cd->hdr.hwndFrom;
  fill(dc, cd->rc, C_PANEL);
  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, GetStockObject(DC_BRUSH));
  SelectObject(dc, GetStockObject(DC_PEN));
  bool on = SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
  bool enabled = IsWindowEnabled(h) != FALSE;
  bool hot = enabled && (cd->uItemState & CDIS_HOT);
  bool radio = is_radio(h);
  int s = px(16), cy = (cd->rc.top + cd->rc.bottom) / 2;
  RECT box{cd->rc.left, cy - s / 2, cd->rc.left + s, cy + s / 2};
  if (radio) {
    COLORREF face = !enabled ? C_DISABLED_TEXT : hot ? C_ACCENT_HOT : C_ACCENT;
    round_box(dc, box, s, on ? face : C_OUT, on ? face : hot ? C_MUTED : C_RULE);
    if (on) round_box(dc, {box.left + s * 5 / 16, cy - s * 3 / 16, box.right - s * 5 / 16, cy + s * 3 / 16}, s, C_ON_ACCENT, C_ON_ACCENT);
  } else if (on) {
    COLORREF face = !enabled ? C_DISABLED_TEXT : hot ? C_ACCENT_HOT : C_ACCENT;
    round_box(dc, box, px(4), face, face);
    HPEN pen = CreatePen(PS_SOLID, px(2), C_ON_ACCENT);
    HGDIOBJ old = SelectObject(dc, pen);
    POINT tick[3] = {{box.left + s / 4, cy}, {box.left + s * 7 / 16, cy + s * 3 / 16}, {box.left + s * 3 / 4, cy - s / 4}};
    Polyline(dc, tick, 3);
    SelectObject(dc, old);
    DeleteObject(pen);
  } else {
    round_box(dc, box, px(4), C_OUT, hot ? C_MUTED : C_RULE);
  }
  wchar_t label[128];
  GetWindowTextW(h, label, 128);
  text(dc, g.body, enabled ? C_TEXT : C_DISABLED_TEXT, label, -1, {box.right + px(8), cd->rc.top, cd->rc.right, cd->rc.bottom},
       DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
  if (g.keys && GetFocus() == h) focus_ring(dc, cd->rc, px(6));
  return CDRF_SKIPDEFAULT;
}

// Whether a part of the window that is not a control of Windows can be used now, with the mouse or with Enter.
bool can_hit(int h) {
  if (h >= HIT_PAGE && h < HIT_SHIFT) return g.sel == COMPONENTS;
  switch (h) {
    case HIT_SETUP: return g.sel == SUB && accepts_input() && sub_setup_state();
    case HIT_BUTTON: return button_state().enabled;
    case HIT_UPDATE: return update_clickable();
    case HIT_WHISPER_BUTTON: return g.sel == SUB && whisper_ready();
    case HIT_WHISPER: return g.sel == SUB && whisper_clickable();
    case HIT_PREVIEW:
    case HIT_ALL:
    case HIT_DEFAULT: return g.sel == SCAN && accepts_input();
    case HIT_REGEN: return g.sel == SUB && can_regen();
    case HIT_PASTE: return g.sel == FIX && can_paste();
    case HIT_REDO: return g.sel == FIX && can_redo();
  }
  return h >= HIT_SHIFT ? g.sel == FIX && can_shift() : accepts_input();
}

std::wstring busy_reason() {
  if (g.updState == UPD_INSTALLING) return L"LocalReel is being updated. It restarts by itself.";
  if (g.stopping) return L"The current job is being stopped.";
  if (g.running >= 0) return L"A job is running. Wait for it, or press Stop.";
  return {};
}

// Why a button or a choice of this page cannot be used now; empty when it can.
std::wstring off_reason(int h) {
  if (can_hit(h)) return {};
  std::wstring busy = busy_reason();
  if (!busy.empty()) return busy;
  if (h == HIT_BUTTON && g.sel == COMPONENTS) return g.latestChecking ? L"GitHub is being asked." : L"The installed versions are still being read.";
  if (h == HIT_WHISPER_BUTTON || h == HIT_WHISPER) return L"The Whisper version is being checked.";
  if (!g.subChecked) return L"This PC is still being checked.";
  if (h == HIT_REGEN) return L"The Whisper version is being checked.";
  if (h == HIT_BUTTON && g.sel == SUB) return sub_setup_state() ? g.card.title + L". Press Setup first." : g.card.detail;
  if (h == HIT_BUTTON && g.sel == FIX) return widen(g.fixProblem);
  if (h == HIT_REDO) return fix_video() ? widen(sub_problem(g.sub, g.subModel, {})) : L"Choose a video first.";
  long long from = 0, to = 0;
  if (h >= HIT_SHIFT) return fix_range(from, to) ? L"The part already starts at 00:00." : L"Type a valid start and end first.";
  return {};
}

// One stop of the Tab key: a control of Windows, or a HIT_ number (-1 is the list of actions).
struct TabStop {
  int hit = -1;
  HWND control = nullptr;
};

// Every stop of the page that is shown, in the order of the eye, whether it can be used now or not.
std::vector<TabStop> tab_stops() {
  std::vector<TabStop> out(1);
  auto controls = [&](auto&& list) {
    for (HWND h : list) out.push_back({-1, h});
  };
  auto control = [&](HWND h) { out.push_back({-1, h}); };
  if (g.sel == SCAN) out.push_back({HIT_PREVIEW});
  if (g.sel == SUB) out.push_back({HIT_WHISPER_BUTTON});
  out.push_back({HIT_BUTTON});
  if (g.sel == SUB) out.push_back({HIT_SETUP});
  if (g.sel == COMPONENTS)
    for (int i = 0; i < N_PARTS; i++) out.push_back({HIT_PAGE + i});
  if (g.sel == SCAN) {
    out.push_back({HIT_ALL});
    out.push_back({HIT_DEFAULT});
    controls(g.checks);
  }
  if (g.sel == SUB) out.push_back({HIT_WHISPER});
  if (g.sel == SUB || g.sel == FIX) controls(g.models);
  if (g.sel == FIX) {
    control(g.video);
    out.push_back({HIT_PASTE});
    control(g.fromEdit);
    control(g.toEdit);
    for (int i = 0; i < N_SHIFTS; i++) out.push_back({HIT_SHIFT + i});
  }
  if (g.sel == SUB || g.sel == FIX) {
    control(g.source);
    out.push_back({g.sel == SUB ? HIT_REGEN : HIT_REDO});
  }
  if (g.sel == SUB) controls(g.radios);
  control(g.edit);
  out.push_back({HIT_UPDATE});
  return out;
}

// What the mouse is on when it cannot be used. Windows sends the mouse over a control that is switched off to this window.
std::wstring off_under(POINT p, RECT& r) {
  for (int i = 0; i < N_ACTIONS; i++)
    if (r = g.items[i]; PtInRect(&r, p)) return off_reason(i);
  for (const TabStop& stop : tab_stops()) {
    if (stop.control) {
      if (!IsWindowVisible(stop.control) || IsWindowEnabled(stop.control)) continue;
      GetWindowRect(stop.control, &r);
      MapWindowPoints(nullptr, g.wnd, reinterpret_cast<POINT*>(&r), 2);
      if (PtInRect(&r, p)) return busy_reason();
    } else if (stop.hit >= 0) {
      if (r = hit_rect(stop.hit); PtInRect(&r, p)) return off_reason(stop.hit);
    }
  }
  return {};
}

// One tool tip for the whole window. It gets the text and the place of what the mouse is on.
void set_tip(POINT p) {
  RECT r{};
  std::wstring why = off_under(p, r);
  if (why.empty()) r = {};
  if (why == g.tipText && EqualRect(&r, &g.tip_r)) return;
  g.tipText = why;
  g.tip_r = r;
  TOOLINFOW t{};
  t.cbSize = sizeof t;
  t.hwnd = g.wnd;
  t.rect = r;
  t.lpszText = g.tipText.data();
  SendMessageW(g.tip, TTM_POP, 0, 0);
  SendMessageW(g.tip, TTM_NEWTOOLRECTW, 0, LPARAM(&t));
  SendMessageW(g.tip, TTM_UPDATETIPTEXTW, 0, LPARAM(&t));
}

int hit(POINT p) {
  for (int h = 0; h < HIT_SHIFT + N_SHIFTS; h++)
    if (RECT r = hit_rect(h); PtInRect(&r, p) && can_hit(h)) return h;
  return -1;
}

// The next one that can be used, going round; `now` itself when there is no other.
std::size_t next_stop(std::size_t count, std::size_t now, bool back, const std::function<bool(std::size_t)>& usable) {
  for (std::size_t n = 1; n < count; n++) {
    std::size_t i = (now + (back ? count - n : n)) % count;
    if (usable(i)) return i;
  }
  return now;
}

// Of a group of radio buttons only the chosen one is a stop; the arrow keys choose another one.
bool can_stop(const TabStop& s) {
  if (!s.control) return s.hit < 0 || can_hit(s.hit);
  return IsWindowEnabled(s.control) && IsWindowVisible(s.control) &&
         (!is_radio(s.control) || SendMessageW(s.control, BM_GETCHECK, 0, 0) == BST_CHECKED);
}

void show_focus(bool keys) {
  g.keys = keys;
  InvalidateRect(g.wnd, nullptr, FALSE);
  if (HWND f = GetFocus(); f && f != g.wnd) InvalidateRect(f, nullptr, FALSE);
}

void move_focus(bool back) {
  for (HWND list : {g.source, g.video})
    if (SendMessageW(list, CB_GETDROPPEDSTATE, 0, 0)) SendMessageW(list, CB_SHOWDROPDOWN, FALSE, 0);
  std::vector<TabStop> stops = tab_stops();
  HWND f = GetFocus();
  std::size_t now = 0;
  for (std::size_t i = 0; i < stops.size(); i++)
    if (f == g.wnd ? !stops[i].control && stops[i].hit == g.key : stops[i].control == f) now = i;
  const TabStop& next = stops[next_stop(stops.size(), now, back, [&](std::size_t i) { return can_stop(stops[i]); })];
  if (f && f != g.wnd) InvalidateRect(f, nullptr, FALSE);
  // Set before the focus, because a radio button reports a click when it gets the focus.
  g.keys = true;
  g.key = next.hit;
  SetFocus(next.control ? next.control : g.wnd);
  show_focus(true);
}

// The arrow keys inside a group of radio buttons.
bool choose_radio(HWND now, bool back) {
  std::vector<HWND> group;
  if (radio_index(now) >= 0) group.assign(std::begin(g.radios), std::end(g.radios));
  else if (model_index(now) >= 0) group = g.models;
  auto at = std::find(group.begin(), group.end(), now);
  if (at == group.end()) return false;
  HWND next = group[next_stop(group.size(), std::size_t(at - group.begin()), back,
                              [&](std::size_t i) { return IsWindowEnabled(group[i]) && IsWindowVisible(group[i]); })];
  if (next == now) return true;
  g.keys = true;
  SetFocus(next);
  SendMessageW(next, BM_CLICK, 0, 0);
  show_focus(true);
  return true;
}

void set_hover(int h) {
  if (h == g.hover) return;
  g.hover = h;
  InvalidateRect(g.wnd, nullptr, FALSE);
}

DWORD WINAPI serve_job(LPVOID) {
  int rc = run_command(g.root, g.jobArgs);
  PostMessageW(g.wnd, WM_APP_DONE, WPARAM(rc), 0);
  return 0;
}

// The job can still hold whisper-cli after the child itself has ended. Only an empty job has let go of every subtitle file.
void empty_job() {
  JOBOBJECT_BASIC_ACCOUNTING_INFORMATION a{};
  for (;;) {
    if (!QueryInformationJobObject(g.childJob, JobObjectBasicAccountingInformation, &a, sizeof a, nullptr)) {
      warn("Windows does not tell whether every program of this run has ended: " + os::last_error().message());
      return;
    }
    if (!a.ActiveProcesses) return;
    TerminateJobObject(g.childJob, 1);
    Sleep(20);
  }
}

// Not read until the end of the pipe, because a program that another thread starts at the same time can inherit its write end.
void read_task(HANDLE out) {
  for (bool ended = false;;) {
    char buf[4096];
    DWORD n = 0;
    if (PeekNamedPipe(out, nullptr, 0, nullptr, &n, nullptr) && n && ReadFile(out, buf, sizeof buf, &n, nullptr)) {
      g.taskOut.append(buf, n);
      std::fwrite(buf, 1, n, stdout);
    } else if (ended) {
      break;
    } else if (WaitForSingleObject(g.child, 50) == WAIT_OBJECT_0) {
      // The browser that a scan opened also belongs to its job, and only the tasks wait for every program.
      if (g.task != TASK_NONE) empty_job();
      ended = true;
    }
  }
  CloseHandle(out);
}

DWORD WINAPI wait_child(LPVOID out) {
  if (out) read_task(out);
  WaitForSingleObject(g.child, INFINITE);
  DWORD rc = 1;
  GetExitCodeProcess(g.child, &rc);
  PostMessageW(g.wnd, WM_APP_DONE, WPARAM(rc), 0);
  return 0;
}

bool start_child() {
  std::wstring exe(32768, L'\0');
  exe.resize(GetModuleFileNameW(nullptr, exe.data(), DWORD(exe.size())));
  std::wstring cmd = L"\"" + exe + L"\"";
  for (const std::string& a : g.jobArgs) cmd += L" " + widen(a);
  HANDLE log = nullptr, out = nullptr;
  if (g.capture) {
    if (!CreatePipe(&out, &log, nullptr, 0)) return false;
    SetHandleInformation(log, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
  } else if (!DuplicateHandle(GetCurrentProcess(), reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stdout))), GetCurrentProcess(),
                              &log, 0, TRUE, DUPLICATE_SAME_ACCESS)) {
    return false;
  }
  SIZE_T size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
  std::vector<char> attrs(size);
  STARTUPINFOEXW si{};
  si.StartupInfo.cb = sizeof si;
  si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  si.StartupInfo.hStdOutput = log;
  si.StartupInfo.hStdError = log;
  si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrs.data());
  bool listOk = InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size) != FALSE;
  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
  li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  PROCESS_INFORMATION pi{};
  bool ok = listOk && job &&
            UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &log, sizeof log, nullptr,
                                      nullptr) &&
            SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li) &&
            CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE,
                           CREATE_SUSPENDED | CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr,
                           &si.StartupInfo, &pi);
  if (listOk) DeleteProcThreadAttributeList(si.lpAttributeList);
  CloseHandle(log);
  if (ok && !AssignProcessToJobObject(job, pi.hProcess)) {
    TerminateProcess(pi.hProcess, 1);
    ok = false;
  }
  if (pi.hThread) {
    if (ok) ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
  }
  if (ok) {
    g.child = pi.hProcess;
    g.childJob = job;
    if (HANDLE t = CreateThread(nullptr, 0, wait_child, out, 0, nullptr)) {
      CloseHandle(t);
      return true;
    }
    TerminateJobObject(job, 1);
    g.child = g.childJob = nullptr;
  }
  if (pi.hProcess) CloseHandle(pi.hProcess);
  if (job) CloseHandle(job);
  if (out) CloseHandle(out);
  return false;
}

void close_child(bool keepBrowser) {
  if (!g.childJob) return;
  if (keepBrowser) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
    SetInformationJobObject(g.childJob, JobObjectExtendedLimitInformation, &li, sizeof li);
  }
  CloseHandle(g.childJob);
  CloseHandle(g.child);
  g.child = g.childJob = nullptr;
}

void enable_checks(bool on) {
  for (HWND c : g.checks) EnableWindow(c, on);
  for (HWND r : g.radios) EnableWindow(r, on);
  for (HWND r : g.models) EnableWindow(r, on);
  for (HWND h : {g.source, g.video, g.fromEdit, g.toEdit}) EnableWindow(h, on);
}

void start_job(std::vector<std::string> args, Task task = TASK_NONE) {
  if (task != TASK_REGEN && task != TASK_RECOVER) SetWindowTextW(g.edit, L"");
  show_log();
  g.jobArgs = std::move(args);
  g.task = task;
  g.capture = g.sel != SERVE;
  g.taskOut.clear();
  g.scan = {};
  bool started = false;
  if (g.sel != SERVE) {
    // finish() loads the list again.
    if (renames_files(g.jobArgs)) stop_walk();
    started = start_child();
  } else if (HANDLE t = CreateThread(nullptr, 0, serve_job, nullptr, 0, nullptr)) {
    CloseHandle(t);
    started = true;
  }
  if (started) {
    enable_checks(false);
    g.running = g.sel;
    g.cues = {};
    g.pasteNote.clear();
    update_fix();
    g.status = g.sel == SERVE          ? L"Server running"
               : task == TASK_SCAN    ? L"Scanning"
               : task == TASK_RECOVER ? L"Recovering"
                                      : L"Running";
  } else {
    g.task = TASK_NONE;
    g.status = L"Could not start";
  }
}

int ask(const std::wstring& head, const std::wstring& body, const wchar_t* icon, const std::vector<TASKDIALOG_BUTTON>& buttons,
        int normal) {
  TASKDIALOGCONFIG c{};
  c.cbSize = sizeof c;
  c.hwndParent = g.wnd;
  c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
  c.pszWindowTitle = L"LocalReel";
  c.pszMainIcon = icon;
  c.pszMainInstruction = head.c_str();
  c.pszContent = body.c_str();
  c.cButtons = UINT(buttons.size());
  c.pButtons = buttons.data();
  c.nDefaultButton = normal;
  int pressed = IDCANCEL;
  if (FAILED(TaskDialogIndirect(&c, &pressed, nullptr, nullptr))) {
    MessageBoxW(g.wnd, L"Cannot show the question.", L"LocalReel", MB_ICONERROR);
    return IDCANCEL;
  }
  return pressed;
}

RegenScan parse_scan(const std::string& out) {
  RegenScan s;
  std::istringstream in(out);
  std::string line;
  while (std::getline(in, line)) {
    if (line.ends_with('\r')) line.pop_back();
    // A plan counts only as the last line, where a dry run that came to its end puts it.
    s.plan.clear();
    auto take = [&](std::string_view key, std::string& to) {
      if (!line.starts_with(key)) return false;
      to = line.substr(key.size());
      return true;
    };
    std::size_t n = 0, tracks = 0, unread = 0;
    if (take("[PLAN] ", s.plan)) {
      if (!is_sha256(s.plan)) s.plan.clear();
    } else if (take("[INFO] Local Whisper version: ", s.local)) {
      if (s.local.ends_with('.')) s.local.pop_back();
    } else if (sscanf_s(line.c_str(), "[INFO] %zu candidates have", &n) == 1) {
      (line.find("unchecked translation") != std::string::npos ? s.unchecked : s.fixes) = n;
    } else if (sscanf_s(line.c_str(), "[DONE] Dry run: %zu of %zu tracks are candidates, %zu tracks", &n, &tracks, &unread) == 3) {
      s.candidates = n;
      s.unread = unread;
    } else if (line.size() > 16 && line[16] == ' ' && is_hex16(line.substr(0, 16))) {
      RegenScan::Video& v = s.videos[line.substr(0, 16)];
      std::istringstream(line.substr(16)) >> v.status >> v.version;
    } else if (!take("[INFO] Whisper model: ", s.settings) && !take("[WARN] The local Whisper version is unknown ", s.unknown) &&
               !take("[INFO] No plan, so --regenerate cannot start: ", s.problem)) {
      for (int i = 0; i < N_STATUSES; i++)
        if (line.starts_with(std::string(STATUSES[i]) + " "))
          sscanf_s(line.c_str() + std::strlen(STATUSES[i]), "%zu", &s.counts[i]);
    }
  }
  return s;
}

std::string error_line(const std::string& out) {
  constexpr std::string_view KEY = "[ERROR] ";
  std::istringstream in(out);
  std::string line;
  while (std::getline(in, line))
    if (line.starts_with(KEY)) return line.substr(KEY.size(), line.find('\r') - KEY.size());
  return "The log has the details.";
}

std::wstring count_text(std::size_t n, const wchar_t* what) {
  return std::to_wstring(n) + L" " + what + (n == 1 ? L"" : L"s");
}

std::wstring scan_text(const RegenScan& s, bool all) {
  std::wstring t = L"Installed Whisper: " + (s.local.empty() ? L"unknown " + widen(s.unknown) : widen(s.local)) + L"\nScope: " +
                   (all ? L"all (Outdated, and Legacy: subtitles without a recorded version)" : L"outdated (made by an older Whisper)") +
                   L"\n\n";
  for (int i = 0; i < N_STATUSES; i++) t += (i ? L" · " : L"") + widen(STATUSES[i]) + L" " + std::to_wstring(s.counts[i]);
  t += L"\nCandidates: " + std::to_wstring(s.candidates) + L" (listed in the log)";
  if (s.unread) t += L"\nCould not be checked: " + count_text(s.unread, L"track") + L", see the log";
  return t;
}

// The names that sub --recover looks for: ID.tx in regen, ID.stage and ID.undo in undo.
std::size_t unfinished_changes(const fs::path& root) {
  std::set<std::wstring> videos;
  for (const wchar_t* sub : {L"regen", L"undo"}) {
    fs::path dir = root / THUMB_DIR / sub;
    if (!fs::exists(dir)) continue;
    for (const auto& e : fs::directory_iterator(dir)) {
      fs::path id = e.path().stem(), ext = e.path().extension();
      if (is_hex16(u8s(id)) && (ext == L".tx" || ext == L".stage" || ext == L".undo")) videos.insert(id.wstring());
    }
  }
  return videos.size();
}

void report(const std::wstring& head, std::wstring body, const wchar_t* icon) {
  std::size_t open = 0;
  try {
    open = unfinished_changes(g.root);
  } catch (const std::exception& e) {
    body += L"\n\nLocalReel could not check whether an interrupted change is left: " + widen(e.what());
    icon = TD_WARNING_ICON;
  }
  if (!open) {
    ask(head, body, icon, {{IDCANCEL, L"Close"}}, IDCANCEL);
    return;
  }
  body += L"\n\nA fix, undo, restore or regeneration of " + count_text(open, L"video") +
          L" was interrupted. Recover Now only finishes or undoes that. It transcribes nothing and starts no regeneration.";
  if (ask(head, body, TD_WARNING_ICON, {{ID_GO, L"Recover Now"}, {IDCANCEL, L"Later"}}, IDCANCEL) == ID_GO)
    start_job({"sub", "--recover"}, TASK_RECOVER);
}

void start_scan(const char* scope) {
  g.regenArgs = {"sub", "--regenerate", scope};
  if (!g.subModel.empty()) g.regenArgs.insert(g.regenArgs.end(), {"--model", g.subModel});
  if (*sub_source()) g.regenArgs.insert(g.regenArgs.end(), {"--lang", sub_source()});
  std::vector<std::string> args = g.regenArgs;
  args.push_back("--dry-run");
  start_job(std::move(args), TASK_SCAN);
}

void scan_done(int rc) {
  RegenScan s = parse_scan(g.taskOut);
  // The dry run ends with 1 when it only could not read some track.
  if (rc != 0 && rc != 1) s.plan.clear();
  g.scan = s;
  update_sub();
  bool all = g.regenArgs[2] == "all";
  bool other = s.counts[all ? ST_OUTDATED : ST_LEGACY] != 0;
  std::vector<TASKDIALOG_BUTTON> buttons;
  if (other) buttons.push_back({ID_OTHER_SCOPE, all ? L"Only Outdated..." : L"Include Legacy..."});
  int choice = IDCANCEL;
  if (s.plan.empty()) {
    std::wstring body = s.problem.empty() ? L"The scan did not finish. " + widen(error_line(g.taskOut))
                                          : widen(s.problem) + L"\n\n" + scan_text(s, all);
    if (s.problem != NO_CANDIDATES || !other) {
      report(L"Nothing can be made again now", body, TD_INFORMATION_ICON);
      return;
    }
    buttons.push_back({IDCANCEL, L"Close"});
    choice = ask(L"No subtitles were made by an older Whisper", body, TD_INFORMATION_ICON, buttons, IDCANCEL);
  } else {
    std::wstring body = scan_text(s, all) + L"\nWith an unchecked translation: " + std::to_wstring(s.unchecked) +
                        L" (not known whether it matches its original)\nWith a recorded fix: " + std::to_wstring(s.fixes) +
                        L" (only the last fix of a video is recorded, so more parts can have been fixed)\n\nWhisper model: " +
                        widen(s.settings) +
                        L"\nBackup folder: .thumbnails/regen/\n\nEvery video is backed up first. Then its original subtitles are replaced, "
                        L"including fixed parts. Translations are kept, but not made again. A long list can take hours.";
    buttons.insert(buttons.begin(), {ID_GO, L"Make Again"});
    buttons.push_back({IDCANCEL, L"Cancel"});
    choice = ask(L"Make the subtitles of " + count_text(s.candidates, L"video") + L" again?", body, TD_WARNING_ICON, buttons, IDCANCEL);
  }
  if (choice == ID_OTHER_SCOPE) start_scan(all ? "outdated" : "all");
  if (choice != ID_GO) return;
  std::vector<std::string> args = g.regenArgs;
  args.insert(args.end(), {"--yes", "--expect", s.plan});
  start_job(std::move(args), TASK_REGEN);
}

std::wstring backup_text(const std::string& out) {
  constexpr std::string_view KEY = ": backup ";
  std::istringstream in(out);
  std::string line;
  std::wstring t;
  std::size_t n = 0;
  while (std::getline(in, line)) {
    std::size_t at = line.find(KEY);
    if (!line.starts_with("[INFO] ") || at != 23 || !is_hex16(line.substr(7, 16))) continue;
    if (line.ends_with('\r')) line.pop_back();
    if (n++ < RESULT_LINES) t += L"\n" + widen(line.substr(7, 16)) + L"  " + widen(line.substr(at + KEY.size()));
  }
  if (!n) return L"\n\nNo backup was made.";
  return L"\n\nBackups in .thumbnails/regen/ (video ID, backup ID):" + t +
         (n > RESULT_LINES ? L"\nand " + std::to_wstring(n - RESULT_LINES) + L" more in the log" : std::wstring()) +
         L"\n\nTo go back: localreel sub --restore-regen ID, with the video ID.";
}

void regen_done(int rc, bool stopped) {
  constexpr std::string_view DONE = "\n[DONE] ";
  const std::string& out = g.taskOut;
  std::size_t at = out.find(std::string(DONE) + "Subtitles made again: ");
  if (rc == 3 && !stopped) {
    report(L"Something changed since the scan",
           widen(error_line(out)) + L"\n\nThe regeneration was cancelled before it changed any file. Press Regenerate to scan again.",
           TD_WARNING_ICON);
  } else if (at != std::string::npos) {
    std::size_t from = at + DONE.size();
    report(rc == 0 ? L"The subtitles were made again" : L"Not every video was made again",
           widen(out.substr(from, out.find_first_of("\r\n", from) - from)) + backup_text(out),
           rc == 0 ? TD_INFORMATION_ICON : TD_WARNING_ICON);
  } else if (stopped) {
    report(L"The regeneration was stopped",
           L"LocalReel waited until every program of this run had ended. Videos that were finished before keep their new subtitles." +
               backup_text(out),
           TD_INFORMATION_ICON);
  } else {
    report(L"The regeneration did not finish", widen(error_line(out)) + backup_text(out), TD_WARNING_ICON);
  }
}

void recover_done(int rc, bool stopped) {
  if (stopped) {
    report(L"The recovery was stopped", L"LocalReel waited until the program had ended.", TD_INFORMATION_ICON);
  } else if (rc == 0) {
    ask(L"The interrupted changes are settled", L"No regeneration was started. Press Regenerate to scan again.", TD_INFORMATION_ICON,
        {{IDCANCEL, L"Close"}}, IDCANCEL);
  } else {
    ask(L"The recovery is not complete",
        widen(error_line(g.taskOut)) + L"\n\nThe warnings in the log name each video. Until then nothing can be made again.",
        TD_WARNING_ICON, {{IDCANCEL, L"Close"}}, IDCANCEL);
  }
}

// The log of a scan can be long and the browser opens on top of it, so this message also gets a dialog.
void show_unknown_names(int rc) {
  std::size_t at = g.taskOut.find(UNKNOWN_NAMES);
  if (at == std::string::npos) return;
  std::string text = g.taskOut.substr(at + std::strlen(UNKNOWN_NAMES));
  if (rc == 0) text = text.substr(0, text.find_first_of("\r\n"));
  ask(rc == 0 ? L"Some original names are unknown" : L"The original names are missing, so nothing was changed", widen(text), TD_WARNING_ICON,
      {{IDCANCEL, L"Close"}}, IDCANCEL);
}

void redo_video() {
  std::string lang = sub_source();
  std::wstring msg = L"Transcribe this whole video again?\n\n" + widen(fix_video()->name) + L"\n\nLanguage: " +
                     (lang.empty() ? L"detected again; a language pinned to this video is forgotten."
                                   : widen(lang) + L"; it is pinned, so later runs use it for this video.") +
                     L"\n\nIts subtitles are replaced, including fixed parts, and its translations are removed. Undo cannot bring them back. "
                     L"Other videos are not changed.";
  if (MessageBoxW(g.wnd, msg.c_str(), L"LocalReel", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
  start_job(redo_args());
  refresh();
}

void press_setup() {
  std::wstring msg = L"Auto Subtitles setup will download:\n\n" + widen(sub_setup_summary(g.sub, g.subModel)) + L"\n\nInto: " +
                     (g.root / WHISPER_DIR).wstring() +
                     L"\n\nOnly the official files are used, each checked by size and SHA-256. Continue?";
  if (MessageBoxW(g.wnd, msg.c_str(), L"LocalReel", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
  start_job(sub_args());
  refresh();
}

void press() {
  if (g.running >= 0 && !g.stopping) {
    g.stopping = true;
    if (g.running == SERVE) {
      g.status = L"Stopping server";
      serve_stop();
    } else {
      g.status = L"Stopping";
      TerminateJobObject(g.childJob, 1);
    }
  } else if (g.running < 0) {
    if (g.sel == COMPONENTS) start_latest_check();
    else if (g.sel == SCAN) start_job({"scan", "--disguise", disguise_list(checked_options())});
    else if (g.sel == SUB) start_job(sub_args());
    else if (g.sel == FIX) start_job(fix_args());
    else start_job({ACTIONS[g.sel].arg});
  }
  refresh();
}

void finish(int rc) {
  // Its dialogs would open on top of the question whether to close.
  if (g.asking) {
    g.doneHeld = true;
    g.heldCode = rc;
    return;
  }
  bool served = g.running == SERVE;
  Task task = g.task;
  g.task = TASK_NONE;
  bool stopped = g.stopping && !served;
  close_child(g.running == SCAN && rc == 0);
  g.running = -1;
  g.stopping = false;
  enable_checks(true);
  wsprintfW(g.failText, L"Failed (code %d)", rc);
  bool scanned = task == TASK_SCAN && rc == 1, refused = task == TASK_REGEN && rc == 3;
  g.status = stopped               ? L"Stopped"
             : refused             ? L"Not started"
             : rc != 0 && !scanned ? g.failText
             : served              ? L"Server stopped"
                                   : L"Done";
  if (stopped) std::printf("[INFO] Stopped by user.\n");
  if (g.closing) {
    DestroyWindow(g.wnd);
    return;
  }
  if (task != TASK_NONE) refresh();
  if (!served && task == TASK_NONE && !stopped) {
    refresh();
    show_unknown_names(rc);
  }
  if (task == TASK_SCAN && !stopped) scan_done(rc);
  if (task == TASK_REGEN) regen_done(rc, stopped);
  if (task == TASK_RECOVER) recover_done(rc, stopped);
  if (!served && (task != TASK_SCAN || stopped) && g.running < 0 && !only_lists_names(g.jobArgs)) start_sub_check();
  refresh();
}

void videos_loaded(std::unique_ptr<VideoLoad> d) {
  if (g.recheck) {
    g.recheck = g.loading = false;
    start_sub_check();
    refresh();
    return;
  }
  if (SendMessageW(g.video, CB_GETDROPPEDSTATE, 0, 0)) {
    g.heldLoad = std::move(d);
    return;
  }
  g.loading = false;
  if (!d->stopped) g.loadedAt = GetTickCount64();
  if (d->full) {
    g.subChecked = true;
    g.sub = std::move(d->sub);
    if (d->statusError.empty()) fill_models();
    else g.subProblem = d->statusError;
  }
  // A running job replaces subtitle files, so a video can be missing for a moment; finish() loads the list again.
  if (!d->stopped && (g.running < 0 || g.running == SERVE || g.videos.empty())) fill_videos(*d);
  load_cues();
  update_sub();
  refresh_parts();
  refresh();
}

void parts_loaded(std::unique_ptr<PartsLoad> d) {
  g.partsLoading = false;
  g.parts = std::move(d->parts);
  g.partsProblem = std::move(d->problem);
  refresh_parts();
  refresh();
}

void latest_loaded(std::unique_ptr<LatestLoad> d) {
  g.latestChecking = false;
  g.latestKnown = true;
  g.latest = std::move(d->latest);
  refresh();
}

void append_text(const std::wstring& w) {
  int len = GetWindowTextLengthW(g.edit);
  SendMessageW(g.edit, EM_SETSEL, WPARAM(len), LPARAM(len));
  SendMessageW(g.edit, EM_REPLACESEL, FALSE, LPARAM(w.c_str()));
}

// For text that no action of the user asked for: a reader who scrolled up or selected text keeps that place.
void append_in_place(const std::wstring& w) {
  DWORD from = 0, to = 0;
  SendMessageW(g.edit, EM_GETSEL, WPARAM(&from), LPARAM(&to));
  LRESULT first = SendMessageW(g.edit, EM_GETFIRSTVISIBLELINE, 0, 0);
  SCROLLINFO si{sizeof si, SIF_ALL};
  bool atEnd = !GetScrollInfo(g.edit, SB_VERT, &si) || si.nPos + int(si.nPage) > si.nMax;
  append_text(w);
  SendMessageW(g.edit, EM_SETSEL, from, LPARAM(to));
  if (!atEnd) SendMessageW(g.edit, EM_LINESCROLL, 0, first - SendMessageW(g.edit, EM_GETFIRSTVISIBLELINE, 0, 0));
}

void append_log() {
  std::wstring w;
  {
    std::lock_guard<std::mutex> lock(g.mu);
    w.swap(g.pending);
    g.posted = false;
  }
  append_text(w);
}

DWORD WINAPI update_check_job(LPVOID p) {
  bool manual = p != nullptr;
  try {
    g.updNextResult = update_check(manual ? 15 : 5, g.updNext, g.updNextDetail);
  } catch (const std::exception& e) {
    g.updNextResult = UpdateCheck::Failed;
    g.updNextDetail = e.what();
  }
  g.updNextSkipped.clear();
  if (g.updNextResult == UpdateCheck::Newer && !manual) {
    try {
      g.updNextSkipped = update_skipped(g.root);
    } catch (const std::exception& e) {
      warn(std::string("The skipped update version is unreadable: ") + e.what());
    }
  }
  PostMessageW(g.wnd, WM_APP_UPDCHECK, WPARAM(manual), 0);
  return 0;
}

void start_update_check(bool manual) {
  set_update(UPD_CHECKING);
  if (HANDLE t = CreateThread(nullptr, 0, update_check_job, reinterpret_cast<LPVOID>(INT_PTR(manual)), 0, nullptr)) {
    CloseHandle(t);
  } else {
    set_update(manual ? UPD_FAILED : UPD_IDLE);
    if (manual) {
      show_log();
      std::printf("[ERROR] Cannot start the update check (thread creation failed).\n");
    }
  }
  refresh();
}

void update_checked(bool manual) {
  UpdateCheck c = g.updNextResult;
  if (c == UpdateCheck::Newer) {
    g.upd = std::move(g.updNext);
    set_update(!manual && g.updNextSkipped == g.upd.version ? UPD_IDLE : UPD_AVAILABLE);
  } else if (!manual) {
    set_update(UPD_IDLE);
  } else if (c == UpdateCheck::Current) {
    set_update(UPD_CURRENT);
  } else {
    set_update(UPD_FAILED);
    show_log();
    std::printf("[ERROR] %s\n", update_problem(c, g.updNextDetail).c_str());
  }
  refresh();
}

DWORD WINAPI whisper_check_job(LPVOID p) {
  std::unique_ptr<WhisperLoad> d(static_cast<WhisperLoad*>(p));
  try {
    d->update = whisper_check(d->root, d->automatic);
  } catch (const std::exception& e) {
    d->update.result = WhisperCheck::Failed;
    d->update.detail = e.what();
  }
  if (PostMessageW(d->wnd, WM_APP_WHISPER, 0, LPARAM(d.get()))) d.release();
  return 0;
}

void start_whisper_check(bool automatic) {
  if (g.whisperChecking) {
    g.whisperAgain = true;
    return;
  }
  auto d = std::make_unique<WhisperLoad>();
  d->wnd = g.wnd;
  d->root = g.root;
  d->automatic = automatic;
  HANDLE t = CreateThread(nullptr, 0, whisper_check_job, d.get(), 0, nullptr);
  if (!t) {
    show_log();
    warn("The Whisper version was not checked (thread creation failed).");
    return;
  }
  d.release();
  CloseHandle(t);
  g.whisperChecking = true;
  refresh();
}

void set_whisper(WhisperUpdate u) {
  g.whisper = std::move(u);
  g.whisperLabel = g.whisper.result != WhisperCheck::Newer
                       ? std::wstring()
                       : L"Whisper " + widen(g.whisper.latest) + L" is available, you have " + widen(g.whisper.local.text);
}

void whisper_checked(std::unique_ptr<WhisperLoad> d) {
  g.whisperChecking = false;
  WhisperUpdate& u = d->update;
  if (!u.warning.empty()) {
    show_log();
    append_in_place(L"[WARN] " + widen(u.warning) + L"\r\n");
  }
  if (!d->automatic) {
    show_log();
    std::printf("%s", whisper_report(u).c_str());
  }
  bool hide = d->automatic && u.skipped == u.latest;
  bool settled = whisper_compared(u.result) || u.result == WhisperCheck::Missing;
  if (settled) set_whisper(hide ? WhisperUpdate{} : std::move(u));
  if (g.whisperAgain) {
    g.whisperAgain = false;
    start_whisper_check(false);
  }
  refresh();
}

int ask_version(const std::wstring& head, const std::wstring& body, const wchar_t* action) {
  return ask(head, body, TD_INFORMATION_ICON,
             {{ID_UPDATE_NOW, action}, {ID_UPDATE_LATER, L"Later"}, {ID_UPDATE_SKIP, L"Skip this version"}}, ID_UPDATE_NOW);
}

int ask_update() {
  return ask_version(L"LocalReel " + widen(g.upd.version) + L" is available",
                     L"You have version " + widen(LOCALREEL_VERSION) +
                         L". LocalReel downloads the new version, checks it and restarts by itself. Your videos, lists and "
                         L"subtitles are not changed.",
                     L"Update");
}

void show_whisper() {
  WhisperUpdate u = g.whisper;
  int choice = ask_version(L"whisper.cpp " + widen(u.latest) + L" is available",
                           L"The library that whisper-cli loaded reports version " + widen(u.local.text) + L". " + widen(u.files) + L"\n\n" +
                               widen(whisper_advice()) +
                               L"\n\nThe release page opens in the browser. When the release has no files, its text links to the build that has them.",
                           L"Open release page");
  if (choice == ID_UPDATE_NOW) os::open_target(WHISPER_RELEASES_URL);
  if (choice != ID_UPDATE_SKIP) return;
  try {
    whisper_skip(g.root, u.latest);
  } catch (const std::exception& e) {
    MessageBoxW(g.wnd, (L"Cannot save the skipped version: " + widen(e.what())).c_str(), L"LocalReel", MB_ICONERROR);
    return;
  }
  set_whisper({});
  refresh();
}

DWORD WINAPI update_job(LPVOID) {
  bool ok = false;
  try {
    ok = update_install(g.root, g.upd);
  } catch (const std::exception& e) {
    std::printf("[ERROR] %s\n", e.what());
  }
  PostMessageW(g.wnd, WM_APP_UPDDONE, WPARAM(ok), 0);
  return 0;
}

void start_update();
void activate(int h) {
  if (h >= HIT_PAGE && h < HIT_SHIFT) {
    os::open_target(PART_LIST[h - HIT_PAGE].page);
  } else if (h == HIT_SETUP) {
    press_setup();
  } else if (h == HIT_BUTTON) {
    press();
  } else if (h == HIT_UPDATE) {
    if (g.updState == UPD_AVAILABLE) {
      start_update();
    } else {
      start_update_check(true);
      start_whisper_check(false);
    }
  } else if (h == HIT_WHISPER) {
    show_whisper();
  } else if (h == HIT_WHISPER_BUTTON) {
    if (g.whisper.result == WhisperCheck::Newer) os::open_target(WHISPER_RELEASES_URL);
    else start_whisper_check(false);
  } else if (h == HIT_PREVIEW) {
    start_job({"scan", "--dry-run", "--disguise", disguise_list(checked_options())});
    refresh();
  } else if (h == HIT_ALL || h == HIT_DEFAULT) {
    set_options(h == HIT_ALL ? D_ALL : D_DEFAULT);
    refresh();
  } else if (h == HIT_PASTE) {
    paste_fix();
  } else if (h == HIT_REDO) {
    redo_video();
  } else if (h == HIT_REGEN) {
    start_scan("outdated");
    refresh();
  } else if (h >= HIT_SHIFT) {
    shift_start(SHIFTS[h - HIT_SHIFT].ms);
  } else if (h >= 0) {
    g.sel = h;
    refresh_parts();
    refresh_videos();
    refresh_cues();
    refresh();
  }
}

// True when the key is used up here. Every other key goes to the control that has the focus.
bool on_key(const MSG& m) {
  if (m.message == WM_LBUTTONDOWN) {
    g.key = -1;
    if (g.keys) show_focus(false);
  }
  if (m.message != WM_KEYDOWN || (m.hwnd != g.wnd && !IsChild(g.wnd, m.hwnd))) return false;
  if (m.wParam == VK_TAB && GetKeyState(VK_CONTROL) >= 0) {
    move_focus(GetKeyState(VK_SHIFT) < 0);
    return true;
  }
  if (m.wParam == VK_UP || m.wParam == VK_LEFT || m.wParam == VK_DOWN || m.wParam == VK_RIGHT)
    return choose_radio(m.hwnd, m.wParam == VK_UP || m.wParam == VK_LEFT);
  if (m.wParam == VK_RETURN && (check_index(m.hwnd) >= 0 || is_radio(m.hwnd))) {
    if (!(m.lParam & KEY_REPEATED)) SendMessageW(m.hwnd, BM_CLICK, 0, 0);
    return true;
  }
  return false;
}

void start_update() {
  if (g.running >= 0) {
    MessageBoxW(g.wnd, L"Finish or stop the current job first, then update.", L"LocalReel", MB_ICONINFORMATION);
    return;
  }
  int choice = ask_update();
  if (choice == ID_UPDATE_SKIP) {
    try {
      update_skip(g.root, g.upd.version);
    } catch (const std::exception& e) {
      MessageBoxW(g.wnd, (L"Cannot save the skipped version: " + widen(e.what())).c_str(), L"LocalReel", MB_ICONERROR);
      return;
    }
    set_update(UPD_IDLE);
    refresh();
    return;
  }
  if (choice != ID_UPDATE_NOW) return;
  g.exePath.assign(32768, L'\0');
  g.exePath.resize(GetModuleFileNameW(nullptr, g.exePath.data(), DWORD(g.exePath.size())));
  SetWindowTextW(g.edit, L"");
  show_log();
  set_update(UPD_INSTALLING);
  enable_checks(false);
  g.status = L"Updating";
  if (HANDLE t = CreateThread(nullptr, 0, update_job, nullptr, 0, nullptr)) {
    CloseHandle(t);
  } else {
    set_update(UPD_AVAILABLE);
    enable_checks(true);
    g.status = L"Could not start";
    std::printf("[ERROR] Cannot start the update (thread creation failed).\n");
  }
  refresh();
}

// The server cannot be running here: an update starts only while no job runs, and every action stays locked until now.
void update_done(bool ok) {
  if (!ok) {
    set_update(UPD_AVAILABLE);
    enable_checks(true);
    g.status = L"Update failed";
    std::printf("[ERROR] Update failed; see the messages above.\n");
    refresh();
    return;
  }
  STARTUPINFOW si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  std::wstring cmd = L"\"" + g.exePath + L"\"", dir = g.root.wstring();
  if (!g.exePath.empty() &&
      CreateProcessW(g.exePath.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi)) {
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
  } else {
    MessageBoxW(g.wnd, (L"LocalReel was updated to version " + widen(g.upd.version) + L" but could not restart. Open LocalReel again.").c_str(),
                L"LocalReel", MB_ICONWARNING);
  }
  DestroyWindow(g.wnd);
}

void on_close() {
  if (g.updState == UPD_INSTALLING) {
    MessageBoxW(g.wnd, L"LocalReel is updating. Wait until it finishes; it restarts by itself.", L"LocalReel", MB_ICONINFORMATION);
    return;
  }
  if (g.running < 0) {
    DestroyWindow(g.wnd);
  } else if (g.running == SERVE) {
    g.closing = true;
    if (!g.stopping) press();
  } else {
    g.asking = true;
    bool close = MessageBoxW(g.wnd,
                             L"A job is still running. Closing now stops it and every program it started; its next "
                             L"run cleans up or resumes what was left half-done.\n\nClose now?",
                             L"LocalReel", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
    g.asking = false;
    g.closing = close;
    if (g.doneHeld) {
      g.doneHeld = false;
      finish(g.heldCode);
    } else if (close && g.task != TASK_NONE) {
      // finish() closes the window once every program of the run has ended.
      if (!g.stopping) press();
    } else if (close) {
      TerminateJobObject(g.childJob, 1);
      DestroyWindow(g.wnd);
    }
  }
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE: {
      g.wnd = hwnd;
      g.dpi = GetDpiForWindow(hwnd);
      BOOL dark = TRUE;
      DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
      g.edit = CreateWindowExW(0, L"EDIT", nullptr, WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                               0, 0, 0, 0, hwnd, nullptr, nullptr, nullptr);
      SendMessageW(g.edit, EM_SETLIMITTEXT, 0, 0);
      SetWindowTheme(g.edit, L"DarkMode_Explorer", nullptr);
      for (int i = 0; i < N_OPTS; i++)
        g.checks[i] = CreateWindowExW(0, L"BUTTON", OPTS[i].label, WS_CHILD | BS_AUTOCHECKBOX, 0, 0, 0, 0, hwnd,
                                      reinterpret_cast<HMENU>(INT_PTR(ID_CHECK + i)), nullptr, nullptr);
      for (int i = 0; i < N_TARGETS; i++)
        g.radios[i] = CreateWindowExW(0, L"BUTTON", TARGETS[i].label, WS_CHILD | BS_AUTORADIOBUTTON | (i == 0 ? WS_GROUP : 0),
                                      0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(INT_PTR(ID_RADIO + i)), nullptr, nullptr);
      SendMessageW(g.radios[0], BM_SETCHECK, BST_CHECKED, 0);
      g.models.resize(sub_model_names().size() + 1);
      for (std::size_t i = 0; i < g.models.size(); i++)
        g.models[i] = CreateWindowExW(0, L"BUTTON", nullptr, WS_CHILD | BS_AUTORADIOBUTTON | (i == 0 ? WS_GROUP : 0), 0, 0, 0,
                                      0, hwnd, reinterpret_cast<HMENU>(INT_PTR(ID_MODEL + i)), nullptr, nullptr);
      g.source = CreateWindowExW(0, L"COMBOBOX", nullptr, WS_CHILD | WS_VSCROLL | CBS_DROPDOWNLIST, 0, 0, 0, 0, hwnd,
                                 reinterpret_cast<HMENU>(INT_PTR(ID_SOURCE)), nullptr, nullptr);
      SetWindowTheme(g.source, L"DarkMode_CFD", nullptr);
      for (const Language& s : SOURCES) SendMessageW(g.source, CB_ADDSTRING, 0, LPARAM(s.label));
      SendMessageW(g.source, CB_SETCURSEL, 0, 0);
      g.video = CreateWindowExW(0, L"COMBOBOX", nullptr, WS_CHILD | WS_VSCROLL | CBS_DROPDOWNLIST, 0, 0, 0, 0, hwnd,
                                reinterpret_cast<HMENU>(INT_PTR(ID_VIDEO)), nullptr, nullptr);
      SetWindowTheme(g.video, L"DarkMode_CFD", nullptr);
      for (HWND* e : {&g.fromEdit, &g.toEdit}) {
        *e = CreateWindowExW(0, L"EDIT", nullptr, WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 0, 0, 0, 0, hwnd, nullptr, nullptr, nullptr);
        SendMessageW(*e, EM_SETLIMITTEXT, 9, 0);
        SendMessageW(*e, EM_SETCUEBANNER, FALSE, LPARAM(L"MM:SS"));
      }
      g.tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT,
                              CW_USEDEFAULT, CW_USEDEFAULT, hwnd, nullptr, nullptr, nullptr);
      SetWindowTheme(g.tip, L"DarkMode_Explorer", nullptr);
      {
        TOOLINFOW t{};
        t.cbSize = sizeof t;
        t.uFlags = TTF_SUBCLASS;
        t.hwnd = hwnd;
        t.lpszText = g.tipText.data();
        SendMessageW(g.tip, TTM_ADDTOOLW, 0, LPARAM(&t));
      }
      set_options(saved_options());
      make_fonts();
      start_sub_check();
      if (update_cleanup(g.root)) show_log();
      start_update_check(false);
      start_whisper_check(true);
      return 0;
    }
    case WM_ACTIVATE:
      if (LOWORD(wp) != WA_INACTIVE) {
        refresh_videos();
        refresh_cues();
        // Windows gives the focus to the window itself.
        if (g.keys && g.lastFocus && !HIWORD(wp) && IsWindowEnabled(g.lastFocus) && IsWindowVisible(g.lastFocus)) {
          SetFocus(g.lastFocus);
          return 0;
        }
      } else {
        HWND f = GetFocus();
        g.lastFocus = f && IsChild(hwnd, f) ? f : nullptr;
      }
      break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
      if (g.keys) InvalidateRect(hwnd, nullptr, FALSE);
      break;
    case WM_SIZE:
      refresh();
      return 0;
    case WM_DPICHANGED: {
      g.dpi = HIWORD(wp);
      make_fonts();
      const RECT* r = reinterpret_cast<const RECT*>(lp);
      SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      refresh();
      return 0;
    }
    case WM_GETMINMAXINFO:
      reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {px(760), px(680)};
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(hwnd, &ps);
      RECT c;
      GetClientRect(hwnd, &c);
      HDC mem = CreateCompatibleDC(dc);
      HBITMAP bmp = CreateCompatibleBitmap(dc, c.right, c.bottom);
      HGDIOBJ old = SelectObject(mem, bmp);
      paint(mem, c);
      BitBlt(dc, 0, 0, c.right, c.bottom, mem, 0, 0, SRCCOPY);
      SelectObject(mem, old);
      DeleteObject(bmp);
      DeleteDC(mem);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_CTLCOLORLISTBOX:
      SetTextColor(reinterpret_cast<HDC>(wp), C_TEXT);
      SetBkColor(reinterpret_cast<HDC>(wp), C_ICONBOX);
      SetDCBrushColor(reinterpret_cast<HDC>(wp), C_ICONBOX);
      return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
      HWND h = reinterpret_cast<HWND>(lp);
      bool time = h == g.fromEdit || h == g.toEdit;
      if (h != g.edit && !time) break;
      SetTextColor(reinterpret_cast<HDC>(wp), !time ? C_LOG : msg == WM_CTLCOLOREDIT ? C_TEXT : C_DISABLED_TEXT);
      SetBkColor(reinterpret_cast<HDC>(wp), C_OUT);
      SetDCBrushColor(reinterpret_cast<HDC>(wp), C_OUT);
      return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    }
    case WM_NOTIFY: {
      const NMCUSTOMDRAW* cd = reinterpret_cast<const NMCUSTOMDRAW*>(lp);
      if (cd->hdr.code == NM_CUSTOMDRAW && (check_index(cd->hdr.hwndFrom) >= 0 || is_radio(cd->hdr.hwndFrom)))
        return draw_check(cd);
      break;
    }
    case WM_COMMAND:
      if (HIWORD(wp) == BN_CLICKED && check_index(reinterpret_cast<HWND>(lp)) >= 0) {
        update_scan_cmd();
        if (!g.keys) SetFocus(hwnd);
        refresh();
        return 0;
      }
      if (HIWORD(wp) == BN_CLICKED && is_radio(reinterpret_cast<HWND>(lp))) {
        int model = model_index(reinterpret_cast<HWND>(lp));
        if (model >= 0) g.subModel = g.modelNames[std::size_t(model)];
        update_sub();
        if (!g.keys) SetFocus(hwnd);
        refresh();
        return 0;
      }
      if ((reinterpret_cast<HWND>(lp) == g.fromEdit || reinterpret_cast<HWND>(lp) == g.toEdit) && HIWORD(wp) == EN_CHANGE) {
        g.pasteNote.clear();
        update_fix();
        refresh();
        return 0;
      }
      if (reinterpret_cast<HWND>(lp) == g.video && HIWORD(wp) == CBN_DROPDOWN) {
        refresh_videos();
        return 0;
      }
      if ((reinterpret_cast<HWND>(lp) == g.source || reinterpret_cast<HWND>(lp) == g.video) &&
          (HIWORD(wp) == CBN_SELCHANGE || HIWORD(wp) == CBN_CLOSEUP)) {
        bool closed = HIWORD(wp) == CBN_CLOSEUP;
        if (closed && !g.keys) SetFocus(hwnd);
        // Arrow keys in the open list also send CBN_SELCHANGE; the choice is final only once the list is closed.
        if ((closed || !SendMessageW(g.video, CB_GETDROPPEDSTATE, 0, 0)) && clear_stale_range()) load_cues();
        // Posted, because CBN_SELCHANGE can follow CBN_CLOSEUP and must still see the old list.
        if (closed && g.heldLoad && PostMessageW(hwnd, WM_APP_SUBCHECK, 0, LPARAM(g.heldLoad.get()))) g.heldLoad.release();
        update_sub();
        refresh();
        return 0;
      }
      break;
    case WM_MOUSEMOVE:
      if (!g.tracking) {
        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd, 0};
        g.tracking = TrackMouseEvent(&t) != FALSE;
      }
      set_hover(hit({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}));
      set_tip({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
      return 0;
    case WM_MOUSELEAVE:
      g.tracking = false;
      set_hover(-1);
      return 0;
    case WM_SETCURSOR:
      if (LOWORD(lp) == HTCLIENT &&
          (g.hover >= 0 || check_index(reinterpret_cast<HWND>(wp)) >= 0 || is_radio(reinterpret_cast<HWND>(wp)))) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
      }
      break;
    case WM_LBUTTONDOWN: {
      SetFocus(hwnd);
      activate(hit({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}));
      return 0;
    }
    case WM_KEYDOWN:
      if ((wp == VK_UP || wp == VK_DOWN) && g.running < 0 && g.updState != UPD_INSTALLING) {
        g.sel = (g.sel + (wp == VK_DOWN ? 1 : N_ACTIONS - 1)) % N_ACTIONS;
        g.key = -1;
        refresh_parts();
        refresh_videos();
        refresh_cues();
        refresh();
      } else if ((wp == VK_RETURN || wp == VK_SPACE) && !(lp & KEY_REPEATED)) {
        // On the list of actions Enter presses the main button.
        if (int h = g.key >= 0 ? g.key : can_hit(HIT_SETUP) ? HIT_SETUP : HIT_BUTTON; can_hit(h)) activate(h);
      }
      return 0;
    case WM_APP_LOG:
      append_log();
      return 0;
    case WM_APP_DONE:
      finish(int(wp));
      return 0;
    case WM_APP_UPDCHECK:
      update_checked(wp != 0);
      return 0;
    case WM_APP_UPDDONE:
      update_done(wp != 0);
      return 0;
    case WM_APP_WHISPER:
      whisper_checked(std::unique_ptr<WhisperLoad>(reinterpret_cast<WhisperLoad*>(lp)));
      return 0;
    case WM_APP_PARTS:
      parts_loaded(std::unique_ptr<PartsLoad>(reinterpret_cast<PartsLoad*>(lp)));
      return 0;
    case WM_APP_LATEST:
      latest_loaded(std::unique_ptr<LatestLoad>(reinterpret_cast<LatestLoad*>(lp)));
      return 0;
    case WM_APP_SUBCHECK:
      videos_loaded(std::unique_ptr<VideoLoad>(reinterpret_cast<VideoLoad*>(lp)));
      return 0;
    case WM_CLOSE:
      on_close();
      return 0;
    case WM_DESTROY:
      free_fonts();
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

std::size_t complete_utf8(const std::string& s) {
  std::size_t n = s.size();
  for (std::size_t back = 1; back <= 3 && back <= n; back++) {
    unsigned char c = static_cast<unsigned char>(s[n - back]);
    if ((c & 0xC0) == 0x80) continue;
    std::size_t need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    return need > back ? n - back : n;
  }
  return n;
}

DWORD WINAPI pump(LPVOID p) {
  HANDLE rd = p;
  std::string carry;
  char buf[4096];
  DWORD got;
  while (ReadFile(rd, buf, sizeof buf, &got, nullptr) && got > 0) {
    carry.append(buf, got);
    std::size_t cut = complete_utf8(carry);
    int n = MultiByteToWideChar(CP_UTF8, 0, carry.data(), int(cut), nullptr, 0);
    std::wstring w(std::size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, carry.data(), int(cut), w.data(), n);
    carry.erase(0, cut);
    std::wstring crlf;
    for (wchar_t c : w) {
      if (c == L'\n') crlf += L'\r';
      if (c != L'\r') crlf += c;
    }
    std::lock_guard<std::mutex> lock(g.mu);
    g.pending += crlf;
    if (!g.posted) g.posted = PostMessageW(g.wnd, WM_APP_LOG, 0, 0) != FALSE;
  }
  CloseHandle(rd);
  return 0;
}

HANDLE redirect_output() {
  HANDLE rd, wr;
  if (!CreatePipe(&rd, &wr, nullptr, 0)) return nullptr;
  int fd = _open_osfhandle(reinterpret_cast<intptr_t>(wr), 0);
  if (fd < 0 || _dup2(fd, _fileno(stdout)) != 0) {
    if (fd >= 0) _close(fd);
    else CloseHandle(wr);
    CloseHandle(rd);
    return nullptr;
  }
  _close(fd);
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  return rd;
}

}

int gui_main(const fs::path& root) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  HANDLE rd = redirect_output();
  if (!rd) {
    MessageBoxW(nullptr, L"Cannot set up the output log.", L"LocalReel", MB_ICONERROR);
    return 1;
  }
  DWORD pids[2];
  if (GetConsoleProcessList(pids, 2) == 1) FreeConsole();
  INITCOMMONCONTROLSEX icc{sizeof icc, ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&icc);
  g.root = root;
  g.dpi = GetDpiForSystem();

  HINSTANCE inst = GetModuleHandleW(nullptr);
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof wc;
  wc.lpfnWndProc = wnd_proc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
  wc.lpszClassName = L"LocalReelGui";
  if (!RegisterClassExW(&wc) ||
      !CreateWindowExW(0, wc.lpszClassName, L"LocalReel", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                       CW_USEDEFAULT, px(980), px(760), nullptr, nullptr, inst, nullptr)) {
    MessageBoxW(nullptr, L"Cannot create the window.", L"LocalReel", MB_ICONERROR);
    CloseHandle(rd);
    return 1;
  }
  HANDLE t = CreateThread(nullptr, 0, pump, rd, 0, nullptr);
  if (!t) {
    MessageBoxW(nullptr, L"Cannot create the log thread.", L"LocalReel", MB_ICONERROR);
    CloseHandle(rd);
    return 1;
  }
  CloseHandle(t);
  ShowWindow(g.wnd, SW_SHOWDEFAULT);
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    if (on_key(msg)) continue;
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return int(msg.wParam);
}

#ifndef UNICODE
#define UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <io.h>
#include <uxtheme.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>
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

constexpr COLORREF C_BG = RGB(9, 9, 11);
constexpr COLORREF C_PANEL = RGB(18, 18, 21);
constexpr COLORREF C_BORDER = RGB(40, 41, 46);
constexpr COLORREF C_SEL = RGB(43, 44, 50);
constexpr COLORREF C_HOVER = RGB(29, 30, 34);
constexpr COLORREF C_ICONBOX = RGB(36, 37, 42);
constexpr COLORREF C_TEXT = RGB(242, 242, 244);
constexpr COLORREF C_LOG = RGB(214, 214, 220);
constexpr COLORREF C_MUTED = RGB(150, 151, 158);
constexpr COLORREF C_ACCENT = RGB(168, 186, 255);
constexpr COLORREF C_ACCENT_HOT = RGB(192, 206, 255);
constexpr COLORREF C_ON_ACCENT = RGB(20, 22, 40);
constexpr COLORREF C_CMD = RGB(138, 170, 255);
constexpr COLORREF C_OUT = RGB(6, 6, 8);
constexpr COLORREF C_DISABLED = RGB(38, 39, 44);
constexpr COLORREF C_DISABLED_TEXT = RGB(120, 121, 128);
constexpr COLORREF C_RULE = RGB(58, 59, 64);

constexpr wchar_t ICON_SEARCH = 0xE721, ICON_WIFI = 0xE701, ICON_UNDO = 0xE7A7, ICON_PLAY = 0xE768, ICON_STOP = 0xE71A,
                  ICON_CC = 0xE7F0, ICON_DOWNLOAD = 0xE896, ICON_EDIT = 0xE70F;

struct Action {
  const char* arg;
  wchar_t icon;
  const wchar_t* title;
  const wchar_t* meta;
  const wchar_t* desc;
  const wchar_t* cmd;
};

constexpr int N_ACTIONS = 5;
constexpr int SCAN = 0;
constexpr int SERVE = 1;
constexpr int SUB = 3;
constexpr int FIX = 4;
constexpr int HIT_BUTTON = N_ACTIONS;
constexpr int HIT_ALL = N_ACTIONS + 1;
constexpr int HIT_DEFAULT = N_ACTIONS + 2;
constexpr int HIT_UPDATE = N_ACTIONS + 3;
constexpr int HIT_PASTE = N_ACTIONS + 4;
constexpr int HIT_REDO = N_ACTIONS + 5;
constexpr int HIT_WHISPER = N_ACTIONS + 6;
constexpr int HIT_WHISPER_BUTTON = N_ACTIONS + 7;
constexpr int HIT_REGEN = N_ACTIONS + 8;
constexpr int HIT_SHIFT = N_ACTIONS + 9;

struct Shift {
  long long ms;
  const wchar_t* label;
};
constexpr int N_SHIFTS = 2;
const Shift SHIFTS[N_SHIFTS] = {{2000, L"-2 s"}, {5000, L"-5 s"}};
constexpr const wchar_t* REDO_LABEL = L"Redo video";
constexpr const wchar_t* REGEN_LABEL = L"Regenerate...";
constexpr std::size_t PASTE_MAX_CHARS = 1024;
// Longer text on the Fix page ends in an ellipsis, so the log keeps its place at the minimum window size.
constexpr int FIX_DESC_LINES = 6;
constexpr int FIX_NOTE_LINES = 3;
// DrawText puts the ellipsis on the last of several lines only with DT_EDITCONTROL.
constexpr UINT FIX_WRAP = DT_WORDBREAK | DT_EDITCONTROL;

enum { UPD_IDLE, UPD_CHECKING, UPD_CURRENT, UPD_FAILED, UPD_AVAILABLE, UPD_INSTALLING };
constexpr int ID_UPDATE_NOW = 1000, ID_UPDATE_LATER = 1001, ID_UPDATE_SKIP = 1002;
constexpr int ID_GO = 1003, ID_OTHER_SCOPE = 1004;
const Action ACTIONS[N_ACTIONS] = {
    {"scan", ICON_SEARCH, L"Scan & Open Catalog", L"Renames files · Opens the browser",
     L"Disguises files per the checked options, builds preview sprites and the catalog, then opens the browser. "
     L"Files already disguised stay disguised until Restore.",
     nullptr},
    {"serve", ICON_WIFI, L"Run Local Phone Server", L"Runs until stopped · Port 8080",
     L"Serves the catalog to phones on the same network, with Range/206 for video seeking. The LAN URLs with the access token appear in the output.",
     L"localreel.exe serve --port 8080"},
    {"restore", ICON_UNDO, L"Restore Original Names", L"Renames files · No browser",
     L"Restores the original names of disguised files and folders. Clashing names are skipped; no file is overwritten.",
     L"localreel.exe restore"},
    {"sub", ICON_CC, L"Auto Subtitles", L"Optional · Needs Whisper and a capable PC",
     L"Transcribes every video with whisper-cli in the source language below, plus a translated track when a "
     L"target is picked. Existing subtitles are kept. Heavy GPU/CPU load; a large collection takes hours.",
     nullptr},
    {"fix", ICON_EDIT, L"Fix Subtitle Part", L"One video · Up to 30 seconds",
     L"Transcribes a short part of one video again and replaces only the subtitles in it. "
     L"Read the times from the player, for example 02:35 to 02:55.",
     nullptr},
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

// Owned by the loader thread until WM_APP_SUBCHECK hands it over, so a load that outlives the window never touches g.
struct VideoLoad {
  HWND wnd = nullptr;
  fs::path root;
  bool full = false;
  SubStatus sub;
  std::vector<SubVideoName> videos;
  std::string videoError;
};

// Owned by its thread until WM_APP_WHISPER hands it over, for the same reason.
struct WhisperLoad {
  HWND wnd = nullptr;
  fs::path root;
  bool automatic = false;
  WhisperUpdate update;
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
  RECT left{}, right{}, items[N_ACTIONS]{}, button{}, whisperButton{}, head_r{}, desc_r{}, cmd_r{}, model_r{}, source_r{}, opts_r{}, all_r{}, default_r{}, rule{}, out{};
  RECT video_r{}, part_r{}, until_r{}, hint_r{}, fromBox{}, toBox{}, upd_r{}, paste_r{}, start_r{}, shift_r[N_SHIFTS]{}, note_r{}, redo_r{}, whisper_r{};
  RECT regen_r{};
  std::wstring scanCmd, subCmd, subDesc, fixCmd, fixDesc;
  SubStatus sub;
  std::string subProblem, subModel, fixProblem, videoError, rangeVideo;
  std::vector<SubVideoName> videos;
  SubCues cues;
  std::wstring cueNote, pasteNote;
  bool cueAlert = false, pasteFailed = false;
  std::unique_ptr<VideoLoad> heldLoad;
  ULONGLONG loadedAt = 0;
  std::vector<std::string> modelNames;
  bool subChecked = false, modelsSet = false, loading = false, recheck = false;
  int sel = 0, hover = -1, running = -1;
  bool tracking = false, stopping = false, closing = false, hasLog = false;
  const wchar_t* status = L"Ready";
  wchar_t failText[32]{};
  std::vector<std::string> jobArgs;
  HANDLE child = nullptr, childJob = nullptr;
  Task task = TASK_NONE;
  std::string taskOut;
  std::vector<std::string> regenArgs;
  RegenScan scan;
  bool asking = false, doneHeld = false;
  int heldCode = 0;
  std::mutex mu;
  std::wstring pending;
  bool posted = false;
  int updState = UPD_IDLE;
  std::wstring updLabel, exePath;
  UpdateRelease upd, updNext;
  UpdateCheck updNextResult = UpdateCheck::Current;
  std::string updNextDetail, updNextSkipped;
  WhisperUpdate whisper;
  std::wstring whisperLabel;
  bool whisperChecking = false, whisperAgain = false;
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
  if (g.running < 0 && g.sel == SUB && sub_setup_state()) return {L"Setup", ICON_DOWNLOAD, true};
  if (g.running < 0 && g.sel == SUB && (!g.subChecked || !g.subProblem.empty()))
    return {g.subChecked ? L"Unavailable" : L"Checking", 0, false};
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

void set_update(int state) {
  g.updState = state;
  std::wstring ver = widen(LOCALREEL_VERSION), next = widen(g.upd.version);
  g.updLabel = state == UPD_CHECKING     ? std::wstring(L"Checking for updates...")
               : state == UPD_CURRENT    ? L"Version " + ver + L" is the newest · Check again"
               : state == UPD_FAILED     ? std::wstring(L"Update check failed · Try again")
               : state == UPD_AVAILABLE  ? L"Version " + next + L" is available · Update"
               : state == UPD_INSTALLING ? L"Updating to version " + next + L"..."
                                         : L"Version " + ver + L" · Check for updates";
}

// The version link also checks Whisper, so it is locked with the other Whisper controls.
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

void update_fix() {
  update_cue_note();
  g.fixProblem = g.subChecked ? fix_problem() : std::string();
  g.fixCmd = L"localreel.exe";
  for (const std::string& a : fix_args()) g.fixCmd += L" " + widen(a);
  g.fixDesc = std::wstring(ACTIONS[FIX].desc) + L"\n" +
              (!g.subChecked           ? std::wstring(L"Checking hardware and tools...")
               : !g.fixProblem.empty() ? widen(g.fixProblem)
                                       : L"Ready (" + sub_run_model(g.sub, g.subModel, {}).filename().wstring() + L").") +
              track_language() + scan_note();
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

void update_sub() {
  update_fix();
  if (!g.sub.models.empty()) g.subProblem = sub_problem(g.sub, g.subModel, sub_target());
  g.subCmd = L"localreel.exe";
  for (const std::string& a : sub_args()) g.subCmd += L" " + widen(a);
  g.subDesc = std::wstring(ACTIONS[SUB].desc) + L"\n";
  if (!g.subChecked) {
    g.subDesc += L"Checking hardware and tools...";
    return;
  }
  const SubStatus& s = g.sub;
  g.subDesc += L"This PC: " + std::to_wstring(s.hw.ramMB) + L" MB RAM, " + std::to_wstring(s.hw.threads) + L" threads, " +
               (s.gpu.empty() ? std::wstring(L"no NVIDIA GPU") : widen(s.gpu) + L" (" + std::to_wstring(s.vramMB) + L" MB)") + L". ";
  g.subDesc += !g.subProblem.empty() ? widen(g.subProblem)
                                     : L"Ready (" + sub_run_model(s, g.subModel, sub_target()).filename().wstring() + L").";
}

void fill_models() {
  std::string preset;
  bool known = false, keep = false;
  std::vector<std::wstring> labels;
  g.modelNames.clear();
  for (const SubModel& m : g.sub.models) {
    bool chosen = g.sub.model.filename() == m.file;
    if (m.supported) {
      labels.push_back(widen(m.name) + (m.installed ? L" · ready" : L" · not downloaded"));
      g.modelNames.push_back(m.name);
      if (chosen || (m.installed && !known)) preset = m.name;
    }
    known = known || chosen;
  }
  if (!g.modelNames.empty() && !g.sub.model.empty() && !known) {
    labels.push_back(g.sub.model.filename().wstring() + L" · ready");
    g.modelNames.push_back("");
  } else if (preset.empty()) {
    preset = sub_recommended_model(g.sub);
  }
  for (const std::string& n : g.modelNames) keep = keep || n == g.subModel;
  if (!g.modelsSet || !keep) g.subModel = preset;
  g.modelsSet = true;
  for (std::size_t i = 0; i < g.modelNames.size(); i++) {
    SetWindowTextW(g.models[i], labels[i].c_str());
    SendMessageW(g.models[i], BM_SETCHECK, g.modelNames[i] == g.subModel ? BST_CHECKED : BST_UNCHECKED, 0);
  }
}

DWORD WINAPI load_videos(LPVOID p) {
  std::unique_ptr<VideoLoad> d(static_cast<VideoLoad*>(p));
  if (d->full) d->sub = sub_status(d->root);
  try {
    d->videos = sub_fixable_videos(d->root);
  } catch (const std::exception& e) {
    d->videoError = e.what();
  }
  if (PostMessageW(d->wnd, WM_APP_SUBCHECK, 0, LPARAM(d.get()))) d.release();
  return 0;
}

bool start_load(bool full) {
  auto d = std::make_unique<VideoLoad>();
  d->wnd = g.wnd;
  d->root = g.root;
  d->full = full;
  HANDLE t = CreateThread(nullptr, 0, load_videos, d.get(), 0, nullptr);
  if (!t) return false;
  d.release();
  CloseHandle(t);
  g.loading = true;
  return true;
}

void start_sub_check() {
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

const wchar_t* action_desc(int i) {
  return i == SUB ? g.subDesc.c_str() : i == FIX ? g.fixDesc.c_str() : ACTIONS[i].desc;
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

void layout() {
  RECT c;
  GetClientRect(g.wnd, &c);
  HDC dc = GetDC(g.wnd);
  int m = px(8);
  SIZE us;
  SelectObject(dc, g.caption);
  GetTextExtentPoint32W(dc, g.updLabel.c_str(), int(g.updLabel.size()), &us);
  int uw = us.cx < c.right - px(220) ? us.cx : c.right - px(220);
  g.upd_r = {c.right - px(16) - uw, px(14), c.right - px(16), px(38)};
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
  SIZE ls;
  SelectObject(dc, g.bold);
  GetTextExtentPoint32W(dc, b.label, lstrlenW(b.label), &ls);
  int bw = ls.cx + px(32) + (b.icon ? px(24) : 0);
  g.button = {g.right.right - px(16) - bw, g.right.top + px(16), g.right.right - px(16), g.right.top + px(16) + px(34)};

  int headRight = g.button.left;
  if (g.sel == SUB) {
    const wchar_t* label = whisper_button_label();
    SelectObject(dc, g.caption);
    GetTextExtentPoint32W(dc, label, lstrlenW(label), &ls);
    g.whisperButton = {headRight - px(8) - ls.cx - px(20), g.button.top, headRight - px(8), g.button.bottom};
    headRight = g.whisperButton.left;
  }

  const Action& a = ACTIONS[g.sel];
  int x = g.right.left + px(16), w = headRight - px(16) - x;
  int top = g.right.top + px(16);
  g.head_r = {x, top, x + w, top + text_height(dc, g.head, a.title, w)};
  bool scan = g.sel == SCAN, sub = g.sel == SUB, fix = g.sel == FIX;
  // These two pages have the most controls; the log only fits at the minimum window size with less spacing.
  bool tight = sub || fix;
  int descY = g.head_r.bottom + px(4);
  if (tight) {
    w = g.button.right - x;
    if (descY < g.button.bottom + px(6)) descY = g.button.bottom + px(6);
  }
  int descH = fix ? fix_height(dc, action_desc(g.sel), w, FIX_DESC_LINES) : text_height(dc, g.caption, action_desc(g.sel), w);
  g.desc_r = {x, descY, x + w, descY + descH};
  const wchar_t* cmd = action_cmd(g.sel);
  g.cmd_r = {x, g.desc_r.bottom + px(2), x + w, g.desc_r.bottom + px(2) + text_height(dc, g.mono, cmd, w)};
  int bottom = g.cmd_r.bottom > g.button.bottom ? g.cmd_r.bottom : g.button.bottom;
  g.whisper_r = {};
  if (sub && !g.whisperLabel.empty()) {
    SIZE s;
    SelectObject(dc, g.caption);
    GetTextExtentPoint32W(dc, g.whisperLabel.c_str(), int(g.whisperLabel.size()), &s);
    g.whisper_r = {x, bottom + px(4), x + (s.cx < w ? s.cx : w), bottom + px(4) + s.cy};
    bottom = g.whisper_r.bottom;
  }
  if (scan) {
    int full = g.right.right - px(16) - x, ly = bottom + px(16);
    int lh = text_height(dc, g.caption, L"Options", full);
    SIZE s;
    SelectObject(dc, g.caption);
    GetTextExtentPoint32W(dc, L"Default", lstrlenW(L"Default"), &s);
    g.default_r = {x + full - s.cx, ly, x + full, ly + lh};
    GetTextExtentPoint32W(dc, L"Select all", lstrlenW(L"Select all"), &s);
    g.all_r = {g.default_r.left - px(16) - s.cx, ly, g.default_r.left - px(16), ly + lh};
    g.opts_r = {x, ly, g.all_r.left - px(8), ly + lh};
    int col = full / 2, row = px(28), gy = ly + lh + px(6);
    for (int i = 0; i < N_OPTS; i++) place(g.checks[i], x + (i % 2) * col, gy + (i / 2) * row, col - px(8), row);
    bottom = gy + (N_OPTS + 1) / 2 * row;
  }
  if (tight) {
    int gap = px(6), full = g.right.right - px(16) - x, ly = bottom + px(10);
    int lh = text_height(dc, g.caption, L"Translate to", full), row = px(22);
    int n = int(g.modelNames.size());
    if (n) {
      int widest = 0;
      SelectObject(dc, g.body);
      for (int i = 0; i < n; i++) {
        wchar_t label[128];
        SIZE s;
        GetTextExtentPoint32W(dc, label, GetWindowTextW(g.models[i], label, 128), &s);
        if (s.cx > widest) widest = s.cx;
      }
      int cols = full / (widest + px(36));
      cols = cols < 1 ? 1 : cols > n ? n : cols;
      g.model_r = {x, ly, x + full, ly + lh};
      int my = ly + lh + px(6);
      for (int i = 0; i < n; i++)
        place(g.models[i], x + i % cols * (full / cols), my + i / cols * row, full / cols - px(8), row);
      ly = my + (n + cols - 1) / cols * row + gap;
    }
    RECT combo;
    GetWindowRect(g.source, &combo);
    int ch = combo.bottom - combo.top;
    SIZE ss;
    SelectObject(dc, g.caption);
    GetTextExtentPoint32W(dc, L"Source language", lstrlenW(L"Source language"), &ss);
    int field = x + ss.cx + px(12);
    if (fix) {
      SIZE ts;
      GetTextExtentPoint32W(dc, L"Paste", 5, &ts);
      g.paste_r = {x + full - ts.cx, ly, x + full, ly + ch};
      g.video_r = {x, ly, x + ss.cx, ly + ch};
      place(g.video, field, ly, g.paste_r.left - px(12) - field, ch);
      ly += ch + gap;
      GetTextExtentPoint32W(dc, L"to", 2, &ts);
      int tw = px(74), eh = text_height(dc, g.body, L"0", tw);
      g.part_r = {x, ly, x + ss.cx, ly + ch};
      g.fromBox = {field, ly, field + tw, ly + ch};
      g.until_r = {g.fromBox.right + px(10), ly, g.fromBox.right + px(10) + ts.cx, ly + ch};
      g.toBox = {g.until_r.right + px(10), ly, g.until_r.right + px(10) + tw, ly + ch};
      GetTextExtentPoint32W(dc, L"Start", 5, &ts);
      g.start_r = {g.toBox.right + px(14), ly, g.toBox.right + px(14) + ts.cx, ly + ch};
      int sx = g.start_r.right + px(6);
      for (int i = 0; i < N_SHIFTS; i++) {
        GetTextExtentPoint32W(dc, SHIFTS[i].label, lstrlenW(SHIFTS[i].label), &ts);
        g.shift_r[i] = {sx, ly, sx + ts.cx, ly + ch};
        sx += ts.cx + px(10);
      }
      std::wstring hint = fix_hint();
      GetTextExtentPoint32W(dc, hint.c_str(), int(hint.size()), &ts);
      g.hint_r = {};
      if (sx + px(4) + ts.cx <= x + full) g.hint_r = {sx + px(4), ly, x + full, ly + ch};
      place(g.fromEdit, g.fromBox.left + px(6), ly + (ch - eh) / 2, tw - px(12), eh);
      place(g.toEdit, g.toBox.left + px(6), ly + (ch - eh) / 2, tw - px(12), eh);
      ly += ch + gap;
      std::wstring note = fix_note();
      if (!note.empty()) {
        g.note_r = {x, ly, x + full, ly + fix_height(dc, note.c_str(), full, FIX_NOTE_LINES)};
        ly = g.note_r.bottom + gap;
      }
    }
    g.source_r = {x, ly, x + ss.cx, ly + ch};
    place(g.source, field, ly, px(180), ch);
    GetTextExtentPoint32W(dc, REDO_LABEL, lstrlenW(REDO_LABEL), &ss);
    g.redo_r = {field + px(192), ly, field + px(192) + ss.cx, ly + ch};
    GetTextExtentPoint32W(dc, REGEN_LABEL, lstrlenW(REGEN_LABEL), &ss);
    g.regen_r = {field + px(192), ly, field + px(192) + ss.cx, ly + ch};
    ly += ch + gap;
    bottom = ly - gap;
    if (sub) {
      g.opts_r = {x, ly, x + full, ly + lh};
      int col = full / N_TARGETS, gy = ly + lh + px(6);
      for (int i = 0; i < N_TARGETS; i++) place(g.radios[i], x + i * col, gy, col - px(8), row);
      bottom = gy + row;
    }
  }
  for (HWND chk : g.checks) ShowWindow(chk, scan ? SW_SHOWNA : SW_HIDE);
  for (HWND r : g.radios) ShowWindow(r, sub ? SW_SHOWNA : SW_HIDE);
  ShowWindow(g.source, tight ? SW_SHOWNA : SW_HIDE);
  for (HWND h : {g.video, g.fromEdit, g.toEdit}) ShowWindow(h, fix ? SW_SHOWNA : SW_HIDE);
  for (std::size_t i = 0; i < g.models.size(); i++)
    ShowWindow(g.models[i], tight && i < g.modelNames.size() ? SW_SHOWNA : SW_HIDE);
  int ruleY = bottom + px(tight ? 20 : 28);
  g.rule = {x, ruleY, g.right.right - px(16), ruleY + 1};
  g.out = {x, ruleY + px(tight ? 16 : 22), g.right.right - px(16), g.right.bottom - px(16)};
  ReleaseDC(g.wnd, dc);

  int in = px(tight ? 8 : 12);
  place(g.edit, g.out.left + in, g.out.top + in, g.out.right - g.out.left - 2 * in, g.out.bottom - g.out.top - 2 * in);
}

void refresh() {
  layout();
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

void paint(HDC dc, const RECT& c) {
  fill(dc, c, C_BG);
  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, GetStockObject(DC_BRUSH));
  SelectObject(dc, GetStockObject(DC_PEN));

  text(dc, g.title, C_TEXT, L"LocalReel", -1, {px(16), px(10), c.right - px(16), px(42)}, DT_SINGLELINE);
  bool link = update_clickable();
  COLORREF uc = !link ? C_MUTED : g.hover == HIT_UPDATE ? C_ACCENT_HOT : g.updState == UPD_AVAILABLE ? C_ACCENT : C_MUTED;
  text(dc, g.caption, uc, g.updLabel.c_str(), -1, g.upd_r, DT_SINGLELINE | DT_RIGHT | DT_VCENTER | DT_END_ELLIPSIS);
  std::wstring sub = L"Collection folder: " + g.root.wstring();
  text(dc, g.caption, C_MUTED, sub.c_str(), -1, {px(16), px(44), c.right - px(16), px(64)}, DT_SINGLELINE | DT_END_ELLIPSIS);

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
    text(dc, g.caption, C_MUTED, ACTIONS[i].meta, -1, tr, DT_WORDBREAK);
  }

  round_box(dc, g.right, px(10), C_PANEL, C_BORDER);
  const Action& a = ACTIONS[g.sel];
  text(dc, g.head, C_TEXT, a.title, -1, g.head_r, DT_WORDBREAK);
  text(dc, g.caption, C_MUTED, action_desc(g.sel), -1, g.desc_r, g.sel == FIX ? FIX_WRAP | DT_END_ELLIPSIS : DT_WORDBREAK);
  text(dc, g.mono, C_CMD, action_cmd(g.sel), -1, g.cmd_r, DT_WORDBREAK);
  if (g.sel == SCAN) {
    bool idle = g.running < 0;
    text(dc, g.caption, C_MUTED, L"Disguise options (apply to new files)", -1, g.opts_r, DT_SINGLELINE | DT_END_ELLIPSIS);
    text(dc, g.caption, !idle ? C_DISABLED_TEXT : g.hover == HIT_ALL ? C_ACCENT_HOT : C_ACCENT, L"Select all", -1, g.all_r,
         DT_SINGLELINE);
    text(dc, g.caption, !idle ? C_DISABLED_TEXT : g.hover == HIT_DEFAULT ? C_ACCENT_HOT : C_ACCENT, L"Default", -1,
         g.default_r, DT_SINGLELINE);
  }
  if (g.sel == SUB || g.sel == FIX) {
    if (!g.modelNames.empty()) {
      std::wstring head = L"Whisper model (recommended for this PC: " + widen(sub_recommended_model(g.sub)) + L")";
      text(dc, g.caption, C_MUTED, head.c_str(), -1, g.model_r, DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    text(dc, g.caption, C_MUTED, L"Source language", -1, g.source_r, DT_SINGLELINE | DT_VCENTER);
  }
  if (g.sel == SUB) {
    bool ready = whisper_ready();
    round_box(dc, g.whisperButton, px(8), !ready ? C_DISABLED : g.hover == HIT_WHISPER_BUTTON ? C_SEL : C_ICONBOX, C_RULE);
    text(dc, g.caption, ready ? C_TEXT : C_DISABLED_TEXT, whisper_button_label(), -1, g.whisperButton, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    text(dc, g.caption, !whisper_clickable() ? C_DISABLED_TEXT : g.hover == HIT_WHISPER ? C_ACCENT_HOT : C_ACCENT, g.whisperLabel.c_str(), -1,
         g.whisper_r, DT_SINGLELINE | DT_END_ELLIPSIS);
    text(dc, g.caption, !can_regen() ? C_DISABLED_TEXT : g.hover == HIT_REGEN ? C_ACCENT_HOT : C_ACCENT, REGEN_LABEL, -1, g.regen_r,
         DT_SINGLELINE | DT_VCENTER);
    text(dc, g.caption, C_MUTED,
         sub_translate_note(g.subModel).empty() ? L"Translate to (a second pass per video)" : L"Translate to (English needs the model small or medium)",
         -1, g.opts_r, DT_SINGLELINE | DT_END_ELLIPSIS);
  }
  if (g.sel == FIX) {
    COLORREF pasteInk = !can_paste() ? C_DISABLED_TEXT : g.hover == HIT_PASTE ? C_ACCENT_HOT : C_ACCENT;
    text(dc, g.caption, pasteInk, L"Paste", -1, g.paste_r, DT_SINGLELINE | DT_VCENTER);
    text(dc, g.caption, !can_redo() ? C_DISABLED_TEXT : g.hover == HIT_REDO ? C_ACCENT_HOT : C_ACCENT, REDO_LABEL, -1, g.redo_r,
         DT_SINGLELINE | DT_VCENTER);
    text(dc, g.caption, C_MUTED, L"Start", -1, g.start_r, DT_SINGLELINE | DT_VCENTER);
    bool shift = can_shift();
    for (int i = 0; i < N_SHIFTS; i++)
      text(dc, g.caption, !shift ? C_DISABLED_TEXT : g.hover == HIT_SHIFT + i ? C_ACCENT_HOT : C_ACCENT, SHIFTS[i].label, -1, g.shift_r[i],
           DT_SINGLELINE | DT_VCENTER);
    text(dc, g.caption, C_MUTED, L"Video", -1, g.video_r, DT_SINGLELINE | DT_VCENTER);
    text(dc, g.caption, C_MUTED, L"Part", -1, g.part_r, DT_SINGLELINE | DT_VCENTER);
    text(dc, g.caption, C_MUTED, L"to", -1, g.until_r, DT_SINGLELINE | DT_VCENTER);
    text(dc, g.caption, C_MUTED, fix_hint().c_str(), -1, g.hint_r, DT_SINGLELINE | DT_VCENTER);
    std::wstring note = fix_note();
    if (!note.empty())
      text(dc, g.caption, g.cueAlert || !g.pasteNote.empty() ? C_TEXT : C_MUTED, note.c_str(), -1, g.note_r, FIX_WRAP | DT_END_ELLIPSIS);
    round_box(dc, g.fromBox, px(6), C_OUT, C_BORDER);
    round_box(dc, g.toBox, px(6), C_OUT, C_BORDER);
  }

  Button b = button_state();
  COLORREF face = !b.enabled ? C_DISABLED : g.hover == HIT_BUTTON ? C_ACCENT_HOT : C_ACCENT;
  COLORREF ink = b.enabled ? C_ON_ACCENT : C_DISABLED_TEXT;
  round_box(dc, g.button, px(8), face, face);
  SIZE ls;
  SelectObject(dc, g.bold);
  GetTextExtentPoint32W(dc, b.label, lstrlenW(b.label), &ls);
  int iw = b.icon ? px(24) : 0;
  int x = (g.button.left + g.button.right - iw - ls.cx) / 2;
  if (b.icon) text(dc, g.icon, ink, &b.icon, 1, {x, g.button.top, x + px(16), g.button.bottom}, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
  text(dc, g.bold, ink, b.label, -1, {x + iw, g.button.top, g.button.right, g.button.bottom}, DT_SINGLELINE | DT_VCENTER);

  SIZE ss;
  SelectObject(dc, g.bold);
  GetTextExtentPoint32W(dc, g.status, lstrlenW(g.status), &ss);
  RECT st{g.rule.right - ss.cx, g.rule.top - px(12), g.rule.right, g.rule.top + px(12)};
  fill(dc, {g.rule.left, g.rule.top, st.left - px(16), g.rule.bottom}, C_RULE);
  text(dc, g.bold, C_TEXT, g.status, -1, st, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);

  round_box(dc, g.out, px(10), C_OUT, C_BORDER);
  if (!g.hasLog)
    text(dc, g.body, C_MUTED, L"Pick an action and press Run; output appears here as it runs.", -1, g.out,
         DT_SINGLELINE | DT_CENTER | DT_VCENTER);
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
  return CDRF_SKIPDEFAULT;
}

int hit(POINT p) {
  if (PtInRect(&g.button, p)) return button_state().enabled ? HIT_BUTTON : -1;
  if (update_clickable() && PtInRect(&g.upd_r, p)) return HIT_UPDATE;
  if (g.sel == SUB && whisper_ready() && PtInRect(&g.whisperButton, p)) return HIT_WHISPER_BUTTON;
  if (g.sel == SUB && whisper_clickable() && PtInRect(&g.whisper_r, p)) return HIT_WHISPER;
  if (g.running >= 0 || g.updState == UPD_INSTALLING) return -1;
  if (g.sel == SCAN && PtInRect(&g.all_r, p)) return HIT_ALL;
  if (g.sel == SCAN && PtInRect(&g.default_r, p)) return HIT_DEFAULT;
  if (g.sel == SUB && can_regen() && PtInRect(&g.regen_r, p)) return HIT_REGEN;
  if (g.sel == FIX && can_paste() && PtInRect(&g.paste_r, p)) return HIT_PASTE;
  if (g.sel == FIX && can_redo() && PtInRect(&g.redo_r, p)) return HIT_REDO;
  if (g.sel == FIX && can_shift())
    for (int i = 0; i < N_SHIFTS; i++)
      if (PtInRect(&g.shift_r[i], p)) return HIT_SHIFT + i;
  for (int i = 0; i < N_ACTIONS; i++)
    if (PtInRect(&g.items[i], p)) return i;
  return -1;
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
      empty_job();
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
  if (g.task != TASK_NONE) {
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
  g.taskOut.clear();
  g.scan = {};
  bool started = false;
  if (g.sel != SERVE) {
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
           widen(error_line(out)) + L"\n\nThe regeneration was cancelled before it changed any file. Press Regenerate... to scan again.",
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
    ask(L"The interrupted changes are settled", L"No regeneration was started. Press Regenerate... to scan again.", TD_INFORMATION_ICON,
        {{IDCANCEL, L"Close"}}, IDCANCEL);
  } else {
    ask(L"The recovery is not complete",
        widen(error_line(g.taskOut)) + L"\n\nThe warnings in the log name each video. Until then nothing can be made again.",
        TD_WARNING_ICON, {{IDCANCEL, L"Close"}}, IDCANCEL);
  }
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
    if (g.sel == SUB && sub_setup_state()) {
      std::wstring msg = L"Auto Subtitles setup will download:\n\n" + widen(sub_setup_summary(g.sub, g.subModel)) + L"\n\nInto: " +
                         (g.root / WHISPER_DIR).wstring() +
                         L"\n\nOnly the official files are used, each checked by size and SHA-256. Continue?";
      if (MessageBoxW(g.wnd, msg.c_str(), L"LocalReel", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    }
    if (g.sel == SCAN) start_job({"scan", "--disguise", disguise_list(checked_options())});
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
  if (task == TASK_SCAN && !stopped) scan_done(rc);
  if (task == TASK_REGEN) regen_done(rc, stopped);
  if (task == TASK_RECOVER) recover_done(rc, stopped);
  if (!served && (task != TASK_SCAN || stopped) && g.running < 0) start_sub_check();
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
  g.loadedAt = GetTickCount64();
  if (d->full) {
    g.subChecked = true;
    g.sub = std::move(d->sub);
    fill_models();
  }
  // A running job replaces subtitle files, so a video can be missing for a moment; finish() loads the list again.
  if (g.running < 0 || g.running == SERVE || g.videos.empty()) fill_videos(*d);
  load_cues();
  update_sub();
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
  g.updNextResult = update_check(manual ? 15 : 5, g.updNext, g.updNextDetail);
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
                       : L"Whisper " + widen(g.whisper.latest) + L" is available, loaded library is " + widen(g.whisper.local.text) + L" · Details";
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
  bool ok = update_install(g.root, g.upd);
  PostMessageW(g.wnd, WM_APP_UPDDONE, WPARAM(ok), 0);
  return 0;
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
      }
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
        SetFocus(hwnd);
        refresh();
        return 0;
      }
      if (HIWORD(wp) == BN_CLICKED && is_radio(reinterpret_cast<HWND>(lp))) {
        int model = model_index(reinterpret_cast<HWND>(lp));
        if (model >= 0) g.subModel = g.modelNames[std::size_t(model)];
        update_sub();
        SetFocus(hwnd);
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
        if (closed) SetFocus(hwnd);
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
      int h = hit({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
      if (h == HIT_BUTTON) {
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
        refresh_videos();
        refresh_cues();
        refresh();
      }
      return 0;
    }
    case WM_KEYDOWN:
      if ((wp == VK_UP || wp == VK_DOWN) && g.running < 0 && g.updState != UPD_INSTALLING) {
        g.sel = (g.sel + (wp == VK_DOWN ? 1 : N_ACTIONS - 1)) % N_ACTIONS;
        refresh_videos();
        refresh_cues();
        refresh();
      } else if ((wp == VK_RETURN || wp == VK_SPACE) && button_state().enabled) {
        press();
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
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return int(msg.wParam);
}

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

#include <cstdio>
#include <exception>
#include <mutex>

#include "core.hpp"

namespace {

constexpr UINT WM_APP_LOG = WM_APP + 1;
constexpr UINT WM_APP_DONE = WM_APP + 2;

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

// Same glyph codes in Segoe Fluent Icons (Windows 11) and Segoe MDL2 Assets (Windows 10).
constexpr wchar_t ICON_SEARCH = 0xE721, ICON_WIFI = 0xE701, ICON_UNDO = 0xE7A7, ICON_PLAY = 0xE768, ICON_STOP = 0xE71A;

struct Action {
  const char* arg;
  wchar_t icon;
  const wchar_t* title;
  const wchar_t* meta;
  const wchar_t* desc;
  const wchar_t* cmd;
};

constexpr int N_ACTIONS = 3;
constexpr int SCAN = 0;
constexpr int SERVE = 1;
constexpr int HIT_BUTTON = N_ACTIONS;
constexpr int HIT_ALL = N_ACTIONS + 1;
constexpr int HIT_DEFAULT = N_ACTIONS + 2;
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
};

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

struct {
  HWND wnd = nullptr, edit = nullptr, checks[N_OPTS]{};
  fs::path root;
  UINT dpi = 96;
  HFONT title = nullptr, body = nullptr, bold = nullptr, caption = nullptr, head = nullptr, mono = nullptr, icon = nullptr;
  RECT left{}, right{}, items[N_ACTIONS]{}, button{}, head_r{}, desc_r{}, cmd_r{}, opts_r{}, all_r{}, default_r{}, rule{}, out{};
  std::wstring scanCmd;
  int sel = 0, hover = -1, running = -1;
  bool tracking = false, stopping = false, closing = false, hasLog = false;
  const wchar_t* status = L"Ready";
  wchar_t failText[32]{};
  std::vector<std::string> jobArgs;
  std::mutex mu;
  std::wstring pending;
  bool posted = false;
} g;

int px(int v) {
  return MulDiv(v, int(g.dpi), 96);
}

HFONT make_font(int size, int weight, const wchar_t* face) {
  return CreateFontW(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                     CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

// GDI silently substitutes a missing font; the mapped face name shows which one is in use.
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
  SendMessageW(g.edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(px(4), px(4)));
}

Button button_state() {
  if (g.running < 0) return {L"Run", ICON_PLAY, true};
  if (g.running != SERVE) return {L"Running", 0, false};
  if (g.stopping) return {L"Stopping", 0, false};
  return {L"Stop Server", ICON_STOP, true};
}

int check_index(HWND h) {
  for (int i = 0; i < N_OPTS; i++)
    if (g.checks[i] == h) return i;
  return -1;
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
  return i == SCAN ? g.scanCmd.c_str() : ACTIONS[i].cmd;
}

int text_height(HDC dc, HFONT f, const wchar_t* s, int width) {
  RECT r{0, 0, width, 0};
  SelectObject(dc, f);
  DrawTextW(dc, s, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
  return r.bottom;
}

void layout() {
  RECT c;
  GetClientRect(g.wnd, &c);
  HDC dc = GetDC(g.wnd);
  int m = px(8);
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

  const Action& a = ACTIONS[g.sel];
  int x = g.right.left + px(16), w = g.button.left - px(16) - x;
  int top = g.right.top + px(16);
  g.head_r = {x, top, x + w, top + text_height(dc, g.head, a.title, w)};
  g.desc_r = {x, g.head_r.bottom + px(4), x + w, g.head_r.bottom + px(4) + text_height(dc, g.caption, a.desc, w)};
  const wchar_t* cmd = action_cmd(g.sel);
  g.cmd_r = {x, g.desc_r.bottom + px(2), x + w, g.desc_r.bottom + px(2) + text_height(dc, g.mono, cmd, w)};
  int bottom = g.cmd_r.bottom > g.button.bottom ? g.cmd_r.bottom : g.button.bottom;
  bool scan = g.sel == SCAN;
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
    for (int i = 0; i < N_OPTS; i++) MoveWindow(g.checks[i], x + (i % 2) * col, gy + (i / 2) * row, col - px(8), row, TRUE);
    bottom = gy + (N_OPTS + 1) / 2 * row;
  }
  for (HWND chk : g.checks) ShowWindow(chk, scan ? SW_SHOWNA : SW_HIDE);
  int ruleY = bottom + px(28);
  g.rule = {x, ruleY, g.right.right - px(16), ruleY + 1};
  g.out = {x, ruleY + px(22), g.right.right - px(16), g.right.bottom - px(16)};
  ReleaseDC(g.wnd, dc);

  int in = px(12);
  MoveWindow(g.edit, g.out.left + in, g.out.top + in, g.out.right - g.out.left - 2 * in, g.out.bottom - g.out.top - 2 * in, TRUE);
}

void refresh() {
  layout();
  InvalidateRect(g.wnd, nullptr, FALSE);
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
  text(dc, g.caption, C_MUTED, a.desc, -1, g.desc_r, DT_WORDBREAK);
  text(dc, g.mono, C_CMD, action_cmd(g.sel), -1, g.cmd_r, DT_WORDBREAK);
  if (g.sel == SCAN) {
    bool idle = g.running < 0;
    text(dc, g.caption, C_MUTED, L"Disguise options (apply to new files)", -1, g.opts_r, DT_SINGLELINE | DT_END_ELLIPSIS);
    text(dc, g.caption, !idle ? C_DISABLED_TEXT : g.hover == HIT_ALL ? C_ACCENT_HOT : C_ACCENT, L"Select all", -1, g.all_r,
         DT_SINGLELINE);
    text(dc, g.caption, !idle ? C_DISABLED_TEXT : g.hover == HIT_DEFAULT ? C_ACCENT_HOT : C_ACCENT, L"Default", -1,
         g.default_r, DT_SINGLELINE);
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

// NM_CUSTOMDRAW: themed checkboxes ignore the WM_CTLCOLOR* text color and stay black on the dark panel.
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
  int s = px(16), cy = (cd->rc.top + cd->rc.bottom) / 2;
  RECT box{cd->rc.left, cy - s / 2, cd->rc.left + s, cy + s / 2};
  if (on) {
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
  wchar_t label[64];
  GetWindowTextW(h, label, 64);
  text(dc, g.body, enabled ? C_TEXT : C_DISABLED_TEXT, label, -1, {box.right + px(8), cd->rc.top, cd->rc.right, cd->rc.bottom},
       DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
  return CDRF_SKIPDEFAULT;
}

int hit(POINT p) {
  if (PtInRect(&g.button, p)) return button_state().enabled ? HIT_BUTTON : -1;
  if (g.running >= 0) return -1;
  if (g.sel == SCAN && PtInRect(&g.all_r, p)) return HIT_ALL;
  if (g.sel == SCAN && PtInRect(&g.default_r, p)) return HIT_DEFAULT;
  for (int i = 0; i < N_ACTIONS; i++)
    if (PtInRect(&g.items[i], p)) return i;
  return -1;
}

void set_hover(int h) {
  if (h == g.hover) return;
  g.hover = h;
  InvalidateRect(g.wnd, nullptr, FALSE);
}

// g.jobArgs is not modified while g.running >= 0, so this thread can read it safely.
DWORD WINAPI job(LPVOID) {
  int rc = run_command(g.root, g.jobArgs);
  PostMessageW(g.wnd, WM_APP_DONE, WPARAM(rc), 0);
  return 0;
}

void enable_checks(bool on) {
  for (HWND c : g.checks) EnableWindow(c, on);
}

void press() {
  if (g.running == SERVE && !g.stopping) {
    g.stopping = true;
    g.status = L"Stopping server";
    serve_stop();
  } else if (g.running < 0) {
    SetWindowTextW(g.edit, L"");
    g.hasLog = true;
    ShowWindow(g.edit, SW_SHOW);
    if (g.sel == SCAN) g.jobArgs = {"scan", "--disguise", disguise_list(checked_options())};
    else g.jobArgs = {ACTIONS[g.sel].arg};
    HANDLE t = CreateThread(nullptr, 0, job, nullptr, 0, nullptr);
    if (t) {
      CloseHandle(t);
      enable_checks(false);
      g.running = g.sel;
      g.status = g.sel == SERVE ? L"Server running" : L"Running";
    } else {
      g.status = L"Thread creation failed";
    }
  }
  refresh();
}

void finish(int rc) {
  bool served = g.running == SERVE;
  g.running = -1;
  g.stopping = false;
  enable_checks(true);
  wsprintfW(g.failText, L"Failed (code %d)", rc);
  g.status = rc != 0 ? g.failText : served ? L"Server stopped" : L"Done";
  if (g.closing) {
    DestroyWindow(g.wnd);
    return;
  }
  refresh();
}

void append_log() {
  std::wstring w;
  {
    std::lock_guard<std::mutex> lock(g.mu);
    w.swap(g.pending);
    g.posted = false;
  }
  int len = GetWindowTextLengthW(g.edit);
  SendMessageW(g.edit, EM_SETSEL, WPARAM(len), LPARAM(len));
  SendMessageW(g.edit, EM_REPLACESEL, FALSE, LPARAM(w.c_str()));
}

void on_close() {
  if (g.running < 0) {
    DestroyWindow(g.wnd);
  } else if (g.running == SERVE) {
    g.closing = true;
    if (!g.stopping) press();
  } else if (MessageBoxW(g.wnd,
                         L"A job is still running. Closing now stops it midway; leftover .part files are "
                         L"removed on the next scan.\n\nClose now?",
                         L"LocalReel", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
    DestroyWindow(g.wnd);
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
      set_options(saved_options());
      make_fonts();
      return 0;
    }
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
      reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {px(760), px(540)};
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
    case WM_CTLCOLORSTATIC:
      if (reinterpret_cast<HWND>(lp) != g.edit) break;
      SetTextColor(reinterpret_cast<HDC>(wp), C_LOG);
      SetBkColor(reinterpret_cast<HDC>(wp), C_OUT);
      SetDCBrushColor(reinterpret_cast<HDC>(wp), C_OUT);
      return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    case WM_NOTIFY: {
      const NMCUSTOMDRAW* cd = reinterpret_cast<const NMCUSTOMDRAW*>(lp);
      if (cd->hdr.code == NM_CUSTOMDRAW && check_index(cd->hdr.hwndFrom) >= 0) return draw_check(cd);
      break;
    }
    case WM_COMMAND:
      if (HIWORD(wp) == BN_CLICKED && check_index(reinterpret_cast<HWND>(lp)) >= 0) {
        update_scan_cmd();
        SetFocus(hwnd);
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
      if (LOWORD(lp) == HTCLIENT && (g.hover >= 0 || check_index(reinterpret_cast<HWND>(wp)) >= 0)) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
      }
      break;
    case WM_LBUTTONDOWN: {
      SetFocus(hwnd);
      int h = hit({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
      if (h == HIT_BUTTON) {
        press();
      } else if (h == HIT_ALL || h == HIT_DEFAULT) {
        set_options(h == HIT_ALL ? D_ALL : D_DEFAULT);
        refresh();
      } else if (h >= 0) {
        g.sel = h;
        refresh();
      }
      return 0;
    }
    case WM_KEYDOWN:
      if ((wp == VK_UP || wp == VK_DOWN) && g.running < 0) {
        g.sel = (g.sel + (wp == VK_DOWN ? 1 : N_ACTIONS - 1)) % N_ACTIONS;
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

// The pipe is read in chunks: a UTF-8 sequence cut at the end is kept for the next read.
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

// Core-module printf reaches the output box through a pipe; without _IONBF the CRT holds it until 4 KB fill.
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
  // Must run before FreeConsole: once the console is released, printf to the _dup2 descriptor fails (-1) in UCRT.
  HANDLE rd = redirect_output();
  if (!rd) {
    MessageBoxW(nullptr, L"Cannot set up the output log.", L"LocalReel", MB_ICONERROR);
    return 1;
  }
  // A console created just for this process (launched from Explorer) is released; a cmd console is left alone.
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

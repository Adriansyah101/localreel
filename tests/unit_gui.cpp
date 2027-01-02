// The window itself is never made here; these are the decisions behind it.
#include "unit.hpp"

#include <thread>

// Stand in for the checks that start programs and use the network.
static std::string g_checkFails;
static SubStatus unit_sub_status(const fs::path&) {
  if (!g_checkFails.empty()) throw std::runtime_error(g_checkFails);
  return {};
}
static UpdateCheck unit_update_check(int, UpdateRelease&, std::string&) {
  if (!g_checkFails.empty()) throw std::runtime_error(g_checkFails);
  return UpdateCheck::Current;
}
#define sub_status unit_sub_status
#define update_check unit_update_check
#include "../src/gui_win.cpp"

static UnitTest cutUtf8("window: a character that is cut at the end of a piece of the log waits for the rest", [](const fs::path&) {
  expect_same(complete_utf8("ab"), 2u, "plain text is complete");
  expect_same(complete_utf8("ab\xE6\x98"), 2u, "two of three bytes wait");
  expect_same(complete_utf8("ab\xE6\x98\xA0"), 5u, "three of three bytes do not");
});

static UnitTest jobKinds("window: which commands rename files, and which only list names", [](const fs::path&) {
  expect(renames_files({"scan", "--disguise", "webm"}) && renames_files({"restore"}), "scan and restore rename");
  expect(!renames_files({"scan", "--dry-run", "--disguise", "webm"}) && !renames_files({"sub", "--recover"}), "Preview and sub do not");
  expect(only_lists_names({"scan", "--dry-run", "--disguise", "webm"}), "no check of the hardware after Preview");
  expect(!only_lists_names({"scan", "--disguise", "webm"}) && !only_lists_names({"sub", "--regenerate", "all", "--dry-run"}), "a check after all others");
});

// What the loader hands over. Without a window its message goes to the queue of this thread.
static std::unique_ptr<VideoLoad> take_load() {
  MSG m;
  while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
    if (m.message == WM_APP_SUBCHECK) return std::unique_ptr<VideoLoad>(reinterpret_cast<VideoLoad*>(m.lParam));
  return nullptr;
}

static UnitTest walkStops("window: a folder can be renamed as soon as the list of videos is stopped", [](const fs::path& dir) {
  for (int d = 0; d < 20; d++) {
    fs::create_directories(dir / "Deep" / std::to_string(d));
    for (int f = 0; f < 60; f++) write_atomic(dir / "Deep" / std::to_string(d) / (std::to_string(f) + ".webm"), "x");
  }
  fs::path names[2] = {dir / "Deep", dir / "Renamed"};
  int refused = 0, caught = 0;
  for (int i = 0; i < 60; i++) {
    bool stop = i >= 20;
    g.walk = std::make_shared<FolderWalk>();
    std::thread t([&, walk = g.walk] {
      auto d = std::make_unique<VideoLoad>();
      d->root = dir;
      d->walk = walk;
      load_videos(d.release());
      if (auto done = take_load(); done && done->stopped) caught++;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(3 + i % 7));
    if (stop) stop_walk();
    std::error_code ec;
    fs::rename(names[0], names[1], ec);
    if (!ec) std::swap(names[0], names[1]);
    else if (stop) refused = -1000;
    else refused++;
    t.join();
  }
  expect(refused > 0, "without stopping some renames are refused, so this test shows something, or a stopped walk still held a folder");
  expect(caught > 0, "the walk was really stopped in the middle");
});

static UnitTest checksFail("window: a failed check is told and does not end the program", [](const fs::path& dir) {
  write_atomic(dir / "film.webm", "x");
  fs::create_directories(dir / THUMB_DIR);
  write_atomic(dir / THUMB_DIR / (sha256_hex16("film.webm") + ".orig.vtt"), "WEBVTT\n");
  for (const char* problem : {"", "no access"}) {
    g_checkFails = problem;
    auto d = std::make_unique<VideoLoad>();
    d->root = dir;
    d->full = true;
    d->walk = std::make_shared<FolderWalk>();
    load_videos(d.release());
    std::unique_ptr<VideoLoad> done = take_load();
    expect(done && done->videos.size() == 1, "the list of videos");
    expect(g_checkFails.empty() ? done->statusError.empty() : done->statusError.find("could not be checked: no access") != std::string::npos, "the reason");
    update_check_job(nullptr);
    expect(g.updNextResult == (g_checkFails.empty() ? UpdateCheck::Current : UpdateCheck::Failed), "the result of the update check");
  }
  expect_same(g.updNextDetail, "no access", "its reason");
  g.subProblem = "the reason";
  expect_same(fix_problem(), "the reason", "what the page Fix Subtitle Part shows");
});

// The stops of the Tab key that are not controls of Windows; those do not exist here.
static std::vector<int> own_stops() {
  std::vector<int> out;
  for (const TabStop& s : tab_stops())
    if (s.hit >= 0) out.push_back(s.hit);
  return out;
}

static UnitTest tabOrder("window: the Tab key reaches everything that the mouse can press", [](const fs::path&) {
  for (int sel = 0; sel < N_ACTIONS; sel++)
    for (int running : {-1, sel}) {
      g.sel = sel;
      g.running = running;
      g.subChecked = true;
      g.whisperLabel = L"Whisper";
      std::vector<int> own = own_stops();
      expect(std::set<int>(own.begin(), own.end()).size() == own.size(), "no stop twice");
      for (int h = N_ACTIONS; h < HIT_SHIFT + N_SHIFTS; h++) {
        bool there = std::find(own.begin(), own.end(), h) != own.end();
        expect(there || !can_hit(h), "a stop for number " + std::to_string(h) + " on page " + std::to_string(sel));
      }
      expect(tab_stops()[0].hit == -1 && !tab_stops()[0].control, "the list of actions comes first");
      expect(can_hit(0) == (running < 0), "the list of actions is locked while something runs");
      expect(!can_hit(HIT_PREVIEW) || (sel == SCAN && running < 0), "Preview only on its page, and not while something runs");
    }
  g.sel = SCAN;
  g.running = -1;
  expect(own_stops() == std::vector<int>{HIT_PREVIEW, HIT_BUTTON, HIT_ALL, HIT_DEFAULT, HIT_UPDATE}, "the order on the page Scan");
  g.sel = FIX;
  std::vector<int> fix = own_stops();
  expect(fix.size() == std::size_t(4 + N_SHIFTS) && fix[1] == HIT_PASTE && fix[2] == HIT_SHIFT && fix[2 + N_SHIFTS] == HIT_REDO, "the order on the page Fix");
  g.sel = 0;
  g.whisperLabel.clear();
  g.subChecked = false;
});

static UnitTest tabNext("window: Tab goes round and passes over what cannot be used", [](const fs::path&) {
  std::vector<bool> on{true, false, true, false, true};
  auto next = [&](std::size_t now, bool back) { return next_stop(on.size(), now, back, [&](std::size_t i) { return bool(on[i]); }); };
  expect(next(0, false) == 2 && next(2, false) == 4 && next(4, false) == 0, "forward");
  expect(next(0, true) == 4 && next(4, true) == 2 && next(2, true) == 0, "backward");
  expect(next(1, false) == 2 && next(1, true) == 0, "from a stop that was switched off meanwhile");
  on = {false, true, false};
  expect(next_stop(3, 1, false, [&](std::size_t i) { return bool(on[i]); }) == 1, "the only one stays");
});

static UnitTest setupCard("window: the card of Auto Subtitles names what is missing, and Run waits until it is there", [](const fs::path&) {
  g.sel = SUB;
  g.subChecked = true;
  g.sub = {};
  g.sub.hw = {16000, 16};
  g.sub.cpuOk = true;
  g.sub.models = {{"small", "ggml-small.bin", true, true, false, 487601967}};
  g.subModel = "small";
  auto look = [] {
    g.subProblem = sub_problem(g.sub, g.subModel, {});
    g.card = sub_card();
  };
  look();
  expect(g.card.title == L"Whisper is not installed" && g.card.detail.find(L"465.0 MB") != std::wstring::npos, "the size of the download");
  expect(can_hit(HIT_SETUP) && !can_hit(HIT_BUTTON), "Setup instead of Run");
  expect(off_reason(HIT_BUTTON).find(L"Press Setup") != std::wstring::npos && off_reason(HIT_SETUP).empty(), "the reason why Run is off");
  expect(model_label(g.sub.models[0], true) == L"small \u00B7 465 MB download" && model_label(g.sub.models[0], false) == L"small \u00B7 465 MB", "the size in the label");
  g.sub.whisper = "whisper-cli.exe";
  look();
  expect(g.card.title == L"The model small is not downloaded" && can_hit(HIT_SETUP), "only the model");
  g.sub.models[0].installed = true;
  look();
  expect(g.card.title == L"FFmpeg is missing" && !can_hit(HIT_SETUP) && !can_hit(HIT_BUTTON), "Setup does not bring FFmpeg");
  g.sub.ffmpeg = "ffmpeg.exe";
  look();
  expect(g.card.title == L"Whisper is ready" && can_hit(HIT_BUTTON) && off_reason(HIT_BUTTON).empty(), "ready");
  g.running = SUB;
  expect(!off_reason(HIT_REGEN).empty() && off_reason(HIT_BUTTON).empty(), "Stop works, the rest says why not");
  g.running = -1;
  g.sub = {};
  g.subModel.clear();
  g.subProblem.clear();
  g.subChecked = false;
  g.sel = SCAN;
});

static UnitTest fixCard("window: every button that is off on Fix Subtitle Part says why", [](const fs::path&) {
  g.sel = FIX;
  g.subChecked = true;
  g.sub = {};
  g.sub.hw = {16000, 16};
  g.sub.cpuOk = true;
  g.sub.models = {{"small", "ggml-small.bin", true, true, true, 487601967}};
  g.sub.ffmpeg = "ffmpeg.exe";
  g.subModel = "small";
  auto look = [] {
    g.fixProblem = fix_problem();
    return fix_card().title;
  };
  expect(look() == L"Whisper is not ready", "without whisper-cli");
  g.sub.whisper = "whisper-cli.exe";
  expect(look() == L"No video has subtitles yet", "without subtitles");
  g.videos = {{"0123456789abcdef", "film.webm"}};
  // Without a window the list answers 0, so its first video counts as chosen here.
  expect(look() == L"Choose the part", "without times");
  for (int h : {HIT_BUTTON, HIT_SHIFT, HIT_SHIFT + 1}) expect(!can_hit(h) && !off_reason(h).empty(), "the reason of number " + std::to_string(h));
  expect(can_hit(HIT_PASTE) && can_hit(HIT_REDO), "Paste and Redo video need no times");
  g.videos.clear();
  g.sub = {};
  g.subModel.clear();
  g.fixProblem.clear();
  g.subChecked = false;
  g.sel = SCAN;
});

static UnitTest versions("components: only real version numbers are compared", [](const fs::path&) {
  expect_same(version_number("9.1-essentials_build-www.gyan.dev"), "9.1", "FFmpeg of gyan.dev");
  expect_same(version_number("n7.1.2-5-g12"), "7.1.2", "FFmpeg of BtbN");
  for (const char* s : {"", "b5907", "2026-01-02-git-12ab", "N-118-gabc", "9", ".9.1", "9..1", "9.1x"}) expect_same(version_number(s), "", s);
  expect(compare_versions("9.1", "9.1.0") == 0 && compare_versions("1.9.6", "1.10.0") == -1 && compare_versions("0.40.26", "0.9.0") == 1, "the order");
  expect(!compare_versions("", "1.0") && !compare_versions("9.1-x", "9.1") && !compare_versions("1.99999999999", "1.0"), "no guess");
  LatestVersions l;
  l.version[PART_WHISPER] = "1.10.0";
  l.problem[PART_OLLAMA] = "no connection to GitHub";
  PartStatus have{PartStatus::Found, "1.9.6", ""};
  expect_same(part_latest_text(PART_WHISPER, have, l), "1.10.0, newer than yours and not tested with LocalReel", "newer");
  expect_same(part_latest_text(PART_OLLAMA, have, l), "not known (no connection to GitHub)", "offline is never up to date");
  expect(part_latest_text(PART_MODEL, have, l).starts_with("not checked"), "models have no version");
});

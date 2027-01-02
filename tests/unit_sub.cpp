#include "unit.hpp"

#include "../src/subtitle.cpp"

static UnitTest readVtt("subtitles: a track is read and written without a change", [](const fs::path&) {
  Vtt v;
  expect(parse_vtt("WEBVTT\n\n00:00:01.000 --> 00:00:02.000\nA &lt;b&gt;\n\n00:00:03.000 --> 00:00:04.000\nC\n", v), "a track");
  expect_same(v.cues.size(), 2u, "its lines");
  Vtt again;
  expect(parse_vtt(vtt_text(v), again), "the written track");
  expect(again.cues.size() == 2 && again.cues[0].text == v.cues[0].text && again.cues[1].timing == v.cues[1].timing, "the same lines");
});

static UnitTest addVersion("subtitles: the Whisper version goes into a track that was saved during the batch, as if it was written at the end",
                           [](const fs::path& dir) {
  SubStatus s;
  SubOptions o;
  Run r{s, o, dir, dir};
  Job j;
  j.hash = "0123456789abcdef";
  Vtt v;
  v.lang = "de";
  v.cues = {{"00:00:01.000 --> 00:00:02.000", "A"}};
  fs::path p = dir / (j.hash + ".orig.vtt");
  std::string plain = vtt_text(v);
  v.whisper = "1.7.6";
  std::string full = vtt_text(v);

  write_atomic(p, plain);
  j.orig.savedSha = sha256_hex(plain);
  add_version(r, j, j.orig, "orig");
  expect_same(read_bytes(p), plain, "no version when it is not proven");
  j.orig.vtt.whisper = v.whisper;
  add_version(r, j, j.orig, "orig");
  expect_same(read_bytes(p), full, "the track with its version");
  expect_same(j.sourceSha, sha256_hex(full), "the source of a translation");
  write_atomic(p, plain + "typed by hand\n");
  add_version(r, j, j.orig, "orig");
  expect_same(read_bytes(p), plain + "typed by hand\n", "a track that changed since then");
});

static UnitTest sameOrder("subtitles: a batch log proves that no file was dropped", [](const fs::path&) {
  Decode a, b, c;
  a.base = "sub-1";
  b.base = "sub-2";
  c.base = "sub-3";
  std::vector<Decode*> batch{&a, &b, &c};
  std::string log = "main: processing 'sub-1.wav' (1 samples)\ntext\nmain: processing 'sub-2.wav' (1 samples)\n";
  expect(same_order(log, batch, 2), "the first two");
  expect(!same_order(log, batch, 3), "the third is not there yet");
  expect(!same_order("main: processing 'sub-2.wav'\nmain: processing 'sub-3.wav'\n", batch, 1), "the first was dropped");
});

static Cue timed(const char* timing, const char* text, long long firstWord = -1, long long lastWord = -1) {
  Cue c{timing, text};
  c.speechMs = firstWord;
  c.speechEndMs = lastWord;
  return c;
}

static std::string kept(std::vector<Cue> cues) {
  Vtt v;
  v.cues = std::move(cues);
  drop_bad_cues(v);
  std::string text;
  for (const Cue& c : v.cues) text += c.text + "|";
  return text;
}

static UnitTest stretchedPair("subtitles: one word said twice over a long time is removed, real repeated sounds stay", [](const fs::path&) {
  const char* half = "00:01:00.000 --> 00:01:29.980";
  expect_same(kept({timed(half, "Kanan-Kiri", 60000, 78000)}), "", "two other words were removed before too");
  expect_same(kept({timed(half, "Pelan-Pelan", 60000, 75000)}), "", "one word twice, 15 s apart");
  expect_same(kept({timed(half, "Pelan-Pelan", 60000, 74990)}), "Pelan-Pelan|", "less than 15 s apart");
  expect_same(kept({timed(half, "Yes, yes!", 60000, 60400)}), "Yes, yes!|", "said at once, then quiet");
  expect_same(kept({timed(half, "Pelan-Pelan")}), "Pelan-Pelan|", "no word times");
  expect_same(kept({timed(half, "Ah, ah, ah!", 60000, 80000)}), "Ah, ah, ah!|", "a longer row of one sound");
  expect_same(kept({timed("00:01:00.000 --> 00:01:19.990", "Pelan-Pelan", 60000, 78000)}), "Pelan-Pelan|", "shown for less than 20 s");
});

static UnitTest wordTimes("subtitles: the last word time comes from the last spoken token", [](const fs::path&) {
  Vtt v;
  v.cues = {timed("00:00:01.000 --> 00:00:09.000", "a b")};
  read_speech_starts(R"({"transcription":[{"offsets":{"from":1000},"tokens":[{"text":"[_BEG_]","t_dtw":-1},{"text":" a","t_dtw":120},)"
                     R"({"text":" b","t_dtw":700},{"text":"[_TT_9]","t_dtw":900}]}]})", v);
  expect_same(v.cues[0].speechMs, 1200, "the first word");
  expect_same(v.cues[0].speechEndMs, 7000, "the last word");
});

static UnitTest latePhrase("subtitles: a short phrase said at the end of a long silence stays when the talk goes on", [](const fs::path&) {
  const char *slot = "00:01:00.000 --> 00:01:28.000", *touching = "00:01:28.000 --> 00:01:40.000";
  Cue question = timed(slot, "Is that good?", 86000, 87500), answer = timed("00:01:29.000 --> 00:01:31.000", "Yes, it is.", 89000, 90000);
  expect_same(kept({question, answer}), "Is that good?|Yes, it is.|", "an answer follows");
  expect_same(kept({timed(slot, "Is that good?", 83000, 87500), answer}), "Is that good?|Yes, it is.|", "5 s before the end");
  expect_same(kept({timed(slot, "Is that good?", 82990, 87500), answer}), "Yes, it is.|", "said earlier");
  expect_same(kept({timed(slot, "Is that good?"), answer}), "Yes, it is.|", "no word times");
  expect_same(kept({question, timed("00:01:29.000 --> 00:01:31.000", "Yes, it is.")}), "Yes, it is.|", "no word times in the next line");
  expect_same(kept({question, timed(touching, "Yes, it is.", 89500, 91000)}), "Is that good?|Yes, it is.|", "the next word 2 s later");
  expect_same(kept({question, timed(touching, "Yes, it is.", 89510, 91000)}), "Yes, it is.|", "the lines touch, the words do not");
  expect_same(kept({question}), "", "nothing follows");
  expect_same(kept({timed(slot, "Good morning.", 86000, 87500), timed(touching, "Good morning.", 88500, 89500)}), "Good morning.|",
              "a copy of the next line");
  expect_same(kept({question, timed("00:01:29.000 --> 00:01:31.000", "[Music]", 89000, 89000)}), "", "only a sound tag follows");
  expect_same(kept({question, timed("00:01:28.000 --> 00:01:57.980", "Thank you.", 88500, 89000)}), "", "another stretched phrase");
  expect_same(kept({timed("00:01:00.000 --> 00:01:29.980", "Is that good?", 86000, 87500), answer}), "Yes, it is.|", "the whole window of 30 s");
});

static UnitTest noGuess("subtitles: without speech in the samples no language is chosen", [](const fs::path&) {
  LangSample quiet{0, 0, 0, {}}, spoken{0, 1, 60000, {}}, unclear{0, 2, 120000, {}};
  quiet.d.detected = "cy";
  quiet.confidence = 0.9;
  quiet.speechMs = LANG_MIN_SPEECH_MS - 1;
  spoken.d.detected = unclear.d.detected = "en";
  spoken.confidence = 0.9;
  spoken.speechMs = unclear.speechMs = 5000;
  Decode none, all, found, mixed;
  decide_language(none, {});
  decide_language(all, {&quiet});
  for (const Decode* d : {&none, &all}) expect(d->noSpeech && d->detected.empty() && !d->error.empty(), "no speech");
  decide_language(found, {&quiet, &spoken});
  expect(found.detected == "en" && !found.noSpeech && found.error.empty(), "one sample with speech is enough");
  decide_language(mixed, {&quiet, &unclear});
  expect(mixed.detected.empty() && !mixed.noSpeech && !mixed.error.empty(), "speech in an unclear language is not called no speech");
});

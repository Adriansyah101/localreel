LOCALREEL - README
(Bahasa Indonesia: lihat bagian PETUNJUK di bawah.)

FOLDER CONTENTS
  localreel.exe         Program for Windows 10 (version 1803 or later) and Windows 11
  localreel.html        Catalog page template (required, do not rename)
  video_list.xlsx       Sample title catalog (optional)
  LICENSE               MIT license
  README.txt            This file
  SHA256SUMS.txt        Checksums of these files, used by the update check

SETUP
  1. Copy localreel.exe and localreel.html into the main folder of the video
     collection, next to the video subfolders.
  2. Optional:
     - video_list.xlsx    Title catalog. The bundled file holds only two sample rows
                          (Sample Video 01 and 02); replace them with your own data.
                          The sheet that was active when the file was last saved is read.
                          Row 1 holds the column names, data starts at row 2:
                          A = No          Sequence number.
                          B = Folder      Subfolder holding the video (original name, not the
                                          disguised name).
                          C = Judul       Title, required. Rows without it are skipped, and so
                                          are rows whose title is only digits while Judul Asli
                                          and Artis are empty.
                          D = Judul Asli  Original title; when filled, shown as the title.
                          E = Artis       Artist name.
                          A row matches a video when the file name without extension equals
                          Judul or Judul Asli; upper and lower case, spaces and punctuation
                          are ignored. The subfolder named in column Folder is searched
                          first, then the other folders, where a file name that contains a
                          Judul Asli of 6 or more letters and digits also matches.
                          Example: Collection 1\sample_clip_01.webm matches row 1.
                          The older name daftar_video.xlsx is still read when
                          video_list.xlsx is absent.
                          Without this file the catalog is built from file names.
     - Artist-main\       Artist photos (.webp .jpg .jpeg .png .avif .gif).
     - FFmpeg             For video previews. Put ffmpeg.exe and ffprobe.exe next to
                          localreel.exe, or install from Command Prompt:
                          winget install Gyan.FFmpeg
                          Without FFmpeg the catalog is still built and the page makes one
                          still image per video in the browser, through the phone server
                          or after Pick Folder.

USE ON WINDOWS
  Double-click localreel.exe, pick an action in the left panel, then press Run.
  While a job runs the button shows Stop: it ends the job and every program it started
  (FFmpeg, whisper-cli, curl). Closing the window during a job does the same after a
  confirmation.
  - Scan & Open Catalog        Disguises files per the checked options (see DISGUISE
                               OPTIONS), builds previews and the catalog, then opens the
                               browser. "Select all" checks every option, "Default" goes
                               back to .webm and Artist-main. "Preview" only lists the new
                               names and changes nothing (see SCAN below).
  - Run Local Phone Server     Opens the catalog from a phone on the same Wi-Fi. The phone
                               address appears in the output box. Press Stop Server to end.
                               On first use Windows asks for admin rights to add a firewall
                               rule; the Wi-Fi network must use the Private profile.
                               See PHONE SERVER below.
  - Restore Original Names     Restores the original names of all disguised files and folders.
  - Auto Subtitles             Optional. Writes subtitles for every video (see AUTO SUBTITLES).
                               Pick one of the Whisper models this PC can run. The box at
                               the top shows whether Whisper is ready. When whisper-cli or
                               that model is missing, its Setup button downloads them
                               after a confirmation, and Run is off until then. On a PC
                               that fails the check the box shows the reason.
  - Fix Subtitle Part          Transcribes up to 30 seconds of one video again (see FIXING
                               ONE PART). Pick the video, type the start and end as the
                               player shows them (02:35 and 02:55), press Fix This Part.
  - Components                 Shows the installed versions of whisper.cpp, its models, the
                               CUDA libraries, FFmpeg and Ollama (see COMPONENTS).
  Keyboard: Tab and Shift+Tab move through the controls and a frame shows the current one.
  Enter or Space uses it; on the list of actions they press Run. The arrow keys choose an
  action, a model or the language to translate to.
  From Command Prompt:
    localreel.exe scan
    localreel.exe scan --disguise webm,mp4,folders,artist
    localreel.exe scan --dry-run
    localreel.exe scan --jobs 1
    localreel.exe serve --port 8080
    localreel.exe restore
    localreel.exe sub --check
    localreel.exe sub --setup
    localreel.exe sub --translate en
  If "Windows protected your PC" appears, choose "More info" and then "Run anyway".

SCAN
  DRY RUN: scan --dry-run [--disguise LIST], or "Preview" to the left of Run, lists every file
  and folder that a scan would rename (old name -> new name) and the totals. It writes
  nothing and opens no browser.
  PREVIEWS: scan makes the previews of two videos at the same time; --jobs 1 makes them one
  by one. The progress is saved after every 5 previews, so a stopped scan goes on from about
  there. When FFmpeg made no preview of a video in 3 scans, later scans skip that video until
  the video or FFmpeg changes, and show how many were skipped.
  LOCKED PAGE: scan and restore first check that localreel-active.html can be replaced. When
  another program keeps it locked, or it is read-only, they stop before any file gets another
  name.
  FIRST SCAN: it saves the original names with the disguised files (see IMPORTANT), also for
  files that an older version disguised. This happens once. In a test with 3,000 files the
  whole first scan took about 5 seconds on an SSD and 102 seconds on a hard disk. From 250
  files and folders on, lines with [PROGRESS] show how far it is.

COMPONENTS
  localreel components [--latest]
  Shows what LocalReel uses on this PC, with the installed version and the release page:
  whisper.cpp, the Whisper models, the CUDA libraries, FFmpeg with ffprobe, and Ollama
  (optional). "Check latest versions", or --latest, asks GitHub for the newest release of
  whisper.cpp, FFmpeg and Ollama, only when you press it. Nothing is installed from here.
  Setup always uses the pinned whisper.cpp b5907 and checks each download by SHA-256; a
  newer version is not tested with LocalReel. Without internet the page says so and
  everything else keeps working.

AUTO SUBTITLES (OPTIONAL)
  localreel sub [--model MODEL] [--lang auto|CODE] [--translate CODE]
                [--ollama-model NAME] [--force] [--auto-fallback] [--outdated]
                [--profile NAME]
  localreel sub --fix ID --from MM:SS --to MM:SS [--model MODEL] [--lang auto|CODE]
                               Transcribes up to 30 seconds of one video again.
  localreel sub --undo ID      Puts back the subtitles from before the last --fix.
  localreel sub --redo ID --lang auto|CODE [--model MODEL] [--translate CODE]
                [--ollama-model NAME] [--auto-fallback]
                               Transcribes one whole video again and pins its language.
  localreel sub --languages    Lists ID, subtitle language, pinned language,
                               translations and Whisper version status per video.
  localreel sub --export srt|ass [--force]
                               Writes every subtitle track to subtitles-export\.
  localreel sub --save-profile NAME OPTIONS
                               Saves options under a name for --profile NAME.
  localreel sub --profiles     Lists the profiles; --delete-profile NAME deletes one.
  localreel sub --refilter [--dry-run]
                               Removes saved cues without a letter or digit.
  localreel sub --regenerate outdated|all [--model MODEL] [--lang auto|CODE]
                 [--dry-run | --yes [--expect SHA-256]]
                               Backs up subtitles of an older Whisper version and makes
                               them again. --dry-run only lists them.
  localreel sub --recover      Finishes or undoes interrupted changes of subtitles.
  localreel sub --restore-regen ID
                               Puts back all subtitle files from the newest backup.
  localreel sub --check        Shows RAM, CPU threads, NVIDIA GPU, tools and the verdict.
  localreel sub --check-updates
                               Compares the installed Whisper with the newest release.
  localreel sub --setup [--model MODEL] [--yes]
                               Downloads whisper-cli and a Whisper model into whisper\.
  Hardware check: 8 GB RAM, and an NVIDIA GPU with 3500 MB VRAM or more and a CUDA build
  of whisper-cli (GPU mode) or 8 CPU threads (CPU-only mode). With a CPU build of
  whisper-cli the CPU-only limits apply, also on a PC with an NVIDIA GPU. Other PCs get
  "Hardware does not meet minimum requirements for auto-subtitles" and nothing is started
  or downloaded. Whisper and Ollama are not bundled.
  When nvidia-smi cannot be run, ends with an error, does not answer within 10 seconds or
  reports no valid VRAM size, sub prints the reason and does not use the GPU. When it is not
  on PATH, which is normal without an NVIDIA GPU, sub gives no warning and uses no GPU;
  sub --check then shows "not detected (nvidia-smi not found on PATH)".
  PCs with several NVIDIA GPUs have not been tested. sub reads only the GPU with the most
  total VRAM and does not tell whisper-cli which one to use. whisper-cli may run on
  another GPU with less VRAM; the hardware, model, driver and free VRAM checks may then
  not apply.
  MODEL (the GUI lists only those this PC can run, marked ready or with the download size):
    small           465.0 MB  any PC that passes the check
    medium          514.2 MB  3500 MB VRAM (GPU mode), or 15360 MB RAM and 8 threads
    large-v3       1031.1 MB  4000 MB VRAM (GPU mode), or 15360 MB RAM and 8 threads
    large-v3-turbo  547.4 MB  3800 MB VRAM (GPU mode), or 15360 MB RAM and 8 threads;
                              cannot do --translate en, which needs small or medium
                              (Ollama only does the other languages)
  A model that fits only the RAM limit runs on the CPU. A model is ready when its
  download file has the right size, or when another quantization of it is present (for
  example ggml-large-v3-q8_0.bin); the smallest such file is then used.
  A 16 GB PC reports about 15550 MB RAM. --model uses exactly that file and stops with an
  error when it is missing or the PC is below the limit. Without --model the largest file
  in whisper\ that this PC can run is used; large-v3 only when there is no other model
  file, since it fills about 3.5 GB of a 4 GB GPU and is slower than large-v3-turbo. Subtitles made with another model are kept;
  --force rebuilds them.
  Automatic setup (sub --setup, or the Setup button in the GUI):
    - whisper.cpp b5907 from https://github.com/ggml-org/whisper.cpp/releases: the CUDA
      12.4 build (701.5 MB) in GPU mode with NVIDIA driver 551.61 or newer, otherwise
      the CPU build (8.7 MB). The CPU build is the fallback when the CUDA build fails.
      Only whisper-cli and the libraries listed under Manual setup are extracted. If
      one is missing from the archive, setup names it and installs nothing from it.
    - The model chosen with --model from https://huggingface.co/ggerganov/whisper.cpp,
      even when another model is present. Without --model: the recommended one, when there
      is none yet. That is the last model in the list above that this PC can run, so
      large-v3-turbo where it fits; sub --check marks it.
    - The sizes and URLs are shown first; the download starts after "y" (--yes skips
      the question). Uses the system curl and tar, shows progress, resumes when run
      again after an interruption, and checks size and SHA-256. Files already present
      are not downloaded again.
    - The Windows builds need the Microsoft Visual C++ Redistributable (x64).
    - Ollama is not installed; setup prints the "ollama pull" command to run.
  Manual setup:
    1. Make a folder named whisper in the collection folder.
    2. whisper-cli: from https://github.com/ggml-org/whisper.cpp/releases copy
       these files from whisper-bin-win-cuda-*-x64.zip (NVIDIA) or whisper-bin-x64.zip
       (CPU) into whisper\: whisper-cli.exe, whisper.dll, ggml.dll, ggml-base.dll and
       every ggml-cpu-*.dll; for NVIDIA also ggml-cuda.dll, cudart64_12.dll,
       cublas64_12.dll and cublasLt64_12.dll (tested with b5907, CUDA 12.4).
       A whisper-cli.exe on PATH also works.
    3. Model: put a multilingual ggml-*.bin from
       https://huggingface.co/ggerganov/whisper.cpp in whisper\, for example
       ggml-small.bin. The largest model file that this PC can run is used; *.en.bin
       models are skipped.
    4. Only for --translate other than en: install Ollama (https://ollama.com), run
       "ollama pull qwen2.5:3b" (up to 4500 MB VRAM or CPU-only) or
       "ollama pull qwen2.5:7b" (more VRAM) and keep Ollama running.
  Each video: FFmpeg extracts a temporary 16 kHz mono WAV (deleted afterwards), the spoken
  language is decided from samples of it, and whisper-cli writes the original track.
  --translate en uses Whisper translation; other codes (for example id) translate each
  line through Ollama with the same timestamps. Videos that already have the files are
  skipped unless --force is given. Every finished run rebuilds the catalog from the tracks
  present; after Stop or after deleting a track by hand, the next sub or scan updates it.
  In GPU mode up to 16 videos (64 MiB of WAV, about 35 minutes of audio) share one
  whisper-cli run, so the model is loaded once. In CPU-only mode each video has its own
  run. The subtitles of a video are saved as soon as the result of the next video in the
  batch is there, and those of the last one at the end. After Stop, the next run starts only
  the videos again that were not saved. With --force, for a video that already has subtitle
  files, and when no sample held speech, they are saved when the whole batch is finished.
  If a batch fails, the saved results stay and its other videos are run one by one.
  Free VRAM is checked before the run; too little gives a warning, and the run starts
  anyway. When the GPU runs out of memory, sub asks once whether to continue with
  large-v3-turbo (medium with --translate en), if that model needs less VRAM and is
  downloaded. --auto-fallback continues without asking. The GUI cannot answer: the video
  counts as failed and the log names the model to choose. Other errors never change the
  model.
  Source language (the list in the GUI, or --lang CODE with a code that Whisper knows)
  skips the detection and applies to every video of the run without a pinned language.
  Detection can still pick a wrong language when a video has little speech. The GUI has no
  --force, but Redo video rebuilds one video. Whenever the original track is rebuilt, the
  old translations of that video are deleted and only the language chosen for this run is
  made again. An old translation into that language stays until Ollama has finished the new
  one.
  When Ollama fails on a line, sub tries that line again after 1 and after 4 seconds, but not
  when Ollama refuses the request or does not answer for 10 minutes. When the line still
  fails, the video is listed as failed and the lines translated so far are kept in
  .thumbnails\<hash>.<code>.partial. The next run with the same Ollama model goes on from there.
  LANGUAGE DETECTION: with Auto-detect, sub takes 3 to 5 samples of up to 30 seconds (1
  or 2 for a video under 3 minutes) from places that sound like speech, and one more
  from a section where no speech or no clear language was found. A language is chosen
  when it has more than 60% of the speech time found. Samples with less than 1 second of
  speech are not counted; speech with a confidence below 0.5 counts as unclear. When no
  language has more than 60%, the video is listed as failed and saved subtitles stay:
  choose the language with --lang, or for one video with sub --redo <hash> --lang CODE.
  When no sample holds speech, no language is guessed and no subtitles are made. The log
  lists these videos and asks for the language. Later runs with Auto-detect skip them; a
  run with a chosen or pinned language processes them. Saved subtitles stay.
  LANGUAGE PER VIDEO: the log shows the language of each new track as (detected), (from
  --lang) or (pinned). sub --languages lists it for every video, and the GUI shows it for
  the video picked under Fix Subtitle Part. A track without a saved language is listed as
  unknown. To correct one video: sub --redo <hash> --lang CODE, or pick the video and the
  language under Fix Subtitle Part and press Redo video. Only that video is transcribed
  again. Its subtitles are replaced, fixed parts included, its translations are deleted,
  and Undo cannot bring them back. The language is then pinned for later runs, in
  .thumbnails\languages.json. --lang auto (Auto-detect) removes the pin and detects again.
  Order: the language given for exactly this video, the pin, for --fix the language saved
  in the track, --lang of a run over all videos, detection. If languages.json is damaged,
  sub stops with an error.
  OUTDATED TRANSLATIONS: sub --languages marks a translation (outdated) when its original
  track changed afterwards, and (unchecked) when it carries no fingerprint, as in older
  versions. sub --translate CODE --outdated makes only missing and outdated translations
  into CODE again. Unchecked ones stay. If a new translation fails, the old one stays.
  WHISPER VERSION: a new track holds the block NOTE LocalReel-Whisper-Version: X.Y.Z with
  the version of the local Whisper that made it; a translation through Ollama copies the
  block of its original. Players, search and exports ignore it. Older tracks are not
  changed. The block is left out, and the log says why, when the version is unknown or a
  -dev build, when the whisper.dll next to whisper-cli was not seen in use, or when one of
  the two files changed during the run. A fix keeps the block; if the part before the
  first cue holds a damaged, second or misplaced block, the fix stops before it changes
  anything. sub --languages compares the block with the local Whisper: Current, Outdated,
  Newer, Legacy (no block) or Unknown (unreadable file, damaged block or unknown local
  version). sub --regenerate outdated --dry-run counts the tracks per status and lists the
  Outdated ones; all adds the Legacy ones. It changes no file. Without --dry-run the list
  is shown and, after "y" (--yes skips the question), every listed video first gets a
  checked backup; if one fails, nothing is changed. Then each video is transcribed and
  only its original track is replaced. Translations stay and become outdated. If Whisper
  fails, the result is empty or noise, or its version is not certain, the old track stays.
  Run the same command again to continue a stopped run. It does not go with --profile.
  The dry run shows the model and languages that a run would use and ends with [PLAN] and
  a SHA-256, or with the reason why no run can start. --yes --expect SHA-256 runs only
  that plan: if the scope, the tracks, the videos, the languages, the model or Whisper
  changed, or a change was interrupted, nothing is done and the exit code is 3. Run the
  dry run again then. The model is not hashed and videos only in parts, so a change inside
  such a file that keeps its size and time can go unnoticed. If the model or Whisper
  changes during a run, the run stops; if a video or its subtitles change, that video is
  skipped or fails and keeps its files. The exit code is 1 then.
  In the GUI, "Regenerate" next to the source language on the Auto Subtitles page does
  the same with the model and language chosen there. It first counts without changing
  anything and then asks; Cancel is the default. "Include Legacy..." and "Only Outdated..."
  count again for the other scope. "Make Again" runs exactly what was shown. When something
  changed in between, nothing is done; press "Regenerate" to scan again. "Stop" waits
  until Whisper has ended and offers "Recover Now" when a change was interrupted. The last
  message lists the backups.
  sub --recover finishes or undoes an interrupted fix, undo, restore or regeneration and
  transcribes nothing. Exit code 1 means that a video needs a manual check.
  sub --restore-regen <hash> puts the original track, the translations and the undo step
  back to the newest backup in .thumbnails\regen\ and deletes newer translations that it
  does not hold. Backups are not deleted automatically. A damaged newest backup is refused,
  and no older one is used. An interrupted regeneration or restore is finished or undone
  at the start of the next sub. If that is impossible, the video is left alone with a
  warning: check the tracks, then delete .thumbnails\regen\<hash>.tx.
  PROFILES: sub --save-profile anime --model medium --lang ja --translate en saves these
  options; sub --profile anime uses them. --model, --lang, --translate, --ollama-model,
  --auto-fallback and --outdated can be saved. Options typed next to --profile win. A
  name has up to 32 characters of a-z, 0-9, - and _. Profiles are kept in
  .thumbnails\profiles.json; if it is damaged, commands with a profile stop with an
  error. The GUI has no profiles.
  PROGRESS: a run over all videos prints how many need work and, after each batch,
  [PROGRESS] Video N/M with the estimated time left: the time spent so far, multiplied by
  the video length still to do and divided by the length done. Lengths come from the last
  scan. The estimate includes loading the model, so it is too high at first. When videos
  failed, the run ends with a list of their IDs, names and reasons.
  TIMES: a run ends with a [TIME] line. total_ms is the subtitle work without the hardware
  check and the catalog update; extract_ms is FFmpeg, whisper_ms is whisper-cli with
  loading the model and repeated runs, post_ms is reading, filtering and saving, ollama_ms
  appears only when Ollama translated. Failed steps count too. The parts add up to less
  than the total, because small steps and waiting for an answer are in none of them.
  whisper-cli runs with -mc 0 (no previous text as prompt), so it does not repeat one
  line through silence or noise. Garbage cues are removed: one character making up 60%
  or more of the letters (from 4 letters), or repeating 5 times in a row; spaces,
  punctuation and digits are not counted. The 60% rule leaves out vocal lines (See? See?,
  Mmm-hmm.) and Chinese, Japanese and Korean characters, where only the 5-in-a-row rule
  applies. Cues made only of tags such as [BLANK_AUDIO], [ Silence ] or *music* are
  removed; descriptions in parentheses stay. A cue of 5 words or fewer that lasts 20
  seconds or more is removed, unless it is in parentheses or repeats one syllable (Oh, oh,
  oh); two words with 15 seconds or more between them are removed even then. It also stays
  when it is spoken in the last 5 seconds of its cue and the next cue is spoken within 2
  seconds after it. In scripts without spaces, 3 characters count as one word. Loops are then shortened
  (see LOOPS). The rules apply to the original and the translated track. Cues that only
  repeat one syllable, except the vocal lines the 60% rule leaves out, and the third and
  later copies in a row of a short line can stay in a saved track but count as non-speech: a
  track of 10 cues or more with 75% or more of them removed or non-speech is noise (no
  speech, or a wrongly detected language) and is not saved, nor is a track with no cue
  left; sub --force deletes the old file.
  LOOPS: people repeat themselves too, so a repeat is removed only when several signs
  agree. Across cues, a pattern of 1 to 4 cues must come back without a break with the
  same text: 3 rounds when its longest cue has 8 words or more, 6 rounds for 4 to 7
  words, 8 for 2 or 3 words, 12 for a single word. The cues must also last equally long
  in every round (within 20 ms) with at most 2 seconds between them, and a pattern of
  several cues with fewer than 6 rounds must be faster than people speak. The first
  round stays. Inside one cue, a phrase said 3 times in a row (8 words or more), 6 times
  (4 to 7) or 12 times (2 or 3) is cut after its first round when punctuation shows
  where it ends; a single repeated word inside a cue is never cut. The log names what
  was removed, and why 3 or more rounds were kept.
  CUE START: when whisper-cli supports word timing, a cue starts at its first word but
  is not made shorter than 1 second for that. A cue whose first word comes after its own
  end moves to that word and ends at the next cue at the latest; without room there it
  uses the free time before the next cue, if any. No cue starts earlier than Whisper set it.
  --translate en keeps the times of its own Whisper pass.
  TIME CHECK: before new subtitles are written, every cue must end after it starts,
  start no earlier than the cue before it, not overlap it and end within the audio. An
  end that is too late is moved back. A cue without duration gets up to 1 second when
  0.2 seconds are free. A cue after the end of the audio, one that ends before it
  starts, one out of order and one without duration or room are removed. The log names
  each one. When a wrong time is still left, nothing is written and the video is listed
  as failed. --fix also checks the old cues of the track. --undo, --restore-regen and
  --refilter never change a time; they only give a warning.
  GAPS: a track can have a long gap although people speak there. With large-v3 and
  whisper.cpp 1.9.6 this was seen when a 30-second window ended with a single closing
  timestamp: whisper.cpp then skips the rest of the window (single_timestamp_ending in
  its source). LocalReel does not fill such gaps by itself. Try sub --fix on the gap;
  when it finds nothing, start a few seconds earlier or later or use another model, and
  listen to the result, because Whisper can also invent a line. Or add the missing cues
  to the .orig.vtt file by hand and run Scan once.
  After these rules long text is wrapped: up to 42 characters per line (18 for Japanese,
  Chinese and Korean) and two lines per cue. Longer text becomes several cues that share
  the time of the original cue by their number of characters. Breaks go after punctuation
  first, then at a space near the middle; words are never cut. With --translate in the
  same run Ollama gets whole cues; for a track saved earlier it translates the split cues
  one by one, and --force avoids that.
  When the original track is discarded this way, the translated tracks of that video are
  deleted and an empty marker .thumbnails\<hash>.orig.skip is written. This includes
  <hash>.id.vtt or <hash>.en.vtt files you made yourself. Later runs skip the video, also
  with another model or language. sub --force transcribes it again and removes the marker
  if the new track is kept; to retry one video, delete its marker. A marker with the text
  "no language" comes from the language check and only stops runs that would have to
  detect the language (see LANGUAGE DETECTION). A failed or stopped
  run writes no marker. Deleting an .orig.vtt file creates no marker: the next run
  transcribes that video again.
  When only a translated track is discarded, the original stays and the marker
  .thumbnails\<hash>.<code>.skip (for example .en.skip) keeps later runs from translating
  it again. --force, deleting that file or a rebuilt original track removes it.
  Cleanup: scan and restore delete temporary audio left by a stopped sub run, and .vtt,
  .skip and .partial files whose video is no longer in the collection (also ones you made), but
  only when every folder could be read and at least one video was found. Moving a folder
  out of the collection, or renaming or moving a video that is not disguised, removes its
  subtitles at the next scan; copy them first if you need them.
  scan, restore and sub cannot run at the same time in one folder. Each holds the lock
  file .thumbnails\sub.lock, and a second one stops with an error and changes nothing:
  wait for the running one to finish, or stop it.
  Files: .thumbnails\<hash>.orig.vtt, .thumbnails\<hash>.en.vtt, .thumbnails\<hash>.id.vtt
  FIXING ONE PART: Fix Subtitle Part in the GUI (sub --fix <hash> --from --to) redoes up
  to 30 seconds of a video that already has an .orig.vtt or .orig.skip. Times are
  minutes:seconds (02:35) or H:MM:SS; empty or malformed times, an end not after the
  start and parts over 30 seconds are refused with a message. Only that part is
  extracted and transcribed with the same settings; the garbage, tag, long-phrase, loop,
  cue start and time rules apply, the noise rule does not. Every old cue that overlaps the
  part is removed, also its piece outside the part, so pick a part that covers the whole
  wrong line; cues outside stay unchanged unless their time is wrong (see TIME CHECK). No
  speech found removes the old cues of the part.
  Source language: the GUI list, else the pinned language, else the language saved in the
  track, else detection.
  Translated tracks are not changed. Temporary files are deleted also on failure. No
  sound filter is applied: in 30-second test parts, speech 15 to 25 dB quieter than
  normal was found without one, and the filters tested added invented lines.
  UNDOING A FIX: sub --undo <hash> puts back the original track from before the last
  --fix of that video, byte for byte. One step per video is kept in .thumbnails\undo\;
  a failed fix or one that changes nothing keeps the old step. Undo is refused when the
  track changed after the fix or the saved copy is damaged. Translated tracks are not
  changed. sub --redo, --force and --refilter change the track, so Undo is refused after
  them. When a file is in use by the player or phone server, the command ends with an
  error; close it and run sub again. An interrupted fix or undo is finished or discarded
  at the start of the next sub. If the files match neither side, that video is left alone
  with a warning: check the track, then delete .thumbnails\undo\<hash>.stage or
  <hash>.undo. Folder changes are flushed to the drive (tested on NTFS); a drive that
  refuses this gives a warning, and a power failure may then need that manual check.
  CLEANING SAVED TRACKS: sub --refilter removes cues without any letter or digit (such as
  ...) from the saved original tracks, without Whisper or FFmpeg. Run it with --dry-run
  first: that lists every cue that would go and writes nothing. The other filter rules
  are not applied. All other bytes stay the same, wrong times included, a track without
  such a cue is not written, and a track that loses all its cues keeps only its header.
  Translated tracks are not changed, but are listed as outdated when their original
  changed; one made by an older version without a fingerprint cannot be checked. Damaged
  or locked files and videos with an unfinished fix or undo are left alone with a warning.
  There is no undo step for this command: copy the .orig.vtt files from .thumbnails\
  before you run it without --dry-run.
  EXPORTING: sub --export srt (or ass) writes every saved track to subtitles-export\ with
  the original folders and names, for example Artist\clip.ja.srt. The names are the
  original ones also for disguised videos; delete the folder when they must stay hidden.
  The original track has its language in the name, or orig when that is unknown or a
  translation already uses it. When two videos differ only in their extension, it stays in
  the name (clip.mp4.en.srt). Existing files that differ are kept; --force replaces them.
  Outdated translations are exported with a warning. Damaged tracks and videos with an
  unfinished fix or undo are skipped, and the command then ends with an error.
  Player: the CC button in the player controls picks Off, Original or a translation by its
  language name. It works through the phone server and after Pick Folder; a page opened
  directly as a file cannot load subtitle files.
  COPYING A TIME: the gear menu of the player has Copy time and Copy --fix command. The
  command covers the A-B loop when it is on (up to 30 seconds), otherwise 10 seconds
  before to 10 seconds after the current position. Use it with Paste under Fix Subtitle
  Part, or in Command Prompt or PowerShell opened in the LocalReel folder. The page runs
  nothing itself.

PHONE SERVER
  Starting the server also opens the catalog in the browser on the PC. The port is taken
  before Windows asks about the firewall, so a port that another program uses is reported
  without that question. Stop Server also works while the question is open.
  The address has the form http://<PC address>:8080/<token>/. The token is 4 random
  lowercase letters saved in .thumbnails\options.json and reused on every start, so
  bookmarks keep working. Requests without the token get 404. Anyone who has the full
  address can open the catalog: do not share it. Delete the "token" line from options.json
  to issue a new token. After 10 requests with a wrong 4-letter token within a minute, an
  IP address is refused (429) until that minute is over, also with the right token.
  Watch positions and page settings are saved in the browser per address. When the PC
  gets a different IP address from the router, the phone starts with an empty history.
  Reserve a fixed IP for the PC in the router (DHCP reservation) to avoid this.
  The phone keeps the page, pictures and subtitles and asks each time whether they changed;
  only changed ones are sent again. Videos are always sent. The server handles up to 64
  connections at the same time; more have to wait. A request that has not arrived completely
  after 30 seconds is closed.

CATALOG PAGE
  The ID / EN buttons in the top bar switch the page language. The choice is saved in
  the browser; by default the page follows the browser language.
  Search subtitle text, above the videos, lets the search box also look in the subtitles.
  Up to three matching lines per video are shown with time and language; click one to
  play from there. It also works in a page opened directly as a file. A phrase that runs
  over two cues is not found. After editing a .vtt file by hand run Scan once.
  "Show" next to "Keyboard shortcuts" in the gear menu of the player lists its keys.

SUPPORTED BROWSERS
  PC      Edge, Chrome, Firefox. Open localreel-active.html directly or through the
          phone server.
  Phone   Android Chrome, Firefox for Android, iOS Safari. Only through the phone server.
  Safari on macOS is not tested.

DISGUISE OPTIONS
  Options combine freely, comma-separated in --disguise, or "none" to disguise no new
  files:
    webm         .webm becomes <hash>.bin                                  (default)
    mp4          .mp4 becomes <hash>.bin
    other-video  .mkv .avi .mov .m4v .wmv .flv become <hash>.bin
    audio        .mp3 .opus .ogg .m4a .aac .wav .flac become <hash>.bin
    folders      Subfolders holding disguised files become <hash>
    artist       The Artist-main folder and its subfolders become <hash>, the photos
                 inside become <hash>.bin                                   (default)
  The last options are saved in .thumbnails\options.json; scan without --disguise uses them.
  Options apply to new files only: files already disguised stay disguised until Restore
  Original Names runs. Audio files are disguised but not listed in the catalog.

UPDATES
  At every start LocalReel asks GitHub once, in the background, whether a newer
  version exists. Nothing is shown when the PC is offline. The top right of the window
  shows the version and the button "Check for updates". When a newer
  version exists it shows "Version X.Y.Z is available" and "Update". Press that, then:
    Update             Downloads the new localreel.exe and localreel.html, checks them
                       against SHA256SUMS.txt of the release, replaces the two files and
                       restarts LocalReel.
    Later              Asks again at the next start.
    Skip this version  Stops asking for this version. Check for updates still shows it.
  An update is refused while a job or the phone server runs. Videos, video_list.xlsx,
  daftar_video.xlsx, .thumbnails, whisper, README.txt and LICENSE are never changed.
  After an update run Scan & Open Catalog once so the catalog uses the new page.
  A release without SHA256SUMS.txt is not installed; download it by hand from
  https://github.com/Adriansyah101/localreel/releases

  Whisper: at start LocalReel also reads the version of whisper-cli and compares it with
  the newest whisper.cpp release. It asks GitHub at most once in 24 hours, or once an
  hour after a failed check. When a newer release exists, the Auto Subtitles page shows
  "Whisper X.Y.Z is available"; press "Details" to open the release page or to skip that
  version. "Check for updates" and localreel sub --check-updates ask at once and print
  the full result. A failed check never means that Whisper is up to date.
  The button to the left of Run on the Auto Subtitles page says "Check Whisper", or "View
  Whisper Update" once a check has found a newer release. "Check Whisper" asks at once and
  prints the full result in the log; "View Whisper Update" opens the release page in the
  browser. The button is disabled while a check or a job of
  "Regenerate" runs.
  LocalReel never downloads or replaces Whisper or a model because of this check. The
  version is the one that the loaded whisper.dll reports; "Unknown" means that
  whisper-cli gave no version number.
  LocalReel was tested with whisper.cpp b5907 (version 1.9.6). To update by hand, first
  back up the folder that holds whisper-cli.exe, then replace whisper-cli.exe and all its
  DLLs together with the files of one ZIP. To go back, put the backup back.

FILES CREATED BY THE PROGRAM
  .thumbnails\                 Previews, cache, manifest.json (record of original names),
                               manifest.json.bak (its previous version),
                               options.json (last disguise options and phone server token),
                               sub.lock (lock held by scan, restore and sub),
                               undo\ (saved track per video for sub --undo),
                               regen\ (subtitle backups for sub --restore-regen),
                               *.vtt subtitles and *.skip markers from Auto Subtitles,
                               *.partial (unfinished translations through Ollama),
                               sprite_failures.json (videos without a preview),
                               subtitles.js (subtitle text for the search),
                               languages.json (pinned languages),
                               profiles.json (saved sub options),
                               update_skip.txt (version chosen with Skip this version),
                               whisper_check.json (last Whisper version check),
                               update\ (temporary, only during an update)
  whisper\                     whisper-cli, its libraries and models downloaded by
                               sub --setup
  subtitles-export\            Subtitle files written by sub --export
  localreel-active.html        The catalog opened in the browser
  localreel-active-*.html      An older catalog page, saved when names are unknown
  localreel.exe.old,           The previous version after an update, removed
  localreel.html.old           at the next start

IMPORTANT
  - The original names of disguised files and folders are recorded in
    .thumbnails\manifest.json. Always include the .thumbnails folder when moving or copying
    the collection. If in doubt, run Restore Original Names before moving.
  - Scan also attaches a note with the original name to every disguised file and folder (an
    NTFS alternate data stream; contents and file times stay the same). When manifest.json is
    missing, Scan and Restore read the names back from these notes. This is a second copy,
    not a backup: the notes are lost when the files are copied to FAT32 or exFAT (most USB
    sticks and memory cards) or to cloud storage. They are not protection either: anyone
    with access to the files can read them.
  - When manifest.json is missing or empty and a disguised file has no note, Scan and Restore
    stop without changing anything and say what to do. When only some names are unknown, they
    go on, show the number, and first save the old catalog page as
    localreel-active-<date>-<time>.html, because it may still show those names. The sub
    commands that write the catalog page check this in the same way before they start.
  - A name is removed from manifest.json only after Restore Original Names has put it back.
    Names of files that are not found stay, with a warning. When a folder cannot be read,
    nothing is disguised or restored and manifest.json stays unchanged. If manifest.json is
    damaged, copy manifest.json.bak over it.
  - The "src" folder and folders starting with a dot are not processed. The "_backup_asli"
    folder is never renamed. "Artist-main" is disguised only through the artist option.
  - Disguising hides names from a casual look at the folder; it is not encryption. File
    contents are unchanged, manifest.json and localreel-active.html hold the original
    names, and preview names are derived from the original paths.


LOCALREEL - PETUNJUK

ISI FOLDER
  localreel.exe         Program untuk Windows 10 (versi 1803 ke atas) dan Windows 11
  localreel.html        Template halaman katalog (wajib, jangan diganti namanya)
  video_list.xlsx       Contoh format katalog judul (opsional)
  LICENSE               Lisensi MIT
  README.txt            Petunjuk ini
  SHA256SUMS.txt        Checksum file-file ini, dipakai pengecekan pembaruan

PEMASANGAN
  1. Salin localreel.exe dan localreel.html ke folder utama koleksi video,
     sejajar dengan subfolder video.
  2. Opsional:
     - video_list.xlsx    Katalog judul. File bawaan hanya berisi dua baris contoh
                          (Sample Video 01 dan 02); ganti dengan data koleksi sendiri.
                          Yang dibaca adalah sheet yang aktif saat file terakhir disimpan.
                          Baris 1 berisi nama kolom, data mulai baris 2:
                          A = No          Nomor urut.
                          B = Folder      Nama subfolder tempat video (nama asli, bukan nama samaran).
                          C = Judul       Wajib. Baris tanpa Judul dilewati, begitu juga baris yang
                                          judulnya hanya angka bila Judul Asli dan Artis kosong.
                          D = Judul Asli  Bila diisi, dipakai sebagai judul tampilan di katalog.
                          E = Artis       Nama artis.
                          Baris cocok dengan video bila nama file video tanpa ekstensi sama
                          dengan Judul atau Judul Asli; huruf besar/kecil, spasi dan tanda
                          baca diabaikan. Subfolder di kolom Folder dicari lebih dulu, lalu
                          folder lain; di sana nama file yang memuat Judul Asli dengan 6
                          huruf/angka atau lebih juga cocok.
                          Contoh: Collection 1\sample_clip_01.webm cocok dengan baris 1.
                          Nama lama daftar_video.xlsx tetap dibaca bila
                          video_list.xlsx tidak ada.
                          Tanpa file ini katalog tetap dibuat dari nama file.
     - Artist-main\       Foto artis (.webp .jpg .jpeg .png .avif .gif).
     - FFmpeg             Untuk gambar pratinjau video. Taruh ffmpeg.exe dan ffprobe.exe di
                          folder yang sama dengan localreel.exe, atau pasang lewat Command Prompt:
                          winget install Gyan.FFmpeg
                          Tanpa FFmpeg katalog tetap dibuat dan halaman membuat satu gambar
                          diam per video di browser, lewat server HP atau setelah Pilih
                          Folder.

PEMAKAIAN DI WINDOWS
  Klik dua kali localreel.exe, pilih aksi di panel kiri, lalu tekan Run.
  Selama aksi berjalan tombol menjadi Stop: menghentikan aksi beserta semua program yang
  dijalankannya (FFmpeg, whisper-cli, curl). Menutup jendela saat aksi berjalan juga
  menghentikannya setelah konfirmasi.
  - Scan & Open Catalog        Menyamarkan file sesuai opsi yang dicentang (lihat OPSI
                               PENYAMARAN), membuat pratinjau, menyusun katalog, lalu
                               membuka browser. "Select all" mencentang semua opsi,
                               "Default" kembali ke .webm dan Artist-main. "Preview" hanya
                               menampilkan nama barunya dan tidak mengubah apa pun (lihat
                               SCAN di bawah).
  - Run Local Phone Server     Membuka katalog dari HP di Wi-Fi yang sama. Alamat untuk HP
                               tampil di kotak output. Tekan Stop Server untuk berhenti.
                               Saat pertama dipakai, Windows meminta izin admin untuk aturan
                               firewall; jaringan Wi-Fi harus berprofil Private.
                               Lihat SERVER HP di bawah.
  - Restore Original Names     Mengembalikan nama asli semua file dan folder yang disamarkan.
  - Auto Subtitles             Opsional. Membuat subtitle untuk semua video (lihat SUBTITLE
                               OTOMATIS). Pilih salah satu model Whisper yang sanggup
                               dijalankan PC ini. Kotak di atas menunjukkan apakah Whisper
                               siap. Bila whisper-cli atau model itu belum ada, tombol
                               Setup di kotak itu mengunduhnya setelah konfirmasi, dan
                               Run mati sampai selesai. Bila PC tidak lolos, kotak itu
                               menampilkan alasannya.
  - Fix Subtitle Part          Mentranskripsi ulang paling lama 30 detik dari satu video
                               (lihat MEMPERBAIKI SATU BAGIAN). Pilih video, ketik waktu
                               mulai dan selesai seperti di pemutar (02:35 dan 02:55),
                               tekan Fix This Part.
  - Components                 Menampilkan versi terpasang whisper.cpp, modelnya, pustaka
                               CUDA, FFmpeg, dan Ollama (lihat KOMPONEN).
  Keyboard: Tab dan Shift+Tab berpindah di antara tombol dan isian, dan bingkai menandai yang
  sedang dipilih. Enter atau Spasi memakainya; di daftar aksi keduanya menekan Run. Tombol
  panah memilih aksi, model, atau bahasa terjemahan.
  Dari Command Prompt:
    localreel.exe scan
    localreel.exe scan --disguise webm,mp4,folders,artist
    localreel.exe scan --dry-run
    localreel.exe scan --jobs 1
    localreel.exe serve --port 8080
    localreel.exe restore
    localreel.exe sub --check
    localreel.exe sub --setup
    localreel.exe sub --translate en
  Jika muncul peringatan "Windows protected your PC", pilih "More info" lalu "Run anyway".

SCAN
  MELIHAT DULU: scan --dry-run [--disguise DAFTAR], atau "Preview" di kiri Run, menampilkan
  semua file dan folder yang akan diganti namanya oleh scan (nama lama -> nama baru) beserta
  jumlahnya. Tidak ada yang ditulis dan browser tidak dibuka.
  PRATINJAU: scan membuat pratinjau dua video sekaligus; --jobs 1 membuatnya satu per satu.
  Kemajuan disimpan setiap 5 pratinjau, jadi scan yang dihentikan dilanjutkan dari sekitar
  situ. Bila FFmpeg tidak menghasilkan pratinjau sebuah video dalam 3 kali scan, scan
  berikutnya melewati video itu sampai video atau FFmpeg-nya berubah, dan menampilkan jumlah
  yang dilewati.
  HALAMAN TERKUNCI: scan dan restore lebih dulu memeriksa apakah localreel-active.html bisa
  diganti. Bila program lain menguncinya, atau file itu hanya-baca, keduanya berhenti sebelum
  ada file yang berganti nama.
  SCAN PERTAMA: nama asli disimpan pada file samaran (lihat PENTING), juga untuk file yang
  disamarkan versi lama. Ini hanya sekali. Pada uji dengan 3.000 file, seluruh scan pertama
  memakan sekitar 5 detik di SSD dan 102 detik di hard disk. Mulai 250 file dan folder, baris
  [PROGRESS] menunjukkan kemajuannya.

KOMPONEN
  localreel components [--latest]
  Menampilkan apa yang dipakai LocalReel di PC ini, beserta versi terpasang dan halaman
  rilisnya: whisper.cpp, model Whisper, pustaka CUDA, FFmpeg dengan ffprobe, dan Ollama
  (opsional). "Check latest versions", atau --latest, menanyakan rilis terbaru whisper.cpp,
  FFmpeg, dan Ollama ke GitHub, hanya saat ditekan. Tidak ada yang dipasang dari sini.
  Setup selalu memakai whisper.cpp b5907 yang dikunci dan memeriksa setiap unduhan dengan
  SHA-256; versi yang lebih baru belum diuji dengan LocalReel. Tanpa internet, halaman ini
  memberi tahu dan fitur lain tetap jalan.

SUBTITLE OTOMATIS (OPSIONAL)
  localreel sub [--model MODEL] [--lang auto|KODE] [--translate KODE]
                [--ollama-model NAMA] [--force] [--auto-fallback] [--outdated]
                [--profile NAMA]
  localreel sub --fix ID --from MM:SS --to MM:SS [--model MODEL] [--lang auto|KODE]
                               Mentranskripsi ulang paling lama 30 detik dari satu video.
  localreel sub --undo ID      Mengembalikan subtitle dari sebelum --fix terakhir.
  localreel sub --redo ID --lang auto|KODE [--model MODEL] [--translate KODE]
                [--ollama-model NAMA] [--auto-fallback]
                               Mentranskripsi ulang satu video utuh dan menetapkan bahasanya.
  localreel sub --languages    Menampilkan ID, bahasa subtitle, bahasa tetap,
                               terjemahan, dan status versi Whisper per video.
  localreel sub --export srt|ass [--force]
                               Menulis semua track subtitle ke subtitles-export\.
  localreel sub --save-profile NAMA OPSI
                               Menyimpan opsi dengan nama untuk --profile NAMA.
  localreel sub --profiles     Menampilkan profil; --delete-profile NAMA menghapus satu.
  localreel sub --refilter [--dry-run]
                               Membuang cue tersimpan yang tanpa huruf atau angka.
  localreel sub --regenerate outdated|all [--model MODEL] [--lang auto|KODE]
                 [--dry-run | --yes [--expect SHA-256]]
                               Mencadangkan subtitle dari versi Whisper yang lebih lama
                               lalu membuatnya ulang. --dry-run hanya menampilkannya.
  localreel sub --recover      Menyelesaikan atau membatalkan perubahan yang terputus.
  localreel sub --restore-regen ID
                               Mengembalikan semua file subtitle dari backup terbaru.
  localreel sub --check        Menampilkan RAM, thread CPU, GPU NVIDIA, tool, dan hasil cek.
  localreel sub --check-updates
                               Membandingkan Whisper terpasang dengan rilis terbaru.
  localreel sub --setup [--model MODEL] [--yes]
                               Mengunduh whisper-cli dan model Whisper ke whisper\.
  Cek spek: RAM 8 GB, dan GPU NVIDIA dengan VRAM 3500 MB ke atas serta whisper-cli build
  CUDA (mode GPU) atau 8 thread CPU (mode CPU saja). Dengan whisper-cli build CPU, batas
  mode CPU yang berlaku, juga di PC dengan GPU NVIDIA. PC lain mendapat pesan "Hardware
  does not meet minimum requirements for auto-subtitles" dan tidak ada proses atau
  unduhan. Whisper dan Ollama tidak dibundel.
  Bila nvidia-smi tidak bisa dijalankan, berakhir dengan error, tidak menjawab dalam 10
  detik, atau tidak melaporkan ukuran VRAM yang valid, sub menampilkan alasannya dan tidak
  memakai GPU. Bila nvidia-smi tidak ada di PATH, yang wajar di PC tanpa GPU NVIDIA, sub
  tidak memberi peringatan dan tidak memakai GPU; sub --check lalu menampilkan
  "not detected (nvidia-smi not found on PATH)".
  PC dengan beberapa GPU NVIDIA belum diuji. sub hanya membaca GPU dengan total VRAM
  terbesar dan tidak memberi tahu whisper-cli GPU mana yang dipakai. whisper-cli bisa
  berjalan di GPU lain dengan VRAM lebih kecil; pemeriksaan spek, model, driver, dan VRAM
  bebas saat itu mungkin tidak berlaku.
  MODEL (GUI hanya menampilkan yang sanggup dijalankan PC ini, bertanda ready atau not
  downloaded):
    small           465.0 MB  semua PC yang lolos cek spek
    medium          514.2 MB  VRAM 3500 MB (mode GPU), atau RAM 15360 MB dan 8 thread
    large-v3       1031.1 MB  VRAM 4000 MB (mode GPU), atau RAM 15360 MB dan 8 thread
    large-v3-turbo  547.4 MB  VRAM 3800 MB (mode GPU), atau RAM 15360 MB dan 8 thread;
                              tidak bisa --translate en, yang butuh small atau medium
                              (Ollama hanya untuk bahasa lain)
  Model yang hanya memenuhi batas RAM dijalankan di CPU. Model dianggap ready bila file
  unduhannya berukuran tepat, atau bila ada kuantisasi lain dari model yang sama
  (misalnya ggml-large-v3-q8_0.bin); file terkecil di antaranya yang dipakai.
  PC 16 GB melaporkan RAM sekitar 15550 MB. --model memakai persis file itu dan berhenti
  dengan pesan error bila file belum ada atau PC di bawah batas. Tanpa --model, file
  terbesar di whisper\ yang sanggup dijalankan PC ini yang dipakai; large-v3 hanya bila
  tidak ada file model lain, karena memakai sekitar 3,5 GB dari GPU 4 GB dan lebih
  lambat daripada large-v3-turbo. Subtitle dari model
  lain dipertahankan; --force membuatnya ulang.
  Pemasangan otomatis (sub --setup, atau tombol Setup di GUI):
    - whisper.cpp b5907 dari https://github.com/ggml-org/whisper.cpp/releases: build
      CUDA 12.4 (701.5 MB) di mode GPU dengan driver NVIDIA 551.61 ke atas, selain itu
      build CPU (8.7 MB). Build CPU menjadi cadangan bila build CUDA gagal.
      Hanya whisper-cli dan library di daftar Pemasangan manual yang diekstrak. Bila
      ada yang hilang dari arsip, setup menyebut namanya dan tidak memasang apa pun
      dari arsip itu.
    - Model pilihan --model dari https://huggingface.co/ggerganov/whisper.cpp, walaupun
      model lain sudah ada. Tanpa --model: model yang direkomendasikan, bila belum ada
      model sama sekali. Itu model terakhir di daftar di atas yang sanggup dijalankan PC
      ini, jadi large-v3-turbo bila cukup; sub --check menandainya.
    - Ukuran dan URL ditampilkan dulu; unduhan dimulai setelah "y" (--yes melewati
      pertanyaan). Memakai curl dan tar bawaan sistem, menampilkan progres, melanjutkan
      unduhan bila dijalankan lagi setelah terputus, dan memeriksa ukuran serta SHA-256.
      File yang sudah ada tidak diunduh ulang.
    - Build Windows butuh Microsoft Visual C++ Redistributable (x64).
    - Ollama tidak dipasang; setup menampilkan perintah "ollama pull" yang perlu dijalankan.
  Pemasangan manual:
    1. Buat folder bernama whisper di folder koleksi.
    2. whisper-cli: dari https://github.com/ggml-org/whisper.cpp/releases salin
       file ini dari whisper-bin-win-cuda-*-x64.zip (NVIDIA) atau whisper-bin-x64.zip
       (CPU) ke whisper\: whisper-cli.exe, whisper.dll, ggml.dll, ggml-base.dll dan
       semua ggml-cpu-*.dll; untuk NVIDIA juga ggml-cuda.dll, cudart64_12.dll,
       cublas64_12.dll dan cublasLt64_12.dll (diuji dengan b5907, CUDA 12.4).
       whisper-cli.exe di PATH juga bisa.
    3. Model: taruh ggml-*.bin multibahasa dari
       https://huggingface.co/ggerganov/whisper.cpp di whisper\, misalnya
       ggml-small.bin. File model terbesar yang sanggup dijalankan PC ini yang dipakai;
       model *.en.bin dilewati.
    4. Hanya untuk --translate selain en: pasang Ollama (https://ollama.com), jalankan
       "ollama pull qwen2.5:3b" (VRAM sampai 4500 MB atau mode CPU saja) atau
       "ollama pull qwen2.5:7b" (VRAM lebih besar), dan biarkan Ollama tetap berjalan.
  Tiap video: FFmpeg mengekstrak WAV sementara 16 kHz mono (dihapus setelahnya), bahasa
  ucapan ditentukan dari beberapa sampelnya, lalu whisper-cli menulis track asli.
  --translate en memakai mode terjemah Whisper; kode lain (misalnya id) menerjemahkan tiap
  baris lewat Ollama dengan timestamp yang sama. Video yang sudah punya file dilewati
  kecuali memakai --force. Setiap run yang selesai membangun ulang katalog dari track yang
  ada; setelah Stop atau setelah track dihapus manual, sub atau scan berikutnya
  memperbaruinya.
  Di mode GPU, sampai 16 video (64 MiB WAV, sekitar 35 menit audio) memakai satu proses
  whisper-cli, jadi model hanya dimuat sekali. Di mode CPU tiap video punya proses
  sendiri. Subtitle sebuah video disimpan begitu hasil video berikutnya di batch itu sudah
  ada, dan yang terakhir di akhir batch. Setelah Stop, run berikutnya hanya mengulang video
  yang belum tersimpan. Dengan --force, untuk video yang sudah punya file subtitle, dan bila
  tidak ada sampel yang berisi ucapan, subtitle disimpan setelah seluruh batch selesai. Bila
  batch gagal, hasil yang sudah tersimpan tetap ada dan video lainnya diproses satu per satu.
  VRAM bebas diperiksa sebelum run; bila kurang, muncul peringatan dan run tetap dimulai.
  Bila memori GPU habis, sub bertanya sekali apakah lanjut dengan large-v3-turbo (medium
  untuk --translate en), jika model itu butuh VRAM lebih sedikit dan sudah diunduh.
  --auto-fallback melanjutkan tanpa bertanya. GUI tidak bisa menjawab: video dihitung
  gagal dan log menyebut model yang perlu dipilih. Error lain tidak pernah mengganti
  model.
  Source language (daftar di GUI, atau --lang CODE dengan kode yang dikenal Whisper)
  melewati deteksi bahasa dan berlaku untuk semua video dalam run itu yang tidak punya
  bahasa tetap. Deteksi masih bisa salah pada video yang sedikit ucapannya. GUI tidak punya
  --force, tetapi Redo video membuat ulang satu video. Setiap kali track asli dibuat
  ulang, terjemahan lama video itu dihapus dan hanya bahasa yang dipilih pada run itu
  yang dibuat lagi. Terjemahan lama ke bahasa itu tetap ada sampai Ollama menyelesaikan yang
  baru.
  Bila Ollama gagal di satu baris, sub mencoba baris itu lagi setelah 1 dan setelah 4 detik,
  kecuali Ollama menolak permintaannya atau tidak menjawab selama 10 menit. Bila tetap gagal,
  video dicatat gagal dan baris yang sudah diterjemahkan disimpan di
  .thumbnails\<hash>.<kode>.partial. Run berikutnya dengan model Ollama yang sama melanjutkan
  dari situ.
  DETEKSI BAHASA: dengan Auto-detect, sub mengambil 3 sampai 5 sampel paling lama 30
  detik (1 atau 2 untuk video di bawah 3 menit) dari bagian yang terdengar seperti
  ucapan, dan satu sampel lagi dari bagian yang tidak berisi ucapan atau bahasanya tidak
  jelas. Bahasa dipilih bila mengisi lebih dari 60% waktu ucapan yang ditemukan. Sampel
  dengan ucapan kurang dari 1 detik tidak dihitung; ucapan dengan keyakinan di bawah 0.5
  dihitung sebagai tidak jelas. Bila tidak ada bahasa yang melebihi 60%, video dicatat
  gagal dan subtitle yang tersimpan tidak diubah: pilih bahasanya dengan --lang, atau
  untuk satu video dengan sub --redo <hash> --lang KODE. Bila tidak ada sampel yang
  berisi ucapan, bahasa tidak ditebak dan subtitle tidak dibuat. Log menyebut video itu
  dan meminta bahasanya. Run berikutnya dengan Auto-detect melewatinya; run dengan bahasa
  yang dipilih atau ditetapkan tetap memprosesnya. Subtitle yang tersimpan tidak diubah.
  BAHASA PER VIDEO: log menampilkan bahasa tiap track baru sebagai (detected) hasil
  deteksi, (from --lang), atau (pinned) bahasa tetap. sub --languages menampilkannya untuk
  semua video, dan GUI menampilkannya untuk video yang dipilih di Fix Subtitle Part. Track
  tanpa bahasa tersimpan ditulis unknown. Untuk membetulkan satu video: sub --redo <hash>
  --lang KODE, atau pilih video dan bahasanya di Fix Subtitle Part lalu tekan Redo video.
  Hanya video itu yang ditranskripsi ulang. Subtitle-nya diganti, termasuk bagian yang
  sudah diperbaiki, terjemahannya dihapus, dan Undo tidak bisa mengembalikannya. Bahasa itu
  lalu menjadi bahasa tetap untuk run berikutnya, disimpan di .thumbnails\languages.json.
  --lang auto (Auto-detect) menghapus bahasa tetap dan mendeteksi lagi. Urutannya: bahasa
  yang diberikan khusus untuk video itu, bahasa tetap, untuk --fix bahasa yang tersimpan di
  track, --lang pada run semua video, lalu deteksi. Bila languages.json rusak, sub berhenti
  dengan pesan error.
  TERJEMAHAN USANG: sub --languages menandai terjemahan (outdated) bila track aslinya
  berubah sesudah terjemahan dibuat, dan (unchecked) bila tidak ada sidik jarinya, seperti
  pada versi lama. sub --translate KODE --outdated hanya membuat terjemahan ke KODE yang
  belum ada dan yang usang. Yang (unchecked) dibiarkan. Bila terjemahan baru gagal, yang
  lama tetap ada.
  VERSI WHISPER: track baru berisi blok NOTE LocalReel-Whisper-Version: X.Y.Z dengan versi
  Whisper lokal yang membuatnya; terjemahan lewat Ollama menyalin blok dari track aslinya.
  Pemutar, pencarian, dan ekspor mengabaikannya. Track lama tidak diubah. Blok ini tidak
  ditulis, dan log menyebut alasannya, bila versinya tidak diketahui atau build -dev, bila
  whisper.dll di sebelah whisper-cli tidak terlihat dipakai, atau bila salah satu dari dua
  file itu berubah selama run. Fix mempertahankan blok ini; bila bagian sebelum cue
  pertama berisi blok yang rusak, ganda, atau salah tempat, Fix berhenti sebelum mengubah
  apa pun. sub --languages membandingkan blok ini dengan Whisper lokal: Current (sama),
  Outdated (lebih lama), Newer (lebih baru), Legacy (tanpa blok), atau Unknown (file tidak
  terbaca, blok rusak, atau versi lokal tidak diketahui). sub --regenerate outdated
  --dry-run menghitung track per status dan menampilkan yang Outdated; all menambah yang
  Legacy. Tidak ada file yang diubah. Tanpa --dry-run, daftar itu ditampilkan dan, setelah
  "y" (--yes melewati pertanyaan), semua video di daftar dicadangkan dulu dan diperiksa;
  bila satu backup gagal, tidak ada yang diubah. Lalu tiap video ditranskripsi dan hanya
  track aslinya yang diganti. Terjemahan tetap ada dan menjadi outdated. Bila Whisper
  gagal, hasilnya kosong atau noise, atau versinya tidak pasti, track lama tetap dipakai.
  Jalankan perintah yang sama untuk melanjutkan. Tidak bisa dipakai bersama --profile.
  Dry run menampilkan model dan bahasa yang akan dipakai, lalu diakhiri [PLAN] dan SHA-256,
  atau alasan mengapa run tidak bisa dimulai. --yes --expect SHA-256 hanya menjalankan
  rencana itu: bila cakupan, track, video, bahasa, model, atau Whisper berubah, atau ada
  perubahan yang terputus, tidak ada yang dilakukan dan kode keluarnya 3. Jalankan dry run
  lagi. Model tidak di-hash dan video hanya sebagian, jadi perubahan di dalam file itu yang
  mempertahankan ukuran dan waktunya bisa tidak terlihat. Bila model atau Whisper berubah
  selama run, run berhenti; bila video atau subtitlenya berubah, video itu dilewati atau
  gagal dan filenya tetap. Kode keluarnya 1.
  Di GUI, "Regenerate" di sebelah bahasa sumber pada halaman Auto Subtitles melakukan
  hal yang sama dengan model dan bahasa yang dipilih di sana. Program menghitung dulu
  tanpa mengubah apa pun, lalu bertanya; Cancel adalah pilihan bawaan. "Include Legacy..."
  dan "Only Outdated..." menghitung ulang untuk cakupan lain. "Make Again" menjalankan
  persis yang ditampilkan. Bila ada yang berubah di antaranya, tidak ada yang dikerjakan;
  tekan "Regenerate" untuk memindai ulang. "Stop" menunggu sampai Whisper benar-benar
  berhenti dan menawarkan "Recover Now" bila ada perubahan yang terputus. Pesan terakhir
  mencantumkan backup.
  sub --recover menyelesaikan atau membatalkan fix, undo, restore, atau regenerasi yang
  terputus dan tidak mentranskripsi apa pun. Kode keluar 1 berarti ada video yang perlu
  diperiksa manual.
  sub --restore-regen <hash> mengembalikan track asli, terjemahan, dan langkah undo ke
  backup terbaru di .thumbnails\regen\ dan menghapus terjemahan baru yang tidak ada di
  backup itu. Backup tidak dihapus otomatis. Backup terbaru yang rusak ditolak, dan backup
  yang lebih lama tidak dipakai. Regenerasi atau restore yang terputus diselesaikan atau
  dibatalkan di awal sub berikutnya. Bila tidak bisa, video itu dibiarkan dengan
  peringatan: periksa track-nya, lalu hapus .thumbnails\regen\<hash>.tx.
  PROFIL: sub --save-profile anime --model medium --lang ja --translate en menyimpan opsi
  itu; sub --profile anime memakainya. Yang bisa disimpan: --model, --lang, --translate,
  --ollama-model, --auto-fallback, dan --outdated. Opsi yang diketik bersama --profile
  lebih diutamakan. Nama paling panjang 32 karakter dari a-z, 0-9, - dan _. Profil disimpan
  di .thumbnails\profiles.json; bila rusak, perintah yang memakai profil berhenti dengan
  pesan error. GUI tidak punya profil.
  PROGRES: run semua video menampilkan berapa video yang perlu dikerjakan dan, setelah tiap
  batch, [PROGRESS] Video N/M dengan perkiraan sisa waktu: waktu yang sudah terpakai dikali
  durasi video yang tersisa, dibagi durasi yang sudah selesai. Durasi diambil dari scan
  terakhir. Waktu memuat model ikut dihitung, jadi perkiraan awal terlalu tinggi. Bila ada
  video yang gagal, run berakhir dengan daftar ID, nama, dan alasannya.
  WAKTU: run berakhir dengan baris [TIME]. total_ms adalah pekerjaan subtitle tanpa cek
  spek dan pembaruan katalog; extract_ms adalah FFmpeg, whisper_ms adalah whisper-cli
  termasuk memuat model dan run ulang, post_ms adalah membaca, memfilter, dan menyimpan,
  ollama_ms hanya muncul bila Ollama menerjemahkan. Langkah yang gagal ikut dihitung.
  Jumlah bagiannya lebih kecil dari total, karena langkah kecil dan waktu menunggu jawaban
  tidak masuk bagian mana pun.
  whisper-cli dijalankan dengan -mc 0 (tanpa teks sebelumnya sebagai prompt) agar tidak
  mengulang satu baris terus di bagian diam atau berisik. Cue sampah dibuang: satu
  karakter mengisi 60% atau lebih dari hurufnya (mulai 4 huruf), atau berulang 5 kali
  berturut-turut; spasi, tanda baca dan angka tidak dihitung. Aturan 60% tidak berlaku
  untuk baris vokal (See? See?, Mmm-hmm.) dan untuk huruf Mandarin, Jepang dan Korea, yang
  hanya memakai aturan 5 kali berturut-turut. Cue yang isinya hanya tag seperti
  [BLANK_AUDIO], [ Silence ] atau *music* dibuang; keterangan dalam tanda kurung (...)
  tetap disimpan. Cue berisi 5 kata atau kurang yang berdurasi 20 detik atau lebih
  dibuang, kecuali isinya dalam tanda kurung atau mengulang satu suku kata (Oh, oh, oh);
  dua kata yang berjarak 15 detik atau lebih tetap dibuang. Cue pendek juga disimpan bila
  diucapkan di 5 detik terakhir cue-nya dan ucapan cue berikutnya menyusul dalam 2 detik.
  Pada aksara tanpa spasi, 3 karakter dihitung satu kata. Loop lalu dipendekkan (lihat
  LOOP). Aturan ini berlaku untuk track asli maupun terjemahan. Cue yang hanya mengulang
  satu suku kata, kecuali baris vokal yang dikecualikan dari aturan 60%, serta salinan
  ketiga dan seterusnya dari baris pendek yang berulang berturut-turut bisa tetap disimpan
  tetapi dihitung sebagai bukan ucapan: track berisi 10 cue atau lebih dengan 75% atau
  lebih cue dibuang atau bukan ucapan dianggap noise (tanpa ucapan, atau bahasa salah
  terdeteksi) dan tidak disimpan, begitu pula track yang tidak tersisa cue-nya; sub
  --force menghapus file lamanya.
  LOOP: orang juga bisa mengulang ucapannya, jadi pengulangan hanya dibuang bila
  beberapa tanda cocok. Antar cue, pola 1 sampai 4 cue harus berulang tanpa jeda dengan
  teks yang sama: 3 putaran bila cue terpanjangnya berisi 8 kata atau lebih, 6 putaran
  untuk 4 sampai 7 kata, 8 untuk 2 atau 3 kata, 12 untuk satu kata. Durasi cue juga
  harus sama di tiap putaran (selisih paling besar 20 ms) dengan jarak antar cue paling
  lama 2 detik, dan pola beberapa cue dengan kurang dari 6 putaran harus lebih cepat
  dari kecepatan bicara orang. Putaran pertama tetap disimpan. Di dalam satu cue, frasa
  yang diucapkan 3 kali berturut-turut (8 kata atau lebih), 6 kali (4 sampai 7) atau 12
  kali (2 atau 3) dipotong setelah putaran pertama bila tanda baca menunjukkan akhirnya;
  satu kata yang berulang di dalam satu cue tidak pernah dipotong. Log menyebut apa yang
  dibuang, dan alasan bila 3 putaran atau lebih dipertahankan.
  AWAL CUE: bila whisper-cli mendukung waktu per kata, cue dimulai pada kata pertamanya,
  tetapi tidak dipendekkan menjadi kurang dari 1 detik karena itu. Cue yang kata
  pertamanya baru terdengar setelah cue itu berakhir dipindah ke kata tersebut dan
  berakhir paling lambat di cue berikutnya; bila di sana tidak ada ruang, cue memakai
  waktu kosong sebelum cue berikutnya, bila ada. Tidak ada cue yang dimulai lebih awal
  dari waktu Whisper. --translate en memakai waktu dari proses Whisper-nya sendiri.
  PEMERIKSAAN WAKTU: sebelum subtitle baru ditulis, setiap cue harus berakhir setelah
  dimulai, tidak dimulai sebelum cue di depannya, tidak menimpanya, dan berakhir di
  dalam audio. Akhir yang terlalu lambat dimajukan. Cue tanpa durasi mendapat paling
  lama 1 detik bila ada 0.2 detik yang kosong. Cue setelah akhir audio, cue yang
  berakhir sebelum dimulai, cue yang salah urutan, dan cue tanpa durasi maupun ruang
  dibuang. Log menyebut semuanya satu per satu. Bila masih ada waktu yang salah, tidak
  ada yang ditulis dan video dicatat gagal. --fix juga memeriksa cue lama di track itu.
  --undo, --restore-regen, dan --refilter tidak pernah mengubah waktu; ketiganya hanya
  memberi peringatan.
  CELAH: track bisa memiliki celah panjang walaupun ada ucapan di sana. Pada large-v3
  dengan whisper.cpp 1.9.6 ini terlihat saat jendela 30 detik berakhir dengan satu
  timestamp penutup: whisper.cpp lalu melewati sisa jendela itu (single_timestamp_ending
  di kode sumbernya). LocalReel tidak mengisi celah ini sendiri. Coba sub --fix pada
  celah itu; bila tidak ada hasil, mulai beberapa detik lebih awal atau lebih lambat
  atau pakai model lain, dan dengarkan hasilnya, karena Whisper juga bisa mengarang
  baris. Atau tambahkan cue yang hilang ke file .orig.vtt secara manual, lalu jalankan
  Scan sekali.
  Setelah aturan ini teks panjang dibungkus: paling banyak 42 karakter per baris (18 untuk
  bahasa Jepang, Mandarin dan Korea) dan dua baris per cue. Teks yang lebih panjang dipecah
  menjadi beberapa cue yang membagi waktu cue asli menurut jumlah karakternya. Pemotongan
  diutamakan setelah tanda baca, lalu di spasi dekat tengah; kata tidak pernah dipotong.
  Dengan --translate dalam run yang sama Ollama menerima cue utuh; untuk track yang sudah
  tersimpan Ollama menerjemahkan cue hasil pecahan satu per satu, dan --force menghindarinya.
  Saat track asli dibuang seperti ini, track terjemahan video itu dihapus dan penanda
  kosong .thumbnails\<hash>.orig.skip dibuat. File <hash>.id.vtt atau <hash>.en.vtt
  buatan Anda sendiri ikut terhapus. Run berikutnya melewati video itu, juga dengan model
  atau bahasa lain. sub --force mentranskripsi ulang dan menghapus penanda bila track
  barunya disimpan; untuk mengulang satu video, hapus file penandanya. Penanda berisi teks
  "no language" berasal dari pemeriksaan bahasa dan hanya menghentikan run yang harus
  mendeteksi bahasa (lihat DETEKSI BAHASA). Run yang gagal atau
  dihentikan tidak membuat penanda. Menghapus file .orig.vtt juga tidak membuat penanda:
  run berikutnya mentranskripsi video itu lagi.
  Bila hanya track terjemahan yang dibuang, track asli tetap ada dan penanda
  .thumbnails\<hash>.<kode>.skip (misalnya .en.skip) membuat run berikutnya tidak
  menerjemahkannya lagi. --force, menghapus file itu, atau track asli yang dibuat ulang
  menghapus penandanya.
  Pembersihan: scan dan restore menghapus audio sementara sisa run sub yang dihentikan,
  serta file .vtt, .skip, dan .partial yang videonya sudah tidak ada di koleksi (juga buatan Anda
  sendiri), hanya bila semua folder terbaca dan minimal satu video ditemukan. Memindahkan
  folder keluar dari koleksi, atau mengganti nama atau memindahkan video yang tidak
  disamarkan, membuat subtitle-nya terhapus pada scan berikutnya; salin dulu bila masih
  diperlukan.
  scan, restore, dan sub tidak bisa berjalan bersamaan dalam satu folder. Masing-masing
  memegang file kunci .thumbnails\sub.lock, dan perintah kedua berhenti dengan pesan
  error tanpa mengubah apa pun: tunggu yang sedang berjalan selesai, atau hentikan dulu.
  File: .thumbnails\<hash>.orig.vtt, .thumbnails\<hash>.en.vtt, .thumbnails\<hash>.id.vtt
  MEMPERBAIKI SATU BAGIAN: Fix Subtitle Part di GUI (sub --fix <hash> --from --to)
  mengulang paling lama 30 detik dari video yang sudah punya .orig.vtt atau .orig.skip.
  Waktu ditulis menit:detik (02:35) atau J:MM:DD; waktu kosong atau salah format, waktu
  selesai yang tidak setelah waktu mulai, dan bagian lebih dari 30 detik ditolak dengan
  pesan. Hanya bagian itu yang diekstrak dan ditranskripsi dengan pengaturan yang sama;
  aturan sampah, tag, frasa panjang, loop, awal cue dan waktu berlaku, aturan noise tidak.
  Semua cue lama yang beririsan dengan bagian itu dihapus, termasuk potongannya di luar
  bagian, jadi pilih bagian yang mencakup seluruh baris yang salah; cue di luar bagian
  tidak berubah kecuali waktunya salah (lihat PEMERIKSAAN WAKTU). Bila tidak ada ucapan,
  cue lama bagian itu dihapus. Bahasa sumber: daftar di GUI, bahasa tetap, bahasa yang
  tersimpan di track, lalu deteksi. Track terjemahan
  tidak diubah. File sementara dihapus juga saat gagal. Tidak ada filter suara: pada
  potongan uji 30 detik, ucapan 15 sampai 25 dB lebih pelan dari normal tertangkap tanpa
  filter, dan filter yang diuji menambah baris karangan.
  MEMBATALKAN PERBAIKAN: sub --undo <hash> mengembalikan track asli dari sebelum --fix
  terakhir video itu, sama persis per byte. Satu langkah per video disimpan di
  .thumbnails\undo\; perbaikan yang gagal atau tidak mengubah apa pun mempertahankan
  langkah lama. Undo ditolak bila track berubah setelah perbaikan atau salinan simpanan
  rusak. sub --redo, --force, dan --refilter mengubah track, jadi Undo ditolak sesudahnya.
  Track terjemahan tidak diubah. Bila file sedang dipakai pemutar atau server HP,
  perintah berakhir dengan error; tutup dulu lalu jalankan sub lagi. Perbaikan atau undo
  yang terputus diselesaikan atau dibuang di awal sub berikutnya. Bila file tidak cocok
  dengan kedua sisi, video itu dibiarkan dengan peringatan: periksa track-nya, lalu hapus
  .thumbnails\undo\<hash>.stage atau <hash>.undo. Perubahan folder di-flush ke drive
  (diuji di NTFS); drive yang menolaknya memberi peringatan, dan mati listrik di tengah
  proses mungkin perlu pemeriksaan manual itu.
  MEMBERSIHKAN TRACK TERSIMPAN: sub --refilter membuang cue tanpa huruf atau angka (seperti
  ...) dari track asli yang sudah tersimpan, tanpa Whisper atau FFmpeg. Jalankan dulu dengan
  --dry-run: semua cue yang akan dibuang ditampilkan dan tidak ada yang ditulis. Aturan
  filter lain tidak dipakai. Byte lainnya tetap sama, termasuk waktu yang salah (diberi
  peringatan), track tanpa cue seperti itu tidak ditulis ulang, dan track yang kehilangan
  semua cue hanya menyisakan header. Track terjemahan tidak diubah, tetapi ditandai usang
  bila track aslinya berubah; terjemahan dari versi lama tanpa sidik jari tidak bisa
  diperiksa. File yang rusak atau terkunci dan video dengan perbaikan atau undo yang belum
  selesai dibiarkan dengan peringatan. Perintah ini tidak punya langkah undo: salin file
  .orig.vtt dari .thumbnails\ sebelum menjalankannya tanpa --dry-run.
  EKSPOR: sub --export srt (atau ass) menulis semua track tersimpan ke subtitles-export\
  dengan folder dan nama asli, misalnya Artis\klip.ja.srt. Namanya tetap nama asli walaupun
  videonya disamarkan; hapus folder itu bila nama harus tetap tersembunyi. Track asli
  memakai bahasanya di nama file, atau orig bila bahasanya tidak diketahui atau sudah dipakai
  terjemahan. Bila dua video hanya berbeda ekstensi, ekstensinya tetap ada di nama
  (klip.mp4.en.srt). File yang sudah ada dan isinya berbeda dipertahankan; --force
  menggantinya. Terjemahan usang ikut diekspor dengan peringatan. Track rusak dan video
  dengan perbaikan atau undo yang belum selesai dilewati, lalu perintah berakhir dengan
  error.
  Pemutar: tombol CC di kontrol pemutar memilih Mati, Asli, atau terjemahan menurut nama
  bahasanya. Berfungsi lewat server HP dan setelah Pilih Folder; halaman yang dibuka
  langsung sebagai file tidak bisa memuat file subtitle.
  MENYALIN WAKTU: menu roda gigi di pemutar punya Salin waktu dan Salin perintah --fix.
  Perintahnya mencakup loop A-B bila aktif (paling lama 30 detik), selain itu 10 detik
  sebelum sampai 10 detik sesudah posisi sekarang. Pakai dengan tombol Paste di Fix
  Subtitle Part, atau di Command Prompt atau PowerShell yang dibuka di folder LocalReel.
  Halaman ini sendiri tidak menjalankan apa pun.

SERVER HP
  Menjalankan server juga membuka katalog di browser PC. Port dipakai lebih dulu sebelum
  Windows bertanya soal firewall, jadi port yang sedang dipakai program lain dilaporkan tanpa
  pertanyaan itu. Stop Server juga berfungsi selama pertanyaan itu terbuka.
  Alamatnya berbentuk http://<alamat PC>:8080/<token>/. Token adalah 4 huruf kecil acak
  yang disimpan di .thumbnails\options.json dan dipakai lagi setiap server dijalankan,
  jadi bookmark tetap berlaku. Permintaan tanpa token mendapat 404. Siapa pun yang
  memegang alamat lengkapnya bisa membuka katalog: jangan dibagikan. Hapus baris "token"
  dari options.json untuk membuat token baru. Setelah 10 permintaan dengan token 4 huruf
  yang salah dalam satu menit, alamat IP itu ditolak (429) sampai menit itu habis, juga
  dengan token yang benar.
  Posisi tonton dan pengaturan halaman disimpan browser per alamat. Bila PC mendapat
  alamat IP lain dari router, riwayat di HP mulai kosong. Atur IP tetap untuk PC di
  router (reservasi DHCP) agar hal ini tidak terjadi.
  HP menyimpan halaman, gambar, dan subtitle, lalu setiap kali bertanya apakah ada yang
  berubah; hanya yang berubah dikirim lagi. Video selalu dikirim. Server melayani paling
  banyak 64 koneksi sekaligus; selebihnya menunggu. Permintaan yang belum lengkap setelah 30
  detik diputus.

HALAMAN KATALOG
  Tombol ID / EN di bilah atas mengganti bahasa halaman. Pilihan disimpan di browser;
  bawaannya mengikuti bahasa browser.
  Cari isi subtitle, di atas daftar video, membuat kotak pencarian juga mencari di dalam
  subtitle. Paling banyak tiga baris yang cocok per video ditampilkan dengan waktu dan
  bahasanya; klik untuk memutar dari situ. Berfungsi juga di halaman yang dibuka langsung
  sebagai file. Frasa yang terbagi di dua cue tidak ditemukan. Setelah mengubah file .vtt
  dengan tangan, jalankan Scan sekali.
  "Lihat" di samping "Pintasan keyboard" pada menu roda gigi pemutar menampilkan tombolnya.

BROWSER YANG DIDUKUNG
  PC      Edge, Chrome, Firefox. Buka localreel-active.html langsung atau lewat
          server HP.
  HP      Chrome Android, Firefox Android, Safari iOS. Hanya lewat server HP.
  Safari di macOS belum diuji.

OPSI PENYAMARAN
  Opsi bisa dikombinasikan bebas, dipisah koma di --disguise, atau "none" untuk tidak
  menyamarkan file baru:
    webm         .webm menjadi <hash>.bin                                  (bawaan)
    mp4          .mp4 menjadi <hash>.bin
    other-video  .mkv .avi .mov .m4v .wmv .flv menjadi <hash>.bin
    audio        .mp3 .opus .ogg .m4a .aac .wav .flac menjadi <hash>.bin
    folders      Subfolder yang berisi file samaran menjadi <hash>
    artist       Folder Artist-main dan subfoldernya menjadi <hash>, foto di
                 dalamnya menjadi <hash>.bin                                (bawaan)
  Opsi terakhir disimpan di .thumbnails\options.json; scan tanpa --disguise memakainya.
  Opsi hanya berlaku untuk file baru: file yang sudah tersamar tetap tersamar sampai
  Restore Original Names dijalankan. File audio disamarkan tetapi tidak tampil di katalog.

PEMBARUAN
  Setiap kali dibuka, LocalReel bertanya sekali ke GitHub di latar belakang
  apakah ada versi baru. Bila PC sedang offline, tidak ada yang ditampilkan. Teks di
  kanan atas menampilkan versi dan tombol "Check for updates" untuk mengecek lagi. Bila
  ada versi baru, tampil "Version X.Y.Z is available" dan tombol "Update". Tekan, lalu:
    Update             Mengunduh localreel.exe dan localreel.html baru, mencocokkannya
                       dengan SHA256SUMS.txt rilis, mengganti kedua file, lalu membuka
                       ulang LocalReel.
    Later              Ditanyakan lagi saat dibuka berikutnya.
    Skip this version  Versi ini tidak ditawarkan lagi. Check for updates tetap
                       menampilkannya.
  Pembaruan ditolak selama ada pekerjaan atau server HP berjalan. Video, video_list.xlsx,
  daftar_video.xlsx, .thumbnails, whisper, README.txt dan LICENSE tidak pernah diubah.
  Sesudah pembaruan, jalankan Scan & Open Catalog sekali agar katalog memakai halaman baru.
  Rilis tanpa SHA256SUMS.txt tidak dipasang; unduh manual dari
  https://github.com/Adriansyah101/localreel/releases

  Whisper: saat dibuka, LocalReel juga membaca versi whisper-cli dan membandingkannya
  dengan rilis whisper.cpp terbaru. GitHub ditanya paling sering sekali dalam 24 jam, atau
  sekali per jam sesudah pengecekan gagal. Bila ada rilis baru, halaman Auto Subtitles
  menampilkan "Whisper X.Y.Z is available"; "Details" untuk membuka halaman rilis atau melewati
  versi itu. "Check for updates" dan localreel sub --check-updates langsung bertanya dan
  menampilkan hasil lengkap. Pengecekan yang gagal tidak pernah berarti Whisper sudah
  terbaru.
  Tombol di kiri Run pada halaman Auto Subtitles bertuliskan "Check Whisper", atau "View
  Whisper Update" setelah pengecekan menemukan rilis baru. "Check Whisper" langsung bertanya
  dan menampilkan hasil lengkap di log; "View Whisper Update" membuka halaman rilis di
  browser. Tombol ini nonaktif selama pengecekan atau pekerjaan
  "Regenerate" berjalan.
  LocalReel tidak pernah mengunduh atau mengganti Whisper maupun model karena pengecekan
  ini. Versi yang tampil adalah versi yang dilaporkan whisper.dll yang dimuat; "Unknown"
  berarti whisper-cli tidak memberi nomor versi.
  LocalReel diuji dengan whisper.cpp b5907 (versi 1.9.6). Untuk memperbarui sendiri,
  cadangkan dulu folder yang berisi whisper-cli.exe, lalu ganti whisper-cli.exe dan semua
  DLL-nya sekaligus dengan file dari satu ZIP. Untuk kembali, pulihkan cadangan itu.

FILE YANG DIBUAT PROGRAM
  .thumbnails\                 Pratinjau, cache, manifest.json (catatan nama asli),
                               manifest.json.bak (versi sebelumnya),
                               options.json (opsi penyamaran terakhir dan token server HP),
                               sub.lock (kunci selama scan, restore dan sub),
                               undo\ (track simpanan per video untuk sub --undo),
                               regen\ (backup subtitle untuk sub --restore-regen),
                               subtitle *.vtt dan penanda *.skip dari Auto Subtitles,
                               *.partial (terjemahan Ollama yang belum selesai),
                               sprite_failures.json (video yang gagal dibuat pratinjaunya),
                               subtitles.js (teks subtitle untuk pencarian),
                               languages.json (bahasa tetap),
                               profiles.json (opsi sub yang disimpan),
                               update_skip.txt (versi yang dipilih lewat Skip this version),
                               whisper_check.json (pengecekan versi Whisper terakhir),
                               update\ (sementara, hanya selama pembaruan)
  whisper\                     whisper-cli, library, dan model yang diunduh
                               sub --setup
  subtitles-export\            File subtitle dari sub --export
  localreel-active.html        Katalog yang dibuka di browser
  localreel-active-*.html      Halaman katalog lama, disimpan bila ada nama yang tidak diketahui
  localreel.exe.old,           Versi sebelumnya setelah pembaruan, dihapus saat
  localreel.html.old           program dibuka berikutnya

PENTING
  - Nama asli file dan folder yang disamarkan tercatat di .thumbnails\manifest.json.
    Saat memindah atau menyalin koleksi, selalu ikutkan folder .thumbnails. Bila ragu,
    jalankan Restore Original Names dulu sebelum memindah.
  - Scan juga menempelkan catatan berisi nama asli pada setiap file dan folder samaran
    (alternate data stream NTFS; isi dan waktu file tetap sama). Bila manifest.json hilang,
    Scan dan Restore membaca kembali nama asli dari catatan ini. Ini salinan kedua, bukan
    backup: catatan hilang bila file disalin ke FAT32 atau exFAT (kebanyakan flashdisk dan
    kartu memori) atau ke cloud. Catatan ini juga bukan pengaman: siapa pun yang bisa
    membuka file bisa membacanya.
  - Bila manifest.json hilang atau kosong dan ada file samaran tanpa catatan, Scan dan
    Restore berhenti tanpa mengubah apa pun dan menjelaskan apa yang harus dilakukan. Bila
    hanya sebagian nama yang tidak diketahui, keduanya tetap berjalan, menampilkan
    jumlahnya, dan lebih dulu menyimpan halaman katalog lama sebagai
    localreel-active-<tanggal>-<jam>.html, karena nama itu mungkin masih tercantum di sana.
    Perintah sub yang menulis halaman katalog memeriksa hal yang sama sebelum mulai.
  - Nama baru dihapus dari manifest.json setelah Restore Original Names memulihkannya. Nama
    file yang tidak ditemukan tetap disimpan, dengan peringatan. Bila ada folder yang tidak
    terbaca, tidak ada yang disamarkan atau dipulihkan dan manifest.json tidak diubah. Bila
    manifest.json rusak, salin manifest.json.bak untuk menggantikannya.
  - Folder "src" dan folder berawalan titik tidak diproses. Folder "_backup_asli" tidak
    diganti namanya. Folder "Artist-main" hanya disamarkan lewat opsi artist.
  - Penyamaran menyembunyikan nama dari penelusuran sekilas, bukan enkripsi. Isi file tidak
    diubah, manifest.json dan localreel-active.html menyimpan nama asli, dan nama
    pratinjau diturunkan dari path asli.

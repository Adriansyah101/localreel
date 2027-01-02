# LocalReel

Offline catalog for a local video collection. One small program scans the collection folder, builds hover previews with FFmpeg, and writes a single HTML page that plays the videos in the browser. The page also works over the local network for phones.

[Petunjuk dalam Bahasa Indonesia](src/README.txt) (bagian "LOCALREEL - PETUNJUK").

## Features

- Catalog page with search (also in subtitle text), filters, artist pages, watch history and an ID / EN interface.
- 15-frame sprite previews built with FFmpeg (optional; without FFmpeg the page makes one still image per video in the browser, through `localreel serve` or after Pick Folder).
- Title and artist data from `video_list.xlsx` (optional; the older name `daftar_video.xlsx` is still read when `video_list.xlsx` is absent).
- Phone server with HTTP Range support for seeking.
- Optional file and folder name disguising, reversible with `restore`.
- Optional auto-subtitles (`localreel sub`) with whisper.cpp: automatic language detection, translation to English through Whisper or to other languages through a local Ollama model. Runs only on PCs that pass the hardware check.

## Release contents

Download the zip from the Releases page and copy its files into the main folder of the collection:

| File | Purpose |
| --- | --- |
| `localreel.exe` | Windows 10 1803+ / Windows 11, GUI and CLI |
| `localreel.html` | Page template, required, keep the name |
| `video_list.xlsx` | Sample title catalog |
| `LICENSE` | MIT license |
| `README.txt` | Full instructions (EN and ID) |
| `SHA256SUMS.txt` | SHA-256 of every file above, read by the update check |

FFmpeg is not bundled. Put `ffmpeg` and `ffprobe` next to the program or on `PATH` (`winget install Gyan.FFmpeg`).

## Usage

```
localreel scan [--disguise webm,mp4,other-video,audio,folders,artist | none] [--jobs 1|2]
localreel scan --dry-run [--disguise LIST]
localreel serve [--port 8080]
localreel restore
localreel sub [--model MODEL] [--lang auto|CODE] [--translate CODE] [--ollama-model NAME] [--force]
              [--auto-fallback] [--outdated] [--profile NAME]
localreel sub --fix ID --from MM:SS --to MM:SS [--model MODEL] [--lang auto|CODE]
localreel sub --undo ID
localreel sub --redo ID --lang auto|CODE [--model MODEL] [--translate CODE] [--ollama-model NAME] [--auto-fallback]
localreel sub --languages
localreel sub --export srt|ass [--force]
localreel sub --save-profile NAME OPTIONS
localreel sub --profiles
localreel sub --delete-profile NAME
localreel sub --refilter [--dry-run]
localreel sub --regenerate outdated|all [--model MODEL] [--lang auto|CODE] [--dry-run | --yes [--expect SHA-256]]
localreel sub --recover
localreel sub --restore-regen ID
localreel sub --check
localreel sub --check-updates
localreel sub --setup [--model MODEL] [--yes]
localreel components [--latest]
localreel --version
```

On Windows, double-clicking `localreel.exe` opens the GUI with the same actions. `scan` writes `localreel-active.html` and opens it. While a job runs, the Run button becomes `Stop`, which ends the job together with every program it started (FFmpeg, `whisper-cli`, `curl`); closing the window during a job does the same after a confirmation.

- **Dry run:** `scan --dry-run` lists every file and folder that a scan would rename, as `old name -> new name`, with the totals. It writes nothing and opens no browser. `Preview`, to the left of Run on the Scan page, does the same with the checked options.
- **Previews:** `scan` makes the previews of two videos at the same time; `--jobs 1` makes them one by one. The progress is saved after every 5 previews, so a stopped scan goes on from about there.
- **Failed previews:** when FFmpeg made no preview of a video in 3 scans, later scans skip that video until the video or FFmpeg changes, and show how many were skipped.
- **Locked page:** `scan` and `restore` first check that `localreel-active.html` can be replaced. When another program keeps it locked, or it is read-only, they stop before any file gets another name.
- **Keyboard:** in the GUI, `Tab` and `Shift+Tab` move through the controls and a frame shows the current one. `Enter` or `Space` uses it; on the list of actions they press Run. The arrow keys choose an action, a model or the language to translate to.

### Excel columns

The catalog is `video_list.xlsx` in the collection folder; when it is absent, `daftar_video.xlsx` is read instead. Row 1 holds the column names, data starts at row 2. The column names are Indonesian and fixed: `No`, `Folder`, `Judul` (title, required), `Judul Asli` (original title), `Artis` (artist). A row matches a video when the file name without extension equals `Judul` or `Judul Asli`; upper and lower case, spaces and punctuation are ignored. The subfolder named in `Folder` is searched first, then the other folders, where a file name that contains a `Judul Asli` of 6 or more letters and digits also matches.

## Supported browsers

| Device | Browsers | How |
| --- | --- | --- |
| PC | Edge, Chrome, Firefox | Open `localreel-active.html` directly or through `localreel serve` |
| Phone | Android Chrome, Firefox for Android, iOS Safari | Only through `localreel serve` |

Safari on macOS is not tested.

## Phone server and privacy

- `localreel serve` opens the catalog in the browser on the PC and listens on all network interfaces. Every URL lives under a random token of 4 lowercase letters: `http://<PC address>:8080/<token>/` (for example `/abcd/`). Requests without it get 404. The token is stored in `.thumbnails/options.json` and reused, so bookmarks keep working; delete the `token` line to issue a new one.
- Anyone with the full URL can open the catalog, which lists every original title.
- Watch positions and settings are stored in the browser per origin. If the PC gets a new IP address, the phone starts with an empty history. A DHCP reservation for the PC in the router avoids this.
- After 10 requests with a wrong 4-letter token within a minute, an IP address gets `429 Too Many Requests` until that minute is over, also with the right token.
- On Windows the first start asks for admin rights to add a firewall rule for the port; the network must use the Private profile. The port is taken first, so a port that another program uses is reported without that question. Stop also works while the question is open.
- The browser keeps the page, pictures and subtitles and asks the server each time whether they changed (`ETag`); only changed ones are sent again. Videos are always sent.
- The server handles up to 64 connections at the same time; more have to wait. A request that has not arrived completely after 30 seconds is closed.

## Updates

- At every start the GUI asks the GitHub API once for the latest release (`releases/latest`, at most about 5 s, in the background). Nothing is shown when the check fails. The top right shows the version and the button `Check for updates`, which checks again and reports errors in the output box. When a newer version exists it shows `Version X.Y.Z is available` and the button `Update`, which offers Update, Later and Skip this version (stored in `.thumbnails/update_skip.txt`; a manual check still shows that version).
- An update downloads only `localreel.exe` and `localreel.html` into `.thumbnails/update/`, follows at most 3 HTTPS redirects to `github.com`, `api.github.com`, `objects.githubusercontent.com` or `release-assets.githubusercontent.com`, refuses files over 16 MiB, checks both files against the release's `SHA256SUMS.txt` and runs the new program with `--version` before it touches the installed files. A release without `SHA256SUMS.txt` is not installed.
- The installed files are renamed to `.old` and the new ones moved in; any failure puts the old files back. The `.old` files are removed at the next start. Videos, `video_list.xlsx`, `daftar_video.xlsx`, `.thumbnails`, `whisper`, `README.txt` and `LICENSE` are not touched. Run Scan & Open Catalog once afterwards so the catalog uses the new page.
- An update is refused while a GUI job or the server runs, or while another scan, restore or sub holds `.thumbnails/sub.lock`. Only `User-Agent: LocalReel-Updater` is sent; no other data. Without a token the GitHub API allows 60 requests per hour per IP address.

### Whisper version

LocalReel also tells when whisper.cpp has a newer release. It only compares and links to the [release page](https://github.com/ggml-org/whisper.cpp/releases); it never downloads or replaces `whisper-cli`, its DLLs or a model because of this check.

- At start the GUI runs `whisper-cli --version` when `whisper-cli` is in the `whisper` folder or on `PATH`, and stops it after 10 s without an answer. The answer must be exactly `whisper.cpp version: X.Y.Z` or `X.Y.Z-dev`; anything else counts as `Unknown`. whisper.cpp versions before 1.8.7 have no `--version`.
- The number comes from the `whisper.dll` that was loaded, so it does not prove that `whisper-cli.exe` and the other DLLs belong to it. The check therefore also compares `whisper-cli.exe`, `whisper.dll`, `ggml.dll`, `ggml-base.dll` and the `ggml-cpu-*.dll` files with the b5907 packages that setup installs, by size and CRC-32, and `ggml-cuda.dll` by size. The NVIDIA libraries are not compared. For any other build LocalReel says that it cannot tell whether the files belong together.
- The newest version is the tag of `releases/latest` of `ggml-org/whisper.cpp` on the GitHub API, fetched with the same limits as the LocalReel update. The automatic check asks at most once in 24 hours after a good answer and once an hour after a failed one; the times are in `.thumbnails/whisper_check.json`. In between it compares with the saved version. A failed check, HTTP 403 or 429 and a tag that is not a version number (such as `b4938`) are never treated as up to date.
- When a newer release exists, the Auto Subtitles page shows `Whisper X.Y.Z is available`; its button `Details` offers Open release page, Later and Skip this version. The automatic check shows nothing else, unless it has a warning, for example when `.thumbnails/whisper_check.json` is damaged or cannot be written; the warning then opens the log. `Check for updates` and `localreel sub --check-updates` always ask GitHub and print the full result. `--check-updates` ends with exit code 0 when both versions could be compared and 1 when not. `sub --check` shows the installed version without using the internet.
- The button to the left of Run on the Auto Subtitles page says `Check Whisper`, or `View Whisper Update` once a check has found a newer release. `Check Whisper` always asks GitHub and prints the full result in the log. `View Whisper Update` opens the release page in the browser. The button is disabled while a check or a job of `Regenerate` runs.
- LocalReel was tested with b5907, which reports version 1.9.6. To update by hand, back up the folder that holds `whisper-cli.exe`, then replace `whisper-cli.exe` and all its DLLs together with the files of one ZIP (see Manual setup). To go back, restore the backup, or remove `whisper-cli.exe` and its DLLs from the `whisper` folder and run setup again; setup installs b5907 only when no `whisper-cli` is on `PATH`.

### Components

The `Components` page of the GUI and `localreel components` show what LocalReel uses on this PC: whisper.cpp, the Whisper models, the CUDA libraries, FFmpeg with ffprobe, and Ollama, which is optional. Each row gives the installed version and links to its release page.

- `Check latest versions`, or `localreel components --latest`, asks GitHub for the newest release of whisper.cpp, FFmpeg (Gyan build) and Ollama. It runs only when you press it. Models have no version number and the CUDA libraries come with whisper.cpp, so neither is checked.
- Nothing is installed or replaced from here. Setup always uses the pinned whisper.cpp b5907 and checks each download by SHA-256; a newer version is not tested with LocalReel.
- Without internet the page says so and everything else keeps working. `components --latest` then ends with exit code 1.

## Auto-subtitles (optional)

`localreel sub` writes WebVTT subtitles for every video. Whisper, Ollama and their models are not bundled; like FFmpeg they are external programs that LocalReel only calls.

Hardware check (`localreel sub --check` prints it; the GUI shows the reason on the Auto Subtitles page when it fails):

| Mode | Requirement |
| --- | --- |
| GPU | NVIDIA GPU with at least 3500 MB VRAM (read with `nvidia-smi`), 8 GB RAM (7680 MB reported) and a CUDA build of `whisper-cli` (a `ggml-cuda` library next to it or in the sibling `lib` folder) |
| CPU-only | 8 GB RAM (7680 MB reported) and at least 8 CPU threads |

When `nvidia-smi` cannot be run, ends with an error, does not answer within 10 seconds or reports no valid VRAM size, `sub` prints the reason and does not use the GPU. When it is not on `PATH`, which is normal on a PC without an NVIDIA GPU, `sub` treats the PC as one without that GPU and gives no warning; `sub --check` then shows `not detected (nvidia-smi not found on PATH)`. With a CPU build of `whisper-cli` the CPU-only limits apply, also on a PC with an NVIDIA GPU. Before `whisper-cli` is installed, GPU mode needs a driver that the CUDA build of the setup supports.

Any other PC gets `Hardware does not meet minimum requirements for auto-subtitles` and nothing is started or downloaded.

PCs with several NVIDIA GPUs have not been tested. `sub` reads only the GPU with the most total VRAM and uses its values for the hardware check, the model list, the driver check and the free VRAM warning. It does not tell `whisper-cli` which GPU to use, so `whisper-cli` may run on another one with less VRAM, and those checks may then not apply.

Whisper models (`--model`, or the radio buttons in the GUI, which lists only the models this PC can run and marks each one `ready` or shows the size of its download):

| `--model` | File | Size | PC needs | Translates to English |
| --- | --- | --- | --- | --- |
| `small` | `ggml-small.bin` | 465.0 MB | the hardware check only | yes |
| `medium` | `ggml-medium-q5_0.bin` | 514.2 MB | 3500 MB VRAM in GPU mode, or 15360 MB RAM and 8 CPU threads | yes |
| `large-v3` | `ggml-large-v3-q5_0.bin` | 1031.1 MB | 4000 MB VRAM in GPU mode, or 15360 MB RAM and 8 CPU threads | yes |
| `large-v3-turbo` | `ggml-large-v3-turbo-q5_0.bin` | 547.4 MB | 3800 MB VRAM in GPU mode, or 15360 MB RAM and 8 CPU threads | no |

- The RAM limits apply to the size Windows reports: a 16 GB PC reports about 15550 MB, so in CPU-only mode it can run all four models.
- A model that fits only the RAM limit runs on the CPU, also in GPU mode.
- A model counts as `ready` when its download file has the pinned size, or when another quantization of the same model is present (for example `ggml-large-v3.bin` or `ggml-large-v3-q8_0.bin`); the smallest such file is then used.
- `sub --model NAME` uses exactly that file and stops with an error when it is missing or the PC is below the limit. The GUI always passes `--model` for these four and preselects the model that `sub` uses without `--model`, or the largest one this PC can run when none is downloaded.
- `large-v3` is picked without `--model` only when no other model file is present: on a 4 GB GPU it fills about 3.5 GB of VRAM and takes about 1.7 times as long as `large-v3-turbo`.
- `large-v3-turbo` was not trained to translate: `--translate en` with it is refused, and translation to English does not go through Ollama, so it needs `small` or `medium` as well (`localreel sub --setup --model small`). Translation to other languages through Ollama works with every model. Setup says so before it downloads `large-v3-turbo`.
- Subtitles made with another model are kept; add `--force` to rebuild them.

Automatic setup: `localreel sub --setup`, or the `Setup` button in the status box at the top of the Auto Subtitles page. It is there when the PC passes the check but `whisper-cli` or the chosen model is missing; `Run` is off until then. It downloads into `whisper/` in the collection folder:

| Item | Source | Size |
| --- | --- | --- |
| whisper.cpp b5907, CUDA 12.4 build (Windows, GPU mode, NVIDIA driver 551.61 or newer) | GitHub `ggml-org/whisper.cpp` releases | 701.5 MB |
| whisper.cpp b5907, CPU build (Windows otherwise, or when the CUDA build fails) | same | 8.7 MB |
| The model chosen with `--model`, even when another model is present; without it the recommended one, only when there is no model yet | Hugging Face `ggerganov/whisper.cpp` | see above |

- The recommended model is the last one in the model table that this PC can run, so `large-v3-turbo` where it fits. `sub --check` marks it and the GUI names it above the model list.
- The plan with sizes and URLs is printed first and the download starts only after `y` (`--yes` skips the question; the GUI asks in a dialog instead).
- Downloads use the system `curl` (HTTPS only) and `tar`, show progress, resume after an interruption (run `--setup` again) and are checked against a pinned size and SHA-256.
- Only `whisper-cli.exe` and the libraries listed under Manual setup are extracted; the archive is deleted afterwards. When one of them is missing from the archive, setup names it, installs nothing from that archive and tries the CPU build if the CUDA build was the one that failed. A tool or model that is already present is not downloaded again.
- The Windows builds need the Microsoft Visual C++ Redistributable (x64); setup reports when it is missing.
- Ollama is not installed by setup. It only prints the `ollama pull` command for the recommended model.

Manual setup:

1. Create a `whisper` folder in the collection folder.
2. Put `whisper-cli.exe` in it, or on `PATH`. From the [whisper.cpp releases](https://github.com/ggml-org/whisper.cpp/releases), copy these files from `whisper-bin-win-cuda-*-x64.zip` (NVIDIA GPU) or `whisper-bin-x64.zip` (CPU) into `whisper\`: `whisper-cli.exe`, `whisper.dll`, `ggml.dll`, `ggml-base.dll` and every `ggml-cpu-*.dll`; for the GPU also `ggml-cuda.dll`, `cudart64_12.dll`, `cublas64_12.dll` and `cublasLt64_12.dll`. The list was tested with b5907 (CUDA 12.4); another release can need other files.
3. Put a multilingual model `ggml-*.bin` from [huggingface.co/ggerganov/whisper.cpp](https://huggingface.co/ggerganov/whisper.cpp) in `whisper/`, for example `ggml-small.bin` (4 GB GPU or CPU-only) or `ggml-large-v3-turbo.bin` (larger GPU). Without `--model` the largest file present that this PC can run is used (for `--translate en` the largest one that is not a turbo model); a `large-v3` file only when there is no other. English-only models (`*.en.bin`) are skipped because they cannot detect the language.
4. Only for translation to a language other than English: install [Ollama](https://ollama.com), run `ollama pull qwen2.5:3b` (GPU with up to 4500 MB VRAM, or CPU-only) or `ollama pull qwen2.5:7b` (more VRAM), and keep Ollama running. `--ollama-model NAME` selects another installed model.

How it works: FFmpeg extracts a temporary 16 kHz mono WAV, the spoken language is decided from samples of it (see Language detection), `whisper-cli` writes the original track, and the WAV is deleted afterwards. `--translate en` runs a second Whisper pass in translate mode. Any other code (for example `--translate id`) sends each cue text to Ollama at `127.0.0.1:11434` and keeps the timestamps (long cues are split afterwards, see below). `--lang CODE` skips detection, accepts only codes that Whisper knows and applies to every video of the run that has no pinned language (see Language per video); the GUI sets it with the `Source language` list. Detection can still pick a wrong language when a video has little speech, and the subtitles are then wrong as well. `--force` rebuilds existing files; the GUI has no such option, but `Redo video` rebuilds one video. Whenever the original track is rebuilt, the old translations of that video are deleted and only the language chosen for this run is made again. An old translation into that language stays until Ollama has finished the new one.

When Ollama fails on a line, `sub` tries that line again after 1 and after 4 seconds, but not when Ollama refuses the request or does not answer for 10 minutes. When the line still fails, the video is listed as failed and the lines translated so far are kept in `.thumbnails/<hash>.<code>.partial`. The next run with the same Ollama model goes on from there.

Language detection: with `Auto-detect` the language comes from the speech in several places of the video, not only from its first 30 seconds.
- `sub` takes 3 to 5 samples of up to 30 seconds, or 1 or 2 when the video is shorter than 3 minutes, from places where the sound rises and falls like speech. Where a sample holds no speech or its language is unclear, one more sample is taken from the same section of the video.
- A language is chosen when it has more than 60% of the speech time found in all samples. A sample with less than 1 second of speech is not counted. Speech that Whisper assigns to a language with a confidence below 0.5 counts as unclear, so it lowers the share of every language.
- When no language has more than 60%, the video is listed as failed, the log shows the shares, and saved subtitles stay as they are. Choose the language with `--lang`, or for one video with `sub --redo ID --lang CODE`.
- When no sample holds speech, no language is guessed and no subtitles are made. The log lists these videos and asks for the language. Later runs with `Auto-detect` skip them without checking again; a run with a chosen or pinned language processes them as usual. A video that already has subtitles keeps them and is listed as failed.
- `--redo ID --lang auto` uses the same check, and so do `--fix` and `--regenerate` when no language is given, pinned or saved.

Language per video: the log shows the language of every new track and where it came from: `(detected)`, `(from --lang)` or `(pinned)`. The track keeps it in its `Language:` header. `localreel sub --languages` lists the ID, track language, pinned language, translations and Whisper version status of every video, and the GUI shows the track language and the pinned language for the video picked under `Fix Subtitle Part`. A track without that header is listed as `unknown` and is not rewritten.
- To correct one video, run `localreel sub --redo ID --lang CODE`, or pick the video and the language under `Fix Subtitle Part` and press `Redo video`. Only that video is transcribed again. Its subtitles are replaced, fixed parts included, its translations are deleted (`--translate` makes one again), and `sub --undo` cannot bring the old track back.
- The language is then pinned: later runs use it for this video. Pins are kept in `.thumbnails/languages.json`. A redo that fails changes no pin. `--redo ID --lang auto`, or `Auto-detect` with `Redo video`, removes the pin and detects the language again.
- Order: the language given for exactly this video (`--redo`, or `--lang` with `--fix`), then the pin, then for `--fix` the language saved in the track, then `--lang` of a run over all videos, then detection. `--fix` never changes a pin or the language of the track.
- When `languages.json` is damaged, `sub` stops with an error instead of ignoring the pins.

Outdated translations: `sub --languages` marks a translation `(outdated)` when its original track changed after it was made, and `(unchecked)` when it carries no fingerprint of its original, as in older versions. A normal run keeps both. `localreel sub --translate CODE --outdated` makes only the missing and the outdated translations into `CODE` again; unchecked ones stay. When a new translation fails, the outdated one stays.

Whisper version: a new track holds a block `NOTE LocalReel-Whisper-Version: X.Y.Z` below its header, with the version of the local Whisper that made it. A translation through Ollama copies the block of its original track. Players, the catalog search and exports ignore it. Tracks made by an older version are not changed and stay without it.
- The block is left out, and the log gives the reason, when `whisper-cli` reports no `X.Y.Z` version or a `-dev` build, when `whisper-cli` did not load the `whisper.dll` next to it or LocalReel could not see which one it loaded, and when one of the two files changed during the run. LocalReel compares their path, size and modification time.
- A fix keeps the block as it is, or its absence; a fix of a video marked as no speech writes the version of that run. When the part of the file before the first cue holds a damaged, second or misplaced block, `--fix` stops before it changes anything. The same words in a cue or its identifier, or after the first cue, are ignored. Correct or delete the damaged line, then fix the part again; that edit makes the translations of the video outdated.
- `sub --languages` compares the block with the local Whisper, number by number, so `1.9.6` is older than `1.10.0`. The `Whisper` column shows `Current`, `Outdated` or `Newer` with the version of the track, and `Legacy` for a track without the block. `Unknown` means that the track or its video cannot be read, the block is damaged, or the local version is not a plain `X.Y.Z`; a warning gives the reason. Videos marked as no speech or without subtitles show `-`.
- `sub --regenerate outdated --dry-run` counts the tracks per status and lists the `Outdated` ones; `all` lists the `Legacy` ones too. For each it also shows unchecked translations and the last recorded fix; earlier fixes are not recorded. It also shows the model and the source languages that a run would use. It changes no file, and ends with exit code 1 when a file could not be read. `--regenerate` cannot be saved in a profile or used with `--profile`.
- Without `--dry-run` those tracks are made again. The same list is shown with the model, the source languages and the backup folder, and the run starts only after `y` in a terminal; `--yes` skips the question. It needs a local Whisper with a plain `X.Y.Z` version, and is not started when the model or FFmpeg is missing. The source language is `--lang`, else the pinned language, else the language of the old track.
- When a run can start, the last line of the dry run is `[PLAN]` with a SHA-256. Otherwise it is `No plan` with the reason: no candidates, an interrupted change, a missing model or FFmpeg, or a local Whisper without a plain `X.Y.Z` version.
- `--regenerate ... --yes --expect SHA-256` runs only that plan. Under the lock of the run, and before any file changes, the plan is computed again. When it differs, or a change was interrupted, nothing is done and the exit code is 3; run the dry run again. Exit code 3 has no other meaning. The scope and the options `--model` and `--lang` must be given again.
- The plan holds the scope, the number of tracks per status and of unreadable ones, the Whisper version, `whisper-cli.exe` and `whisper.dll` (file ID, size, time, SHA-256), the model (name, drive and file ID, size, time), and per video its ID, path, status, version, source language, file ID, size and time, and the SHA-256 of its tracks and undo step. The model is not hashed. Of each video eight parts of 256 KB are hashed. A change inside the same model file, or between those parts of the same video file, that also keeps the size and the time is not noticed. Other DLLs and FFmpeg are not in the plan.
- First every video in the list gets a verified backup in `.thumbnails/regen/`. When one backup fails, no Whisper run is started and no track is changed. Then the videos are transcribed one by one, and only `.orig.vtt` is replaced: translations stay and become outdated, or stay unchecked, and the undo step of an old fix no longer fits the new track.
- The old track stays, and the video is listed as failed, when Whisper fails, when the result is empty, noise or not valid, or when it is not certain which Whisper made it. Right before each Whisper run, and again before its result is used, the model, `whisper-cli.exe`, `whisper.dll`, the video and its subtitles are compared with their state at the start. The run stops when the model or Whisper changed, or when a replacement could not be finished. When only the video or its subtitles changed, that video is skipped, or listed as failed if Whisper had already run, and the next one follows. The changed files are kept and the exit code is 1. The last lines give the result and the backup ID of each video. A stopped run is continued with the same command, because finished videos are `Current`.
- `sub --restore-regen ID` puts all subtitle files of a video back to its newest backup in `.thumbnails/regen/`, byte for byte: the original track, the translations and the undo step of the last fix. Files of that video that the backup does not hold, such as a newer translation, are deleted. The undo step then fits its track again. `--regenerate` makes these backups. They are not deleted automatically; a folder there with a `batch` file is one backup and can be deleted by hand when it is no longer needed.
- The newest backup is checked completely first and its ID is printed. When it is damaged or incomplete, nothing is changed and no older one is used. To use an older one, move the folder of the damaged one out of `.thumbnails/regen/`.
- In the GUI, `Regenerate` next to the source language on the Auto Subtitles page does the same with the model and source language chosen there. It first runs the dry run for `outdated` in the background, then shows the installed Whisper version, the number of tracks per status, the candidates with an unchecked translation or a recorded fix, the model, the languages and the backup folder. Cancel is the default. `Include Legacy...` and `Only Outdated...` run the dry run again for the other scope. `Make Again` runs exactly the plan of the last dry run through `--yes --expect`. When something changed in between, nothing is done and the GUI asks to scan again.
- When no run can start, the GUI shows the reason of the dry run. When a change was interrupted it offers `Recover Now`, which runs only `sub --recover`. While one of these jobs runs, the other actions and the Whisper checks are disabled.
- Stop ends the run and `whisper-cli`, waits until every program of the run has ended, then looks for an interrupted change and offers `Recover Now` when there is one. Closing the window waits in the same way. Videos that were finished before keep their new subtitles. The last message lists the video IDs with their backup IDs.
- After a dry run in the GUI, the Fix Subtitle Part page shows for a listed video which Whisper version made its subtitles and which one is installed, until the next job starts.
- `sub --recover` only finishes or undoes interrupted changes: fix, undo, restore and regeneration. It transcribes nothing and takes no other option. It ends with exit code 1 when a video needs a manual check; until then a dry run gives no `[PLAN]`.
- A regeneration or restore of a video stopped halfway, also by a crash, is finished at the start of the next `sub`, `sub --recover`, `sub --fix`, `sub --undo`, `sub --refilter`, `sub --regenerate` or `sub --restore-regen`. When its new files are damaged, the old ones are put back. When both are damaged, or a file was changed in between, the video is left alone with a warning and everything is kept. Check the tracks, then delete `.thumbnails/regen/<hash>.tx` to release the video; `--restore-regen` can then be run again. The next command deletes the copies of that change.

Profiles: `localreel sub --save-profile NAME OPTIONS` saves `--model`, `--lang`, `--translate`, `--ollama-model`, `--auto-fallback` and `--outdated` under a name, for example `localreel sub --save-profile anime --model medium --lang ja --translate en`. `localreel sub --profile anime` uses them.
- Options typed next to `--profile` win over the saved ones. `--force` cannot be saved, because every run with that profile would rebuild all subtitles.
- `sub --profiles` lists the profiles and `sub --delete-profile NAME` deletes one. A name has up to 32 characters of `a-z`, `0-9`, `-` and `_`.
- Profiles are kept in `.thumbnails/profiles.json`. When that file is damaged, every command with a profile stops with an error; other runs are not affected. The GUI has no profiles.

Progress: a run over all videos first prints how many of them need work, and after each batch `[PROGRESS] Video N/M` with the estimated time left. The estimate is the time spent so far multiplied by the length of video still to do divided by the length already done. Lengths come from the last scan; a video that was never scanned counts as an average one until its audio is extracted. The first estimate appears when the first video of the first batch is done, and it includes the time to load the model, so it is too high at first. When videos failed, the run ends with a list of their IDs, original names and reasons.

Times: a run ends with a `[TIME]` line with the number of videos, the length of the extracted audio and the milliseconds spent. `total_ms` is the time from the first video to the end of the subtitle work, without the hardware check and the catalog update. `extract_ms` is FFmpeg, `whisper_ms` is `whisper-cli` including loading the model, failed runs and repeated runs, `post_ms` is reading the result, the filters and saving, and `ollama_ms` appears only when Ollama translated. Failed steps count like successful ones. The parts add up to less than the total, because small steps and the wait for an answer in the console are not in any of them. `sub --fix` prints the same line for its part.

Batches: in GPU mode `sub` hands several videos to one `whisper-cli` run, so the model is loaded once. A batch holds up to 16 videos and up to 64 MiB of temporary WAV (about 35 minutes of audio); a longer video, one with less than half a second of audio, and every video in CPU-only mode get a run of their own. With `--translate en` the translation pass is batched too, per source language.
- The subtitles of a video are saved as soon as the result of the next video in the batch is there, and those of the last one at the end. After Stop, or closing the window, the next run starts only the videos again that were not saved.
- Some results are saved only when the whole batch is finished: with `--force`, and for a video that already has subtitle files.
- When `whisper-cli` reports an error or a result is missing or unreadable, the results that were already saved stay and each other video of the batch is run on its own, so one bad video does not affect the others.

GPU memory: before a run `sub` reads the free VRAM with `nvidia-smi` (`sub --check` shows it) and warns when it is less than the model uses plus 384 MB: 1113 MB for `small`, 1221 MB for `large-v3-turbo`, 1579 MB for `medium` and 2847 MB for `large-v3`, measured with the files in the table above on an RTX 3050 Ti. Other files of these models are not checked. The run starts anyway, because Windows can move the memory of other programs out of VRAM.
- When CUDA reports that it is out of memory, `sub` asks once per run whether to continue with `large-v3-turbo`, or `medium` with `--translate en`, provided that model needs less VRAM, is downloaded and suits this PC. `--auto-fallback` continues without asking; it does not go with `--fix`, where the question is asked in the console.
- The GUI cannot answer the question: the videos that ran out of memory are counted as failed, and the log names the model to choose.
- The new model is used for the rest of the run. Out of memory with that model too, or no lighter model, fails the video. Any other `whisper-cli` error is reported with its exit code and never changes the model.

Repeated lines: `whisper-cli` runs with `-mc 0` (no previous text as prompt), because with that context Whisper can repeat one line through silence or noise and lose the speech after it. Garbage cues are removed: one character making up 60% or more of the letters (from 4 letters on), or repeating 5 times in a row; spaces, punctuation and digits are not counted, so `1000` and `...` stay. The 60% rule leaves out vocal lines such as `See? See?` or `Mmm-hmm.` and Chinese, Japanese and Korean characters, where only the 5-in-a-row rule applies. Cues made only of tags such as `[BLANK_AUDIO]`, `[ Silence ]` or `*music*` are removed; descriptions in parentheses such as `(music)` stay. A cue of 5 words or fewer that lasts 20 seconds or more is removed, unless it is in parentheses, `(...)` or fullwidth, or repeats one syllable (`Oh, oh, oh`); two words of which the second comes 15 seconds or more after the first are removed even then. A short phrase also stays when it is spoken in the last 5 seconds of its cue and the first word of the next cue follows within 2 seconds, because Whisper can start a real line in the silence before it. In scripts without spaces, 3 characters count as one word. Loops are then shortened (see below). All of these rules apply to the original and the translated track. Two kinds of cues can stay in a saved track but count as non-speech for the next rule: cues that only repeat one syllable, except the vocal lines the 60% rule leaves out, and the third and later copies in a row of a short cue (up to 40 bytes). A track of 10 cues or more in which 75% or more are removed or non-speech is treated as noise (no speech, or a wrongly detected language) and is not saved, and neither is a track with no cue left; with `--force` the old file is deleted.

Loops: Whisper can repeat the same text many times over music or noise. People repeat themselves too, so a repeat is removed only when several signs agree; otherwise it stays.
- Across cues, a loop is a pattern of 1 to 4 cues that comes back without a break with the same text (case and surrounding punctuation ignored). The longest cue of the pattern sets how many rounds are needed: 3 from 8 words on, 6 for 4 to 7 words, 8 for 2 or 3 words, and 12 for a single word. In scripts without spaces, 3 characters count as one word.
- The cues must also last equally long in every round, within 20 ms, with at most 2 seconds between two cues. A pattern of several cues with fewer than 6 rounds must be faster than people speak (more than 30 letters per second).
- The first round stays and the others are removed. The log names the cues, the times and the number of rounds, and for 3 or more rounds that were kept the reason. A copy of the cue before it that has no duration is always removed.
- Inside one cue, a phrase said 3 times in a row (8 words or more), 6 times (4 to 7 words) or 12 times (2 or 3 words) is cut after its first round, provided punctuation shows where that round ends. A single repeated word inside a cue is never cut, and neither is text in a script without spaces.

Cue start: Whisper often shows a line before it is spoken. When `whisper-cli` supports word timing (`--dtw`, included in the build that setup installs), a cue starts at its first word instead, but is not made shorter than 1 second for that. A cue whose first word comes after its own end moves to that word and ends at the next cue at the latest. When the next cue leaves less than 0.2 seconds there, the cue uses the free time before the next cue instead, if there is any. No cue starts earlier than Whisper set it. The Whisper pass of `--translate en` has no word timing and keeps its own times.

Time check: before new subtitles are written, the times of all cues are checked. Every cue must end after it starts, start no earlier than the cue before it, not overlap that cue, and end within the audio of the video.
- An end after the end of the audio, or after the start of the next cue, is set to that point. A cue without duration gets up to 1 second when at least 0.2 seconds are free.
- A cue that starts after the end of the audio, ends before it starts, is out of order, or has no duration and no room is removed. The log names every repaired or removed cue with the reason, then the totals.
- When a wrong time is still left, nothing is written and the video is listed as failed. `--regenerate` also refuses a result in which Whisper gave a cue that ends before it starts or starts before the cue in front of it; the old track then stays.
- `--fix` checks the new cues against the part, and the old cues of the track except for the length of the audio. A wrong time outside the part is therefore repaired or removed as well.
- `--undo`, `--restore-regen` and `--refilter`, and the recovery of an interrupted regeneration or restore, never change a time, because their files must stay byte for byte. They only warn about the first wrong time.

Gaps: a track can have a long gap although people speak there. With `large-v3` and whisper.cpp 1.9.6 this was seen when a 30-second window ended with a single closing timestamp: whisper.cpp then skips the rest of that window (`single_timestamp_ending` in its source). LocalReel does not fill such gaps by itself. Try `--fix` on the gap, and when it finds nothing, start the part a few seconds earlier or later or use another model; listen to the result, because Whisper can also invent a line there. Or add the missing cues to the `.orig.vtt` file by hand and run Scan once.

Long lines: after these rules, the noise decision and the time check, cue text is laid out for the screen. A line holds up to 42 characters, or 18 Japanese, Chinese or Korean ones, and a cue up to two lines. Longer text becomes several cues in a row that share the time of the original cue by their number of characters. Breaks go after the end of a sentence or other punctuation first, then at a space near the middle; words are never cut, and text in parentheses stays together where it fits. Japanese and Chinese, which have no spaces, can break between characters. A single word longer than a line stays whole. With `--translate` in the same run, Ollama gets the cues before the split. For a track saved earlier it translates the split cues one by one; `--force` avoids that.

Videos without speech: when the original track is discarded this way, `sub` deletes every translated track of that video, such as `<hash>.id.vtt` or `<hash>.en.vtt`, including ones you made yourself, and writes an empty marker `.thumbnails/<hash>.orig.skip`. Later runs skip the video, also with another `--model` or `--lang`. `--force` transcribes it again and removes the marker if the new track is kept; deleting the marker file does the same for one video. A marker that holds the text `no language` comes from the language check and only stops runs that would have to detect the language (see Language detection). A failed or stopped run writes no marker. Deleting an `.orig.vtt` file creates no marker either, so the next run transcribes that video again. When only a translated track is discarded, the original stays and `.thumbnails/<hash>.<code>.skip` (for example `<hash>.en.skip`) keeps later runs from translating it again; `--force`, deleting that file or a rebuilt original track removes it.

Fixing one part: `Fix Subtitle Part` in the GUI transcribes up to 30 seconds of one video again, for a line that was missed or came out wrong. Pick the video (the list holds the videos that already have an `.orig.vtt` or `.orig.skip`), type the start and end as shown in the player (`02:35` and `02:55`, or `1:02:35` past one hour), pick a model that is `ready` and press `Fix This Part`. The GUI runs `localreel sub --fix ID --from 02:35 --to 02:55 --model MODEL`, where `ID` is the `<hash>` below. The times are checked before anything starts: empty or malformed times, an end that is not after the start, and parts longer than 30 seconds are refused with a message.
- FFmpeg extracts only that part, and `whisper-cli` runs on it with the same settings as a full run, word timing included. The rules for garbage, tags, long short phrases, loops, cue start and times apply to the new cues; the noise rule does not, because a part this short holds too few cues for it.
- Every old cue that overlaps the part is removed, also the piece of it outside the part, and the new cues are inserted with their times moved to the part. Pick a part that covers the whole wrong line. Cues outside the part stay unchanged, unless the time check finds a wrong time there. When Whisper finds no speech in the part, its old cues are removed and nothing is added, which also clears a line Whisper invented over music.
- The source language is the one in `Source language`, else the pinned one, else the language saved in the track, else detection. Translated tracks of the video are not changed; delete one and run Auto Subtitles with that target to rebuild it.
- A part that leaves the track without any cue turns it into the `.orig.skip` marker. A part that starts after the end of the video is refused. The temporary WAV, VTT and JSON files are deleted also when the fix fails.
- No sound filter is applied. On 30-second test parts with speech 15 to 25 dB quieter than normal, also under quiet music, `small`, `medium` and `large-v3-turbo` found every line without a filter; `loudnorm`, `dynaudnorm` and `speechnorm` found nothing more and added invented lines over music, noise or silence.

Undoing a fix: `localreel sub --undo ID` puts back the original track, byte for byte, from before the last `--fix` of that video, or the `.orig.skip` marker if there was no track. It needs neither Whisper nor FFmpeg and takes no other option.
- One undo step is kept per video, in `.thumbnails/undo/<hash>.snap`. A new fix replaces it only after that fix is complete; a fix that fails or gives the same subtitles keeps the old one. Undo removes it, so a second Undo reports that there is nothing to undo. Translated tracks are not changed.
- Undo is refused when the track changed after the fix, for example through `sub --force`, `sub --redo`, `sub --refilter` or by hand, and when the saved copy is damaged. Nothing is changed then.
- When a file cannot be replaced or deleted, for example because the player or the phone server is reading it, the command ends with an error instead of `[DONE]`. A fix or undo stopped halfway, also by a crash, is finished or discarded at the start of the next `sub`, `sub --fix` or `sub --undo`.
- When the files on disk match neither side of an interrupted fix or undo, that video is left alone with a warning, `sub` counts it as failed and continues with the others. Check the track, then delete `.thumbnails/undo/<hash>.stage` or `<hash>.undo` to release the video.
- File contents and folder changes are flushed to the drive at every step. The folder flush was tested on NTFS; a drive that refuses it gives a warning, and a power failure in the middle of a fix or undo may then need the manual check above.

Cleaning saved tracks: `localreel sub --refilter` removes cues without any letter or digit, such as `...` or `♪♪`, from the original tracks that are already saved, for example ones made by an older version. It does not run Whisper or FFmpeg. Run `localreel sub --refilter --dry-run` first: it lists the ID, time and text of every cue that would go and writes nothing.
- The other filter rules are not applied, because they judge a cue with the times and neighbours it had before it was saved.
- Everything else in the file stays byte for byte, wrong times included (they give a warning), and a track without such a cue is not written. A second run finds nothing more. A track that loses all its cues stays as a file with only its header.
- Translated tracks are not changed. When their original changed, they are listed as outdated through the fingerprint they already carry; a translation without one cannot be checked.
- A damaged or locked file, or a video with an unfinished fix or undo, is left alone with a warning, and the command ends with an error after the other tracks. There is no undo step for this command, so copy the `.orig.vtt` files from `.thumbnails/` before you run it without `--dry-run`.

Exporting: `localreel sub --export srt` or `--export ass` writes every saved track to `subtitles-export/` in the collection folder, with the original folders and names: `Artist/clip.webm` gives `Artist/clip.ja.srt` and `Artist/clip.en.srt`. The tracks in `.thumbnails/` are not changed.
- The files carry the original names also for disguised videos. Delete the folder when the names must stay hidden.
- The original track gets its language in the name, or `orig` when the track has none or a translation already uses that language. When two videos in one folder differ only in their extension, the extension stays in the name (`clip.mp4.en.srt`).
- A file that is already there and differs, for example because you edited it, is kept; `--force` replaces it. Export does not delete old files.
- Outdated translations are exported with a warning. Damaged tracks, and videos with an unfinished fix or undo, are skipped with a warning, and the command ends with an error after the others.
- ASS files use one fixed style (Arial, white with a black outline).

Files: `.thumbnails/<hash>.orig.vtt`, `.thumbnails/<hash>.en.vtt`, `.thumbnails/<hash>.id.vtt`, where `<hash>` is the same name as the preview `.dat`. Every finished `sub` run rebuilds `localreel-active.html` from the files present; after Stop or after deleting a track by hand, the next `sub` or `scan` updates it.

Cleanup: `scan` and `restore` delete temporary audio left by a stopped `sub` run. They also delete `.vtt`, `.skip` and `.partial` files in `.thumbnails/` whose video is no longer in the collection, including subtitles you made yourself, but only when every folder could be read and at least one video was found. Moving a folder out of the collection, or renaming or moving a video that is not disguised, therefore removes its subtitles at the next scan; copy them first if you need them. `scan`, `restore` and `sub` cannot run at the same time in one folder. Each holds the lock file `.thumbnails/sub.lock`, and a second one stops with an error and changes nothing: wait for the running one to finish, or stop it.

Player: a CC button appears in the player controls for videos with subtitles and opens a menu (`Off`, `Original (Japanese)`, `English`, `Indonesian`, ...). It works through `localreel serve` and after Pick Folder. A page opened directly as a file cannot load subtitle files; use Pick Folder or the server.

Keyboard shortcuts: `Show` next to `Keyboard shortcuts` in the gear menu of the player lists its keys.

Copying a time: the gear menu of the player has `Copy time` (for example `02:35`) and `Copy --fix command`, which copies `.\localreel.exe sub --fix ID --from MM:SS --to MM:SS` for the video being played. The part is the A-B loop when it is on, otherwise 10 seconds before to 10 seconds after the current position; a loop over 30 seconds is refused. Paste the command with `Paste` under `Fix Subtitle Part`, or run it in Command Prompt or PowerShell opened in the LocalReel folder. The page runs nothing itself. A video without an original track has no command to copy.

Searching subtitle text: turn on `Search subtitle text` above the videos, then type in the search box. Titles are still searched; videos with matching lines show up to three of them with their time and language, and clicking a line opens the player there. This also works in a page opened directly as a file. Upper and lower case do not matter; a phrase that runs over two cues is not found. The text is kept in `.thumbnails/subtitles.js`, which `scan` and `sub` rebuild; the page loads it at the first search. After editing a `.vtt` file by hand run Scan once.

## Disguising is not encryption

Disguising renames files to `<hash>.bin` and folders to `<hash>` so names do not show up in a casual look at the folder. File contents are not changed. The original names are kept in `.thumbnails/manifest.json` and in `localreel-active.html`, and preview file names are an unsalted hash of the original path, so anyone who can guess a file name can confirm it is in the collection. Always copy the `.thumbnails` folder together with the collection.

An entry in `manifest.json` is removed only when Restore Original Names has given the file or folder its name back. Entries whose file is not found, for example because a folder was moved away, stay and are counted in a warning. When a folder cannot be read, `scan` disguises nothing, `restore` restores nothing, and `manifest.json` is left unchanged. Before every rewrite the previous version is saved as `.thumbnails/manifest.json.bak`; if `manifest.json` is damaged, copy that file over it.

`scan` also attaches a small note with the original name, path and type to every disguised file and folder (the NTFS alternate data stream `:localreel`). File contents and modification times stay the same, and restoring a name removes its note. When `manifest.json` is missing or does not list a file, `scan` and `restore` read the names back from these notes. A note that does not match the disguised name is ignored.

The first scan also writes these notes for files that an older version disguised. This happens once. In a test with 3,000 files the whole first scan took about 5 seconds on an SSD and 102 seconds on a hard disk. From 250 files and folders on, `scan` prints `[PROGRESS] Original names saved` lines meanwhile.

- `manifest.json` stays the main record. The notes are a second copy, not a backup: they are lost when the files are copied to FAT32 or exFAT (most USB sticks and memory cards), to cloud storage, or through most archives and network devices. A drive that cannot keep notes, or a read-only file, only gives a warning.
- The notes are not protection. Anyone with access to the files can read them, for example with `dir /r` and `more`.

When disguised files have neither an entry in `manifest.json` nor a usable note, and `manifest.json` is missing or empty, `scan` and `restore` stop, change nothing and say what to do. When other names are known, they go on, give the number of unknown files, and first save the old page as `localreel-active-YYYYMMDD-HHMMSS.html`, because it may still show the original names. The `sub` commands that write the catalog page check this in the same way before they start.

## Building

Windows (Visual Studio Build Tools with the C++ x64 component):

```
src\build.bat
```

It writes `localreel.exe` to the repository root. `src\release.bat` copies `localreel.exe`, the template, `LICENSE`, `README.txt` and `src/sample_video_list.xlsx` (as `video_list.xlsx`) into `release/`. `release.bat` stops when `localreel.exe --version` does not match `LOCALREEL_VERSION` in `src/version.hpp`, and writes `release/SHA256SUMS.txt` (`<hash>  <name>`, LF, checkable with `sha256sum -c`). Upload every file of `release/` as a separate asset of the GitHub release, without renaming them; the updater looks the files up by name. `node src/lint.js` lints the page script with oxlint (fetched through npx).

`powershell -ExecutionPolicy Bypass -File tests\run.ps1` builds the program in a temporary folder and tests it there on made-up files. It needs no FFmpeg, Whisper or Ollama, because small stand-in programs take their place, and it opens no browser and no window. `-Old FOLDER`, a folder with the v1.1.1 sources, adds the compatibility tests.

## License

[MIT](LICENSE)

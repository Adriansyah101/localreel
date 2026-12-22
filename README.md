# LocalReel

Offline catalog for a local video collection. One small program scans the collection folder, builds hover previews with FFmpeg, and writes a single HTML page that plays the videos in the browser. The page also works over the local network for phones.

[Petunjuk dalam Bahasa Indonesia](src/README.txt) (bagian "LOCALREEL - PETUNJUK").

## Features

- Catalog page with search, filters, artist pages, watch history and an ID / EN interface.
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
| `localreel` | Linux, glibc 2.38+ (Ubuntu 24.04, Debian 13) |
| `localreel.html` | Page template, required, keep the name |
| `video_list.xlsx` | Sample title catalog |
| `LICENSE` | MIT license |
| `README.txt` | Full instructions (EN and ID) |
| `SHA256SUMS.txt` | SHA-256 of every file above, read by the update check |

FFmpeg is not bundled. Put `ffmpeg` and `ffprobe` next to the program or on `PATH` (Windows: `winget install Gyan.FFmpeg`). On Linux, reading `.xlsx` needs `unzip` or `python3`.

## Usage

```
localreel scan [--disguise webm,mp4,other-video,audio,folders,artist | none]
localreel serve [--port 8080]
localreel restore
localreel sub [--model MODEL] [--lang auto|CODE] [--translate CODE] [--ollama-model NAME] [--force]
localreel sub --fix ID --from MM:SS --to MM:SS [--model MODEL] [--lang auto|CODE]
localreel sub --check
localreel sub --setup [--model MODEL] [--yes]
localreel --version
```

On Windows, double-clicking `localreel.exe` opens the GUI with the same actions. `scan` writes `localreel-active.html` and opens it. While a job runs, the Run button becomes `Stop`, which ends the job together with every program it started (FFmpeg, `whisper-cli`, `curl`); closing the window during a job does the same after a confirmation.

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
- On Windows the first start asks for admin rights to add a firewall rule for the port; the network must use the Private profile.

## Updates

- Windows: at every start the GUI asks the GitHub API once for the latest release (`releases/latest`, at most about 5 s, in the background). Nothing is shown when the check fails. The text at the top right shows the version and `Check for updates`; clicking it checks again and reports errors in the output box. When a newer version exists the text becomes `Version X.Y.Z is available` followed by `Update`, which offers Update, Later and Skip this version (stored in `.thumbnails/update_skip.txt`; a manual check still shows that version).
- Linux: menu option `[4] Check for Updates` (x86_64 builds only) asks before installing; start the program again afterwards. The program folder must be writable by the current user.
- An update downloads only `localreel.exe` (or `localreel`) and `localreel.html` into `.thumbnails/update/`, follows at most 3 HTTPS redirects to `github.com`, `api.github.com`, `objects.githubusercontent.com` or `release-assets.githubusercontent.com`, refuses files over 16 MiB, checks both files against the release's `SHA256SUMS.txt` and runs the new program with `--version` before it touches the installed files. A release without `SHA256SUMS.txt` is not installed.
- The installed files are renamed to `.old` and the new ones moved in; any failure puts the old files back. Windows keeps the `.old` files until the next start, Linux removes them at once. Videos, `video_list.xlsx`, `daftar_video.xlsx`, `.thumbnails`, `whisper`, `README.txt` and `LICENSE` are not touched. Run Scan & Open Catalog once afterwards so the catalog uses the new page.
- An update is refused while a GUI job or the server runs, or while another scan, restore or sub holds `.thumbnails/sub.lock`. Only `User-Agent: LocalReel-Updater` is sent; no other data. Without a token the GitHub API allows 60 requests per hour per IP address.

## Auto-subtitles (optional)

`localreel sub` writes WebVTT subtitles for every video. Whisper, Ollama and their models are not bundled; like FFmpeg they are external programs that LocalReel only calls.

Hardware check (`localreel sub --check` prints it; the GUI shows `Unavailable` when it fails):

| Mode | Requirement |
| --- | --- |
| GPU | NVIDIA GPU with at least 3500 MB VRAM (read with `nvidia-smi`), 8 GB RAM (7680 MB reported) and a CUDA build of `whisper-cli` (a `ggml-cuda` library next to it or in the sibling `lib` folder) |
| CPU-only | 8 GB RAM (7680 MB reported) and at least 8 CPU threads |

With a CPU build of `whisper-cli` the CPU-only limits apply, also on a PC with an NVIDIA GPU. Before `whisper-cli` is installed, GPU mode needs a driver that the CUDA build of the setup supports.

Any other PC gets `Hardware does not meet minimum requirements for auto-subtitles` and nothing is started or downloaded.

Whisper models (`--model`, or the radio buttons in the GUI, which lists only the models this PC can run and marks each one `ready` or `not downloaded`):

| `--model` | File | Size | PC needs | Translates to English |
| --- | --- | --- | --- | --- |
| `small` | `ggml-small.bin` | 465.0 MB | the hardware check only | yes |
| `medium` | `ggml-medium-q5_0.bin` | 514.2 MB | 3500 MB VRAM in GPU mode, or 15360 MB RAM and 8 CPU threads | yes |
| `large-v3` | `ggml-large-v3-q5_0.bin` | 1031.1 MB | 4000 MB VRAM in GPU mode, or 15360 MB RAM and 8 CPU threads | yes |
| `large-v3-turbo` | `ggml-large-v3-turbo-q5_0.bin` | 547.4 MB | 3800 MB VRAM in GPU mode, or 15360 MB RAM and 8 CPU threads | no |

- The RAM limits apply to the size Windows or Linux reports: a 16 GB PC reports about 15550 MB, so in CPU-only mode it can run all four models.
- A model that fits only the RAM limit runs on the CPU, also in GPU mode.
- A model counts as `ready` when its download file has the pinned size, or when another quantization of the same model is present (for example `ggml-large-v3.bin` or `ggml-large-v3-q8_0.bin`); the smallest such file is then used.
- `sub --model NAME` uses exactly that file and stops with an error when it is missing or the PC is below the limit. The GUI always passes `--model` for these four and preselects the model that `sub` uses without `--model`, or the largest one this PC can run when none is downloaded.
- `large-v3` is picked without `--model` only when no other model file is present: on a 4 GB GPU it fills about 3.5 GB of VRAM and takes about 1.7 times as long as `large-v3-turbo`.
- `large-v3-turbo` was not trained to translate: `--translate en` with it is refused. Translation through Ollama works with every model.
- Subtitles made with another model are kept; add `--force` to rebuild them.

Automatic setup: `localreel sub --setup`, or the `Setup` button in the GUI when the PC passes the check but `whisper-cli` or the chosen model is missing. It downloads into `whisper/` in the collection folder:

| Item | Source | Size |
| --- | --- | --- |
| whisper.cpp b5907, CUDA 12.4 build (Windows, GPU mode, NVIDIA driver 551.61 or newer) | GitHub `ggml-org/whisper.cpp` releases | 701.5 MB |
| whisper.cpp b5907, CPU build (Windows otherwise, or when the CUDA build fails) | same | 8.7 MB |
| whisper.cpp b5907, CPU build (Linux x64) | same | 9.9 MB |
| The model chosen with `--model`, even when another model is present; without it `ggml-small.bin`, only when there is no model yet | Hugging Face `ggerganov/whisper.cpp` | see above |

- The plan with sizes and URLs is printed first and the download starts only after `y` (`--yes` skips the question; the GUI asks in a dialog instead).
- Downloads use the system `curl` (HTTPS only) and `tar`, show progress, resume after an interruption (run `--setup` again) and are checked against a pinned size and SHA-256.
- Only `whisper-cli` and its libraries (`.dll` on Windows, `lib*.so*` on Linux) are extracted; the archive is deleted afterwards. A tool or model that is already present is not downloaded again.
- The Windows builds need the Microsoft Visual C++ Redistributable (x64); setup reports when it is missing.
- Ollama is not installed by setup. It only prints the `ollama pull` command for the recommended model.

Manual setup:

1. Create a `whisper` folder in the collection folder.
2. Put `whisper-cli` in it, or on `PATH`. Windows: from the [whisper.cpp releases](https://github.com/ggml-org/whisper.cpp/releases), copy `whisper-cli.exe` and every `.dll` file from `whisper-bin-win-cuda-*-x64.zip` (NVIDIA GPU) or `whisper-bin-x64.zip` (CPU) into `whisper\`. Linux: install a whisper.cpp build that provides `whisper-cli` on `PATH`.
3. Put a multilingual model `ggml-*.bin` from [huggingface.co/ggerganov/whisper.cpp](https://huggingface.co/ggerganov/whisper.cpp) in `whisper/`, for example `ggml-small.bin` (4 GB GPU or CPU-only) or `ggml-large-v3-turbo.bin` (larger GPU). Without `--model` the largest file present that this PC can run is used (for `--translate en` the largest one that is not a turbo model); a `large-v3` file only when there is no other. English-only models (`*.en.bin`) are skipped because they cannot detect the language.
4. Only for translation to a language other than English: install [Ollama](https://ollama.com), run `ollama pull qwen2.5:3b` (GPU with up to 4500 MB VRAM, or CPU-only) or `ollama pull qwen2.5:7b` (more VRAM), and keep Ollama running. `--ollama-model NAME` selects another installed model.

How it works: FFmpeg extracts a temporary 16 kHz mono WAV, `whisper-cli` detects the language and writes the original track, and the WAV is deleted afterwards. `--translate en` runs a second Whisper pass in translate mode. Any other code (for example `--translate id`) sends each cue text to Ollama at `127.0.0.1:11434` and keeps the timestamps (long cues are split afterwards, see below). `--lang CODE` skips detection, accepts only codes that Whisper knows and applies to every video of the run; the GUI sets it with the `Source language` list. Detection can pick a wrong language when a video has little speech, and the subtitles are then wrong as well. `--force` rebuilds existing files; the GUI has no such option, so delete the `.orig.vtt` of a video to redo it there. Whenever the original track is rebuilt, the old translations of that video are deleted and only the language chosen for this run is made again.

Repeated lines: `whisper-cli` runs with `-mc 0` (no previous text as prompt), because with that context Whisper can repeat one line through silence or noise and lose the speech after it. Garbage cues are removed: one character making up 60% or more of the letters (from 4 letters on), or repeating 5 times in a row; spaces, punctuation and digits are not counted, so `1000` and `...` stay. The 60% rule leaves out vocal lines such as `See? See?` or `Mmm-hmm.` and Chinese, Japanese and Korean characters, where only the 5-in-a-row rule applies. Cues made only of tags such as `[BLANK_AUDIO]`, `[ Silence ]` or `*music*` are removed; descriptions in parentheses such as `(music)` stay. A cue of 5 words or fewer that lasts 20 seconds or more is removed, unless it is in parentheses, `(...)` or fullwidth, or repeats one syllable (`Oh, oh, oh`); in scripts without spaces, 3 characters count as one word. When the same short cue (up to 40 bytes, case and surrounding punctuation ignored) then appears more than twice in a row, the third and later copies are removed. All of these rules apply to the original and the translated track. Cues that only repeat one syllable stay in a saved track but count as non-speech for the next rule, except the vocal lines the 60% rule leaves out. A track of 10 cues or more in which 75% or more are removed or non-speech is treated as noise (no speech, or a wrongly detected language) and is not saved, and neither is a track with no cue left; with `--force` the old file is deleted.

Long lines: after these rules, and after the noise decision, cue text is laid out for the screen. A line holds up to 42 characters, or 18 Japanese, Chinese or Korean ones, and a cue up to two lines. Longer text becomes several cues in a row that share the time of the original cue by their number of characters. Breaks go after the end of a sentence or other punctuation first, then at a space near the middle; words are never cut, and text in parentheses stays together where it fits. Japanese and Chinese, which have no spaces, can break between characters. A single word longer than a line stays whole. With `--translate` in the same run, Ollama gets the cues before the split. For a track saved earlier it translates the split cues one by one; `--force` avoids that.

Videos without speech: when the original track is discarded this way, `sub` deletes every translated track of that video, such as `<hash>.id.vtt` or `<hash>.en.vtt`, including ones you made yourself, and writes an empty marker `.thumbnails/<hash>.orig.skip`. Later runs skip the video, also with another `--model` or `--lang`. `--force` transcribes it again and removes the marker if the new track is kept; deleting the marker file does the same for one video. A failed or stopped run writes no marker. Deleting an `.orig.vtt` file creates no marker either, so the next run transcribes that video again. When only a translated track is discarded, the original stays and `.thumbnails/<hash>.<code>.skip` (for example `<hash>.en.skip`) keeps later runs from translating it again; `--force`, deleting that file or a rebuilt original track removes it.

Fixing one part: `Fix Subtitle Part` in the GUI transcribes up to 30 seconds of one video again, for a line that was missed or came out wrong. Pick the video (the list holds the videos that already have an `.orig.vtt` or `.orig.skip`), type the start and end as shown in the player (`02:35` and `02:55`, or `1:02:35` past one hour), pick a model that is `ready` and press `Fix This Part`. The GUI runs `localreel sub --fix ID --from 02:35 --to 02:55 --model MODEL`, where `ID` is the `<hash>` below. The times are checked before anything starts: empty or malformed times, an end that is not after the start, and parts longer than 30 seconds are refused with a message.
- FFmpeg extracts only that part, and `whisper-cli` runs on it with the same settings as a full run, word timing included. The rules for garbage, tags, long short phrases and repeats apply to the new cues; the noise rule does not, because a part this short holds too few cues for it.
- Every old cue that overlaps the part is removed, also the piece of it outside the part, and the new cues are inserted with their times moved to the part. Pick a part that covers the whole wrong line. Cues outside the part stay unchanged. When Whisper finds no speech in the part, its old cues are removed and nothing is added, which also clears a line Whisper invented over music.
- The source language is the one in `Source language`, else the language saved in the track, else detection. Translated tracks of the video are not changed; delete one and run Auto Subtitles with that target to rebuild it.
- A part that leaves the track without any cue turns it into the `.orig.skip` marker. A part that starts after the end of the video is refused. The temporary WAV, VTT and JSON files are deleted also when the fix fails.
- No sound filter is applied. On 30-second test parts with speech 15 to 25 dB quieter than normal, also under quiet music, `small`, `medium` and `large-v3-turbo` found every line without a filter; `loudnorm`, `dynaudnorm` and `speechnorm` found nothing more and added invented lines over music, noise or silence.

Files: `.thumbnails/<hash>.orig.vtt`, `.thumbnails/<hash>.en.vtt`, `.thumbnails/<hash>.id.vtt`, where `<hash>` is the same name as the preview `.dat`. Every finished `sub` run rebuilds `localreel-active.html` from the files present; after Stop or after deleting a track by hand, the next `sub` or `scan` updates it.

Cleanup: `scan` and `restore` delete temporary audio left by a stopped `sub` run. They also delete `.vtt` and `.skip` files in `.thumbnails/` whose video is no longer in the collection, including subtitles you made yourself, but only when every folder could be read and at least one video was found. Moving a folder out of the collection, or renaming or moving a video that is not disguised, therefore removes its subtitles at the next scan; copy them first if you need them. `scan`, `restore` and `sub` cannot run at the same time in one folder. Each holds the lock file `.thumbnails/sub.lock`, and a second one stops with an error and changes nothing: wait for the running one to finish, or stop it.

Player: a CC button appears in the player controls for videos with subtitles and opens a menu (`Off`, `Original`, `EN`, `ID`, ...). It works through `localreel serve` and after Pick Folder. A page opened directly as a file cannot load subtitle files; use Pick Folder or the server.

## Disguising is not encryption

Disguising renames files to `<hash>.bin` and folders to `<hash>` so names do not show up in a casual look at the folder. File contents are not changed. The original names are kept in `.thumbnails/manifest.json` and in `localreel-active.html`, and preview file names are an unsalted hash of the original path, so anyone who can guess a file name can confirm it is in the collection. Always copy the `.thumbnails` folder together with the collection.

An entry in `manifest.json` is removed only when Restore Original Names has given the file or folder its name back. Entries whose file is not found, for example because a folder was moved away, stay and are counted in a warning. When a folder cannot be read, `scan` disguises nothing, `restore` restores nothing, and `manifest.json` is left unchanged. Before every rewrite the previous version is saved as `.thumbnails/manifest.json.bak`; if `manifest.json` is damaged, copy that file over it.

## Building

Windows (Visual Studio Build Tools with the C++ x64 component):

```
src\build.bat
```

Linux (GCC with C++20, static libstdc++):

```
sh src/build.sh
```

Both write the binary to the repository root. `src\release.bat` copies the binaries, the template, `LICENSE`, `README.txt` and `src/sample_video_list.xlsx` (as `video_list.xlsx`) into `release/`. `release.bat` stops when `localreel.exe --version` does not match `LOCALREEL_VERSION` in `src/version.hpp`, and writes `release/SHA256SUMS.txt` (`<hash>  <name>`, LF, checkable with `sha256sum -c`). Upload every file of `release/` as a separate asset of the GitHub release, without renaming them; the updater looks the files up by name. `node src/lint.js` lints the page script with oxlint (fetched through npx).

## License

[MIT](LICENSE)

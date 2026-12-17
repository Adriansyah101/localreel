# LocalReel

Offline catalog for a local video collection. One small program scans the collection folder, builds hover previews with FFmpeg, and writes a single HTML page that plays the videos in the browser. The page also works over the local network for phones.

[Petunjuk dalam Bahasa Indonesia](src/README.txt) (bagian "LOCALREEL - PETUNJUK").

## Features

- Catalog page with search, filters, artist pages, watch history and an ID / EN interface.
- 15-frame sprite previews built with FFmpeg (optional; without FFmpeg the page builds previews in the browser).
- Title and artist data from `video_list.xlsx` (optional; the older name `daftar_video.xlsx` is still read when `video_list.xlsx` is absent).
- Phone server with HTTP Range support for seeking.
- Optional file and folder name disguising, reversible with `restore`.

## Release contents

Download the zip from the Releases page and copy its files into the main folder of the collection:

| File | Purpose |
| --- | --- |
| `localreel.exe` | Windows 10 1803+ / Windows 11, GUI and CLI |
| `localreel` | Linux, glibc 2.38+ (Ubuntu 24.04, Debian 13) |
| `localreel.html` | Page template, required, keep the name |
| `video_list.xlsx` | Sample title catalog |
| `README.txt` | Full instructions (EN and ID) |

FFmpeg is not bundled. Put `ffmpeg` and `ffprobe` next to the program or on `PATH` (Windows: `winget install Gyan.FFmpeg`). On Linux, reading `.xlsx` needs `unzip` or `python3`.

## Usage

```
localreel scan [--disguise webm,mp4,other-video,audio,folders,artist | none]
localreel serve [--port 8080]
localreel restore
```

On Windows, double-clicking `localreel.exe` opens the GUI with the same three actions. `scan` writes `localreel-active.html` and opens it.

### Excel columns

The catalog is `video_list.xlsx` in the collection folder; when it is absent, `daftar_video.xlsx` is read instead. Row 1 holds the column names, data starts at row 2. The column names are Indonesian and fixed: `No`, `Folder`, `Judul` (title, required), `Judul Asli` (original title), `Artis` (artist). A row matches a video when the file name without extension equals `Judul` or `Judul Asli` in the subfolder named in `Folder`.

## Supported browsers

| Device | Browsers | How |
| --- | --- | --- |
| PC | Edge, Chrome, Firefox | Open `localreel-active.html` directly or through `localreel serve` |
| Phone | Android Chrome, Firefox for Android, iOS Safari | Only through `localreel serve` |

Safari on macOS is not tested.

## Phone server and privacy

- `localreel serve` listens on all network interfaces. Every URL lives under a random token of 4 lowercase letters: `http://<PC address>:8080/<token>/` (for example `/abcd/`). Requests without it get 404. The token is stored in `.thumbnails/options.json` and reused, so bookmarks keep working; delete the `token` line to issue a new one.
- Anyone with the full URL can open the catalog, which lists every original title.
- Watch positions and settings are stored in the browser per origin. If the PC gets a new IP address, the phone starts with an empty history. A DHCP reservation for the PC in the router avoids this.
- On Windows the first start asks for admin rights to add a firewall rule for the port; the network must use the Private profile.

## Disguising is not encryption

Disguising renames files to `<hash>.bin` and folders to `<hash>` so names do not show up in a casual look at the folder. File contents are not changed. The original names are kept in `.thumbnails/manifest.json` and in `localreel-active.html`, and preview file names are an unsalted hash of the original path, so anyone who can guess a file name can confirm it is in the collection. Always copy the `.thumbnails` folder together with the collection.

## Building

Windows (Visual Studio Build Tools with the C++ x64 component):

```
src\build.bat
```

Linux (GCC with C++20, static libstdc++):

```
sh src/build.sh
```

Both write the binary to the repository root. `src\release.bat` copies the binaries, the template, `README.txt` and `src/sample_video_list.xlsx` (as `video_list.xlsx`) into `release/`. `node src/lint.js` lints the page script with oxlint (fetched through npx).

## License

[MIT](LICENSE)

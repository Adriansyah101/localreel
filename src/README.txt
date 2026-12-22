LOCALREEL - README
(Bahasa Indonesia: lihat bagian PETUNJUK di bawah.)

FOLDER CONTENTS
  localreel.exe         Program for Windows 10 (version 1803 or later) and Windows 11
  localreel             Program for Linux (glibc 2.38 or later, e.g. Ubuntu 24.04, Debian 13)
  localreel.html        Catalog page template (required, do not rename)
  video_list.xlsx       Sample title catalog (optional)
  LICENSE               MIT license
  README.txt            This file
  SHA256SUMS.txt        Checksums of these files, used by the update check

SETUP
  1. Copy localreel.exe (or localreel on Linux) and localreel.html into the main
     folder of the video collection, next to the video subfolders.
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
                               back to .webm and Artist-main.
  - Run Local Phone Server     Opens the catalog from a phone on the same Wi-Fi. The phone
                               address appears in the output box. Press Stop Server to end.
                               On first use Windows asks for admin rights to add a firewall
                               rule; the Wi-Fi network must use the Private profile.
                               See PHONE SERVER below.
  - Restore Original Names     Restores the original names of all disguised files and folders.
  - Auto Subtitles             Optional. Writes subtitles for every video (see AUTO SUBTITLES).
                               Pick one of the Whisper models this PC can run. When
                               whisper-cli or that model is missing, the button shows
                               Setup and downloads them after a confirmation. A PC that
                               fails the check gets Unavailable; the reason is shown.
  - Fix Subtitle Part          Transcribes up to 30 seconds of one video again (see FIXING
                               ONE PART). Pick the video, type the start and end as the
                               player shows them (02:35 and 02:55), press Fix This Part.
  From Command Prompt:
    localreel.exe scan
    localreel.exe scan --disguise webm,mp4,folders,artist
    localreel.exe serve --port 8080
    localreel.exe restore
    localreel.exe sub --check
    localreel.exe sub --setup
    localreel.exe sub --translate en
  If "Windows protected your PC" appears, choose "More info" and then "Run anyway".

USE ON LINUX
  ./localreel                  Text menu (scan uses the last disguise options)
  ./localreel scan [--disguise LIST] | serve [--port 8080] | restore | sub [OPTIONS]
  Reading .xlsx needs unzip or python3.

AUTO SUBTITLES (OPTIONAL)
  localreel sub [--model MODEL] [--lang auto|CODE] [--translate CODE]
                [--ollama-model NAME] [--force]
  localreel sub --fix ID --from MM:SS --to MM:SS [--model MODEL] [--lang auto|CODE]
                               Transcribes up to 30 seconds of one video again.
  localreel sub --check        Shows RAM, CPU threads, NVIDIA GPU, tools and the verdict.
  localreel sub --setup [--model MODEL] [--yes]
                               Downloads whisper-cli and a Whisper model into whisper\.
  Hardware check: 8 GB RAM, and an NVIDIA GPU with 3500 MB VRAM or more and a CUDA build
  of whisper-cli (GPU mode) or 8 CPU threads (CPU-only mode). With a CPU build of
  whisper-cli the CPU-only limits apply, also on a PC with an NVIDIA GPU. Other PCs get
  "Hardware does not meet minimum requirements for auto-subtitles" and nothing is started
  or downloaded. Whisper and Ollama are not bundled.
  MODEL (the GUI lists only those this PC can run, marked ready or not downloaded):
    small           465.0 MB  any PC that passes the check
    medium          514.2 MB  3500 MB VRAM (GPU mode), or 15360 MB RAM and 8 threads
    large-v3       1031.1 MB  4000 MB VRAM (GPU mode), or 15360 MB RAM and 8 threads
    large-v3-turbo  547.4 MB  3800 MB VRAM (GPU mode), or 15360 MB RAM and 8 threads;
                              cannot do --translate en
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
      the CPU build (8.7 MB; 9.9 MB on Linux). The CPU build is the fallback when the
      CUDA build fails. Only whisper-cli and its libraries are extracted.
    - The model chosen with --model from https://huggingface.co/ggerganov/whisper.cpp,
      even when another model is present. Without --model: small, when there is none yet.
    - The sizes and URLs are shown first; the download starts after "y" (--yes skips
      the question). Uses the system curl and tar, shows progress, resumes when run
      again after an interruption, and checks size and SHA-256. Files already present
      are not downloaded again.
    - The Windows builds need the Microsoft Visual C++ Redistributable (x64).
    - Ollama is not installed; setup prints the "ollama pull" command to run.
  Manual setup:
    1. Make a folder named whisper in the collection folder.
    2. whisper-cli: from https://github.com/ggml-org/whisper.cpp/releases copy
       whisper-cli.exe and every .dll from whisper-bin-win-cuda-*-x64.zip (NVIDIA) or
       whisper-bin-x64.zip (CPU) into whisper\. On Linux whisper-cli on PATH also works.
    3. Model: put a multilingual ggml-*.bin from
       https://huggingface.co/ggerganov/whisper.cpp in whisper\, for example
       ggml-small.bin. The largest model file that this PC can run is used; *.en.bin
       models are skipped.
    4. Only for --translate other than en: install Ollama (https://ollama.com), run
       "ollama pull qwen2.5:3b" (up to 4500 MB VRAM or CPU-only) or
       "ollama pull qwen2.5:7b" (more VRAM) and keep Ollama running.
  Each video: FFmpeg extracts a temporary 16 kHz mono WAV (deleted afterwards),
  whisper-cli detects the language and writes the original track. --translate en uses
  Whisper translation; other codes (for example id) translate each line through Ollama
  with the same timestamps. Videos that already have the files are skipped unless
  --force is given. Every finished run rebuilds the catalog from the tracks present; after
  Stop or after deleting a track by hand, the next sub or scan updates it.
  Source language (the list in the GUI, or --lang CODE with a code that Whisper knows)
  skips the detection and applies to every video of the run. Detection can pick a wrong
  language when a video has little speech. The GUI has no --force: delete the .orig.vtt of
  a video to redo it there. Whenever the original track is rebuilt, the old translations
  of that video are deleted and only the language chosen for this run is made again.
  whisper-cli runs with -mc 0 (no previous text as prompt), so it does not repeat one
  line through silence or noise. Garbage cues are removed: one character making up 60%
  or more of the letters (from 4 letters), or repeating 5 times in a row; spaces,
  punctuation and digits are not counted. The 60% rule leaves out vocal lines (See? See?,
  Mmm-hmm.) and Chinese, Japanese and Korean characters, where only the 5-in-a-row rule
  applies. Cues made only of tags such as [BLANK_AUDIO], [ Silence ] or *music* are
  removed; descriptions in parentheses stay. A cue of 5 words or fewer that lasts 20
  seconds or more is removed, unless it is in parentheses or repeats one syllable (Oh, oh,
  oh); in scripts without spaces, 3 characters count as one word. A short line repeated
  more than twice in a row keeps only its first two copies. The rules apply to the
  original and the translated track. Cues that only repeat one syllable stay in a saved
  track but count as non-speech here, except the vocal lines the 60% rule leaves out: a
  track of 10 cues or more with 75% or more of them removed or non-speech is noise (no
  speech, or a wrongly detected language) and is not saved, nor is a track with no cue
  left; sub --force deletes the old file.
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
  if the new track is kept; to retry one video, delete its marker. A failed or stopped
  run writes no marker. Deleting an .orig.vtt file creates no marker: the next run
  transcribes that video again.
  When only a translated track is discarded, the original stays and the marker
  .thumbnails\<hash>.<code>.skip (for example .en.skip) keeps later runs from translating
  it again. --force, deleting that file or a rebuilt original track removes it.
  Cleanup: scan and restore delete temporary audio left by a stopped sub run, and .vtt
  and .skip files whose video is no longer in the collection (also ones you made), but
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
  extracted and transcribed with the same settings; the garbage, tag, long-phrase and
  repeat rules apply, the noise rule does not. Every old cue that overlaps the part is
  removed, also its piece outside the part, so pick a part that covers the whole wrong
  line; cues outside stay unchanged. No speech found removes the old cues of the part.
  Source language: the GUI list, else the language saved in the track, else detection.
  Translated tracks are not changed. Temporary files are deleted also on failure. No
  sound filter is applied: in 30-second test parts, speech 15 to 25 dB quieter than
  normal was found without one, and the filters tested added invented lines.
  Player: the CC button in the player controls picks Off, Original, EN, ID. It works
  through the phone server and after Pick Folder; a page opened directly as a file
  cannot load subtitle files.

PHONE SERVER
  Starting the server also opens the catalog in the browser on the PC.
  The address has the form http://<PC address>:8080/<token>/. The token is 4 random
  lowercase letters saved in .thumbnails\options.json and reused on every start, so
  bookmarks keep working. Requests without the token get 404. Anyone who has the full
  address can open the catalog: do not share it. Delete the "token" line from options.json
  to issue a new token. After 10 requests with a wrong 4-letter token within a minute, an
  IP address is refused (429) until that minute is over, also with the right token.
  Watch positions and page settings are saved in the browser per address. When the PC
  gets a different IP address from the router, the phone starts with an empty history.
  Reserve a fixed IP for the PC in the router (DHCP reservation) to avoid this.

CATALOG PAGE
  The ID / EN buttons in the top bar switch the page language. The choice is saved in
  the browser; by default the page follows the browser language.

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
  Windows: at every start LocalReel asks GitHub once, in the background, whether a newer
  version exists. Nothing is shown when the PC is offline. The text at the top right
  shows the version and "Check for updates"; click it to check again. When a newer
  version exists it reads "Version X.Y.Z is available" and "Update". Click it, then:
    Update             Downloads the new localreel.exe and localreel.html, checks them
                       against SHA256SUMS.txt of the release, replaces the two files and
                       restarts LocalReel.
    Later              Asks again at the next start.
    Skip this version  Stops asking for this version. Check for updates still shows it.
  Linux: choose [4] Check for Updates in the menu and answer y. Start the program again
  afterwards. Your account must be allowed to change the program folder.
  An update is refused while a job or the phone server runs. Videos, video_list.xlsx,
  daftar_video.xlsx, .thumbnails, whisper, README.txt and LICENSE are never changed.
  After an update run Scan & Open Catalog once so the catalog uses the new page.
  A release without SHA256SUMS.txt is not installed; download it by hand from
  https://github.com/Adriansyah101/localreel/releases

FILES CREATED BY THE PROGRAM
  .thumbnails\                 Previews, cache, manifest.json (record of original names),
                               manifest.json.bak (its previous version),
                               options.json (last disguise options and phone server token),
                               sub.lock (lock held by scan, restore and sub; stays on Linux),
                               *.vtt subtitles and *.skip markers from Auto Subtitles,
                               update_skip.txt (version chosen with Skip this version),
                               update\ (temporary, only during an update)
  whisper\                     whisper-cli, its libraries and models downloaded by
                               sub --setup
  localreel-active.html        The catalog opened in the browser
  localreel.exe.old,           The previous version after an update on Windows, removed
  localreel.html.old           at the next start

IMPORTANT
  - The original names of disguised files and folders are recorded only in
    .thumbnails\manifest.json. Always include the .thumbnails folder when moving or copying
    the collection. If in doubt, run Restore Original Names before moving.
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
  localreel             Program untuk Linux (glibc 2.38 ke atas, misalnya Ubuntu 24.04, Debian 13)
  localreel.html        Template halaman katalog (wajib, jangan diganti namanya)
  video_list.xlsx       Contoh format katalog judul (opsional)
  LICENSE               Lisensi MIT
  README.txt            Petunjuk ini
  SHA256SUMS.txt        Checksum file-file ini, dipakai pengecekan pembaruan

PEMASANGAN
  1. Salin localreel.exe (atau localreel di Linux) dan localreel.html ke folder
     utama koleksi video, sejajar dengan subfolder video.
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
                               "Default" kembali ke .webm dan Artist-main.
  - Run Local Phone Server     Membuka katalog dari HP di Wi-Fi yang sama. Alamat untuk HP
                               tampil di kotak output. Tekan Stop Server untuk berhenti.
                               Saat pertama dipakai, Windows meminta izin admin untuk aturan
                               firewall; jaringan Wi-Fi harus berprofil Private.
                               Lihat SERVER HP di bawah.
  - Restore Original Names     Mengembalikan nama asli semua file dan folder yang disamarkan.
  - Auto Subtitles             Opsional. Membuat subtitle untuk semua video (lihat SUBTITLE
                               OTOMATIS). Pilih salah satu model Whisper yang sanggup
                               dijalankan PC ini. Bila whisper-cli atau model itu belum
                               ada, tombol menjadi Setup dan mengunduhnya setelah
                               konfirmasi. PC yang tidak lolos mendapat Unavailable;
                               alasannya ditampilkan.
  - Fix Subtitle Part          Mentranskripsi ulang paling lama 30 detik dari satu video
                               (lihat MEMPERBAIKI SATU BAGIAN). Pilih video, ketik waktu
                               mulai dan selesai seperti di pemutar (02:35 dan 02:55),
                               tekan Fix This Part.
  Dari Command Prompt:
    localreel.exe scan
    localreel.exe scan --disguise webm,mp4,folders,artist
    localreel.exe serve --port 8080
    localreel.exe restore
    localreel.exe sub --check
    localreel.exe sub --setup
    localreel.exe sub --translate en
  Jika muncul peringatan "Windows protected your PC", pilih "More info" lalu "Run anyway".

PEMAKAIAN DI LINUX
  ./localreel                  Menu teks (scan memakai opsi penyamaran terakhir)
  ./localreel scan [--disguise LIST] | serve [--port 8080] | restore | sub [OPSI]
  Membaca .xlsx butuh unzip atau python3.

SUBTITLE OTOMATIS (OPSIONAL)
  localreel sub [--model MODEL] [--lang auto|KODE] [--translate KODE]
                [--ollama-model NAMA] [--force]
  localreel sub --fix ID --from MM:SS --to MM:SS [--model MODEL] [--lang auto|KODE]
                               Mentranskripsi ulang paling lama 30 detik dari satu video.
  localreel sub --check        Menampilkan RAM, thread CPU, GPU NVIDIA, tool, dan hasil cek.
  localreel sub --setup [--model MODEL] [--yes]
                               Mengunduh whisper-cli dan model Whisper ke whisper\.
  Cek spek: RAM 8 GB, dan GPU NVIDIA dengan VRAM 3500 MB ke atas serta whisper-cli build
  CUDA (mode GPU) atau 8 thread CPU (mode CPU saja). Dengan whisper-cli build CPU, batas
  mode CPU yang berlaku, juga di PC dengan GPU NVIDIA. PC lain mendapat pesan "Hardware
  does not meet minimum requirements for auto-subtitles" dan tidak ada proses atau
  unduhan. Whisper dan Ollama tidak dibundel.
  MODEL (GUI hanya menampilkan yang sanggup dijalankan PC ini, bertanda ready atau not
  downloaded):
    small           465.0 MB  semua PC yang lolos cek spek
    medium          514.2 MB  VRAM 3500 MB (mode GPU), atau RAM 15360 MB dan 8 thread
    large-v3       1031.1 MB  VRAM 4000 MB (mode GPU), atau RAM 15360 MB dan 8 thread
    large-v3-turbo  547.4 MB  VRAM 3800 MB (mode GPU), atau RAM 15360 MB dan 8 thread;
                              tidak bisa --translate en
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
      build CPU (8.7 MB; 9.9 MB di Linux). Build CPU menjadi cadangan bila build CUDA
      gagal. Hanya whisper-cli dan library-nya yang diekstrak.
    - Model pilihan --model dari https://huggingface.co/ggerganov/whisper.cpp, walaupun
      model lain sudah ada. Tanpa --model: small, bila belum ada model sama sekali.
    - Ukuran dan URL ditampilkan dulu; unduhan dimulai setelah "y" (--yes melewati
      pertanyaan). Memakai curl dan tar bawaan sistem, menampilkan progres, melanjutkan
      unduhan bila dijalankan lagi setelah terputus, dan memeriksa ukuran serta SHA-256.
      File yang sudah ada tidak diunduh ulang.
    - Build Windows butuh Microsoft Visual C++ Redistributable (x64).
    - Ollama tidak dipasang; setup menampilkan perintah "ollama pull" yang perlu dijalankan.
  Pemasangan manual:
    1. Buat folder bernama whisper di folder koleksi.
    2. whisper-cli: dari https://github.com/ggml-org/whisper.cpp/releases salin
       whisper-cli.exe dan semua file .dll dari whisper-bin-win-cuda-*-x64.zip (NVIDIA)
       atau whisper-bin-x64.zip (CPU) ke whisper\. Di Linux whisper-cli di PATH juga bisa.
    3. Model: taruh ggml-*.bin multibahasa dari
       https://huggingface.co/ggerganov/whisper.cpp di whisper\, misalnya
       ggml-small.bin. File model terbesar yang sanggup dijalankan PC ini yang dipakai;
       model *.en.bin dilewati.
    4. Hanya untuk --translate selain en: pasang Ollama (https://ollama.com), jalankan
       "ollama pull qwen2.5:3b" (VRAM sampai 4500 MB atau mode CPU saja) atau
       "ollama pull qwen2.5:7b" (VRAM lebih besar), dan biarkan Ollama tetap berjalan.
  Tiap video: FFmpeg mengekstrak WAV sementara 16 kHz mono (dihapus setelahnya),
  whisper-cli mendeteksi bahasa dan menulis track asli. --translate en memakai mode
  terjemah Whisper; kode lain (misalnya id) menerjemahkan tiap baris lewat Ollama dengan
  timestamp yang sama. Video yang sudah punya file dilewati kecuali memakai --force.
  Setiap run yang selesai membangun ulang katalog dari track yang ada; setelah Stop atau
  setelah track dihapus manual, sub atau scan berikutnya memperbaruinya.
  Source language (daftar di GUI, atau --lang CODE dengan kode yang dikenal Whisper)
  melewati deteksi bahasa dan berlaku untuk semua video dalam run itu. Deteksi bisa salah
  pada video yang sedikit ucapannya. GUI tidak punya --force: hapus .orig.vtt sebuah video
  untuk mengulangnya dari GUI. Setiap kali track asli dibuat ulang, terjemahan lama video
  itu dihapus dan hanya bahasa yang dipilih pada run itu yang dibuat lagi.
  whisper-cli dijalankan dengan -mc 0 (tanpa teks sebelumnya sebagai prompt) agar tidak
  mengulang satu baris terus di bagian diam atau berisik. Cue sampah dibuang: satu
  karakter mengisi 60% atau lebih dari hurufnya (mulai 4 huruf), atau berulang 5 kali
  berturut-turut; spasi, tanda baca dan angka tidak dihitung. Aturan 60% tidak berlaku
  untuk baris vokal (See? See?, Mmm-hmm.) dan untuk huruf Mandarin, Jepang dan Korea, yang
  hanya memakai aturan 5 kali berturut-turut. Cue yang isinya hanya tag seperti
  [BLANK_AUDIO], [ Silence ] atau *music* dibuang; keterangan dalam tanda kurung (...)
  tetap disimpan. Cue berisi 5 kata atau kurang yang berdurasi 20 detik atau lebih
  dibuang, kecuali isinya dalam tanda kurung atau mengulang satu suku kata (Oh, oh, oh);
  pada aksara tanpa spasi, 3 karakter dihitung satu kata. Baris pendek yang berulang lebih
  dari dua kali berturut-turut hanya disimpan dua kali. Aturan ini berlaku untuk track
  asli maupun terjemahan. Cue yang hanya mengulang satu suku kata tetap disimpan, tetapi
  dihitung sebagai bukan ucapan di sini, kecuali baris vokal yang dikecualikan dari aturan
  60%: track berisi 10 cue atau lebih dengan 75% atau lebih cue dibuang atau bukan ucapan
  dianggap noise (tanpa ucapan, atau bahasa salah terdeteksi) dan tidak disimpan, begitu
  pula track yang tidak tersisa cue-nya; sub --force menghapus file lamanya.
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
  barunya disimpan; untuk mengulang satu video, hapus file penandanya. Run yang gagal atau
  dihentikan tidak membuat penanda. Menghapus file .orig.vtt juga tidak membuat penanda:
  run berikutnya mentranskripsi video itu lagi.
  Bila hanya track terjemahan yang dibuang, track asli tetap ada dan penanda
  .thumbnails\<hash>.<kode>.skip (misalnya .en.skip) membuat run berikutnya tidak
  menerjemahkannya lagi. --force, menghapus file itu, atau track asli yang dibuat ulang
  menghapus penandanya.
  Pembersihan: scan dan restore menghapus audio sementara sisa run sub yang dihentikan,
  serta file .vtt dan .skip yang videonya sudah tidak ada di koleksi (juga buatan Anda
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
  aturan sampah, tag, frasa panjang dan pengulangan berlaku, aturan noise tidak. Semua
  cue lama yang beririsan dengan bagian itu dihapus, termasuk potongannya di luar
  bagian, jadi pilih bagian yang mencakup seluruh baris yang salah; cue di luar bagian
  tidak berubah. Bila tidak ada ucapan, cue lama bagian itu dihapus. Bahasa sumber:
  daftar di GUI, lalu bahasa yang tersimpan di track, lalu deteksi. Track terjemahan
  tidak diubah. File sementara dihapus juga saat gagal. Tidak ada filter suara: pada
  potongan uji 30 detik, ucapan 15 sampai 25 dB lebih pelan dari normal tertangkap tanpa
  filter, dan filter yang diuji menambah baris karangan.
  Pemutar: tombol CC di kontrol pemutar memilih Mati, Asli, EN, ID. Berfungsi lewat
  server HP dan setelah Pilih Folder; halaman yang dibuka langsung sebagai file tidak
  bisa memuat file subtitle.

SERVER HP
  Menjalankan server juga membuka katalog di browser PC.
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

HALAMAN KATALOG
  Tombol ID / EN di bilah atas mengganti bahasa halaman. Pilihan disimpan di browser;
  bawaannya mengikuti bahasa browser.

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
  Windows: setiap kali dibuka, LocalReel bertanya sekali ke GitHub di latar belakang
  apakah ada versi baru. Bila PC sedang offline, tidak ada yang ditampilkan. Teks di
  kanan atas menampilkan versi dan "Check for updates"; klik untuk mengecek lagi. Bila
  ada versi baru, teksnya menjadi "Version X.Y.Z is available" dan "Update". Klik, lalu:
    Update             Mengunduh localreel.exe dan localreel.html baru, mencocokkannya
                       dengan SHA256SUMS.txt rilis, mengganti kedua file, lalu membuka
                       ulang LocalReel.
    Later              Ditanyakan lagi saat dibuka berikutnya.
    Skip this version  Versi ini tidak ditawarkan lagi. Check for updates tetap
                       menampilkannya.
  Linux: pilih [4] Check for Updates di menu lalu jawab y. Jalankan program lagi
  sesudahnya. Akun Anda harus boleh mengubah folder program.
  Pembaruan ditolak selama ada pekerjaan atau server HP berjalan. Video, video_list.xlsx,
  daftar_video.xlsx, .thumbnails, whisper, README.txt dan LICENSE tidak pernah diubah.
  Sesudah pembaruan, jalankan Scan & Open Catalog sekali agar katalog memakai halaman baru.
  Rilis tanpa SHA256SUMS.txt tidak dipasang; unduh manual dari
  https://github.com/Adriansyah101/localreel/releases

FILE YANG DIBUAT PROGRAM
  .thumbnails\                 Pratinjau, cache, manifest.json (catatan nama asli),
                               manifest.json.bak (versi sebelumnya),
                               options.json (opsi penyamaran terakhir dan token server HP),
                               sub.lock (kunci selama scan, restore dan sub; di Linux tetap ada),
                               subtitle *.vtt dan penanda *.skip dari Auto Subtitles,
                               update_skip.txt (versi yang dipilih lewat Skip this version),
                               update\ (sementara, hanya selama pembaruan)
  whisper\                     whisper-cli, library, dan model yang diunduh
                               sub --setup
  localreel-active.html        Katalog yang dibuka di browser
  localreel.exe.old,           Versi sebelumnya setelah pembaruan di Windows, dihapus saat
  localreel.html.old           program dibuka berikutnya

PENTING
  - Nama asli file dan folder yang disamarkan hanya tercatat di .thumbnails\manifest.json.
    Saat memindah atau menyalin koleksi, selalu ikutkan folder .thumbnails. Bila ragu,
    jalankan Restore Original Names dulu sebelum memindah.
  - Nama baru dihapus dari manifest.json setelah Restore Original Names memulihkannya. Nama
    file yang tidak ditemukan tetap disimpan, dengan peringatan. Bila ada folder yang tidak
    terbaca, tidak ada yang disamarkan atau dipulihkan dan manifest.json tidak diubah. Bila
    manifest.json rusak, salin manifest.json.bak untuk menggantikannya.
  - Folder "src" dan folder berawalan titik tidak diproses. Folder "_backup_asli" tidak
    diganti namanya. Folder "Artist-main" hanya disamarkan lewat opsi artist.
  - Penyamaran menyembunyikan nama dari penelusuran sekilas, bukan enkripsi. Isi file tidak
    diubah, manifest.json dan localreel-active.html menyimpan nama asli, dan nama
    pratinjau diturunkan dari path asli.

LOCALREEL - README
(Bahasa Indonesia: lihat bagian PETUNJUK di bawah.)

FOLDER CONTENTS
  localreel.exe         Program for Windows 10 (version 1803 or later) and Windows 11
  localreel             Program for Linux (glibc 2.38 or later, e.g. Ubuntu 24.04, Debian 13)
  localreel.html        Catalog page template (required, do not rename)
  video_list.xlsx       Sample title catalog (optional)
  README.txt            This file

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
                          C = Judul       Title, required. Rows without it are skipped.
                          D = Judul Asli  Original title; when filled, shown as the title.
                          E = Artis       Artist name.
                          A row matches a video when the file name without extension equals
                          Judul or Judul Asli, in the subfolder named in column Folder.
                          Example: Collection 1\sample_clip_01.webm matches row 1.
                          The older name daftar_video.xlsx is still read when
                          video_list.xlsx is absent.
                          Without this file the catalog is built from file names.
     - Artist-main\       Artist photos (.webp .jpg .jpeg .png .avif .gif).
     - FFmpeg             For video previews. Put ffmpeg.exe and ffprobe.exe next to
                          localreel.exe, or install from Command Prompt:
                          winget install Gyan.FFmpeg
                          Without FFmpeg the catalog is still built, only without previews.

USE ON WINDOWS
  Double-click localreel.exe, pick an action in the left panel, then press Run.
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
  From Command Prompt:
    localreel.exe scan
    localreel.exe scan --disguise webm,mp4,folders,artist
    localreel.exe serve --port 8080
    localreel.exe restore
  If "Windows protected your PC" appears, choose "More info" and then "Run anyway".

USE ON LINUX
  ./localreel                  Text menu (scan uses the last disguise options)
  ./localreel scan [--disguise LIST] | serve [--port 8080] | restore
  Reading .xlsx needs unzip or python3.

PHONE SERVER
  The address has the form http://<PC address>:8080/<token>/. The token is 4 random
  lowercase letters saved in .thumbnails\options.json and reused on every start, so
  bookmarks keep working. Requests without the token get 404. Anyone who has the full
  address can open the catalog: do not share it. Delete the "token" line from
  options.json to issue a new token.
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

FILES CREATED BY THE PROGRAM
  .thumbnails\                 Previews, cache, manifest.json (record of original names) and
                               options.json (last disguise options and phone server token)
  localreel-active.html        The catalog opened in the browser

IMPORTANT
  - The original names of disguised files and folders are recorded only in
    .thumbnails\manifest.json. Always include the .thumbnails folder when moving or copying
    the collection. If in doubt, run Restore Original Names before moving.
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
  README.txt            Petunjuk ini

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
                          C = Judul       Wajib. Baris tanpa Judul dilewati.
                          D = Judul Asli  Bila diisi, dipakai sebagai judul tampilan di katalog.
                          E = Artis       Nama artis.
                          Baris cocok dengan video bila nama file video tanpa ekstensi sama
                          dengan Judul atau Judul Asli, di subfolder sesuai kolom Folder.
                          Contoh: Collection 1\sample_clip_01.webm cocok dengan baris 1.
                          Nama lama daftar_video.xlsx tetap dibaca bila
                          video_list.xlsx tidak ada.
                          Tanpa file ini katalog tetap dibuat dari nama file.
     - Artist-main\       Foto artis (.webp .jpg .jpeg .png .avif .gif).
     - FFmpeg             Untuk gambar pratinjau video. Taruh ffmpeg.exe dan ffprobe.exe di
                          folder yang sama dengan localreel.exe, atau pasang lewat Command Prompt:
                          winget install Gyan.FFmpeg
                          Tanpa FFmpeg katalog tetap dibuat, hanya tanpa pratinjau.

PEMAKAIAN DI WINDOWS
  Klik dua kali localreel.exe, pilih aksi di panel kiri, lalu tekan Run.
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
  Dari Command Prompt:
    localreel.exe scan
    localreel.exe scan --disguise webm,mp4,folders,artist
    localreel.exe serve --port 8080
    localreel.exe restore
  Jika muncul peringatan "Windows protected your PC", pilih "More info" lalu "Run anyway".

PEMAKAIAN DI LINUX
  ./localreel                  Menu teks (scan memakai opsi penyamaran terakhir)
  ./localreel scan [--disguise LIST] | serve [--port 8080] | restore
  Membaca .xlsx butuh unzip atau python3.

SERVER HP
  Alamatnya berbentuk http://<alamat PC>:8080/<token>/. Token adalah 4 huruf kecil acak
  yang disimpan di .thumbnails\options.json dan dipakai lagi setiap server dijalankan,
  jadi bookmark tetap berlaku. Permintaan tanpa token mendapat 404. Siapa pun yang
  memegang alamat lengkapnya bisa membuka katalog: jangan dibagikan. Hapus baris "token"
  dari options.json untuk membuat token baru.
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

FILE YANG DIBUAT PROGRAM
  .thumbnails\                 Pratinjau, cache, manifest.json (catatan nama asli), dan
                               options.json (opsi penyamaran terakhir dan token server HP)
  localreel-active.html        Katalog yang dibuka di browser

PENTING
  - Nama asli file dan folder yang disamarkan hanya tercatat di .thumbnails\manifest.json.
    Saat memindah atau menyalin koleksi, selalu ikutkan folder .thumbnails. Bila ragu,
    jalankan Restore Original Names dulu sebelum memindah.
  - Folder "src" dan folder berawalan titik tidak diproses. Folder "_backup_asli" tidak
    diganti namanya. Folder "Artist-main" hanya disamarkan lewat opsi artist.
  - Penyamaran menyembunyikan nama dari penelusuran sekilas, bukan enkripsi. Isi file tidak
    diubah, manifest.json dan localreel-active.html menyimpan nama asli, dan nama
    pratinjau diturunkan dari path asli.

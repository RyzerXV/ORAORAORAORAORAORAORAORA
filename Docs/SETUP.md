# Setup, build, dan pengujian

## 1. Prasyarat

- Windows 10/11 64-bit, GPU dengan DirectX 12
- Unreal Engine 5.6. Versi 5 lain: ubah `EngineAssociation` di `IronClash.uproject`, atau klik kanan file itu > **Switch Unreal Engine version**
- Visual Studio 2022: workload **Game development with C++** dan Windows SDK

## 2. Konfigurasi yang sudah ada di repo

Anda tidak perlu membuat proyek baru. Jika ingin membangunnya sendiri dari nol: buat proyek **Games > Blank > C++** bernama `IronClash`, tutup editor, lalu salin `Source/`, `Config/`, `Content/`, dan `IronClash.uproject` dari repo ini.

| Pengaturan | Nilai | Lokasi |
|---|---|---|
| Plugin | Enhanced Input, Niagara, Motion Warping, Control Rig | `IronClash.uproject` |
| Default GameMode | `FightingGameMode` | `Config/DefaultEngine.ini` |
| Map awal | `/Engine/Maps/Entry` (kosong; arena dibuat saat runtime) | `Config/DefaultEngine.ini` |
| Rendering | DX12, SM6, Lumen, Virtual Shadow Maps | `Config/DefaultEngine.ini` |
| Kelas input | EnhancedPlayerInput / EnhancedInputComponent | `Config/DefaultInput.ini` |
| File `Data/` dan `Audio/` ikut packaging | aktif | `Config/DefaultGame.ini` |

Kode saat ini memakai Enhanced Input. Niagara, Motion Warping, dan Control Rig hanya diaktifkan untuk tahap aset; boleh dimatikan.

## 3. Build pertama

1. Klik kanan `IronClash.uproject` > **Generate Visual Studio project files**.
2. Di Visual Studio: **Development Editor**, **Win64**, klik kanan proyek IronClash > **Build**.
3. Buka `IronClash.uproject` dan tekan **Play**. Gunakan **New Editor Window** atau **Standalone Game** agar semua tombol masuk ke game.

Lewat command line:

```bat
"C:\Program Files\Epic Games\UE_5.6\Engine\Build\BatchFiles\Build.bat" IronClashEditor Win64 Development -Project="C:\path\ke\IronClash.uproject" -WaitMutex
```

Lapisan Unreal belum pernah dikompilasi. Jika build gagal, perbaiki **error pertama** dulu karena error berikutnya sering hanya ikutan. File yang mungkin bermasalah ada di `Source/IronClash/Game` dan `Source/IronClash/UI`; `Core/` dan `Presentation/` tidak memakai API Unreal.

## 4. Packaging

**Platforms > Windows > Package Project**, pilih **Shipping**. Setelah selesai, jalankan `.exe` dan pastikan daftar petarung serta suara announcer muncul. Jika muncul layar **FIGHTER DATA ERROR**, folder `Content/Data` tidak ikut: periksa `DirectoriesToAlwaysStageAsUFS`.

## 5. Tes otomatis (tanpa Unreal)

Perlu `g++` atau `clang++` dengan C++20 (WSL, MSYS2, atau Linux):

```bash
Tests/run_tests.sh                 # semua tes, sekitar 12 detik
Tests/run_tests.sh balance 80 3    # tambah tabel balance: 80 laga per pasangan, level AI 0-4
```

Yang diuji: semua file petarung, serangan, block, throw, combo, meter, ronde, determinisme, rollback, input acak, kecocokan pose dengan hitbox, synth, dan urutan kekuatan AI. Jalankan setiap kali mengubah file `.ini` petarung.

Balance terakhir (AI lawan AI, 40 laga per pasangan): tingkat kemenangan tiap petarung 38-60% di Normal, 41-55% di Hard, dan 43-57% di Nightmare. Angka ini belum mewakili pemain manusia.

## 6. Checklist manual di Unreal

1. Menu utama tampil, musik terdengar, dan navigasi berjalan dengan keyboard maupun gamepad.
2. **Training**: buka Pause > **Hitboxes: On**. Kotak merah (serangan) harus sejalan dengan tangan atau kaki.
3. Ubah dummy ke **Block All**; panel kanan menampilkan frame advantage.
4. **Versus**: dua orang di satu keyboard, lalu keyboard + gamepad (**Settings > First Gamepad: Player 2**).
5. Lempar lawan ke tepi arena: prop di dekatnya pecah.
6. Kalahkan lawan, cek ronde ke-3, waktu habis, dan layar hasil.
7. Ubah tombol, tutup game, buka lagi: pengaturan harus tersimpan.
8. Ketik `stat unit` di console: Frame harus di bawah 16,6 ms.

## 7. Masalah umum

| Gejala | Penyebab / solusi |
|---|---|
| FIGHTER DATA ERROR | Pesan menyebut file dan baris yang salah |
| Semua karakter abu-abu | Material tidak punya parameter vektor `Color`; lihat Output Log kategori `LogIronClash` |
| Tidak ada input | Klik viewport; pastikan `Config/DefaultInput.ini` terbaca |
| Arena terlalu gelap atau terang | Ubah `sunIntensity` / `ambient` di `Presentation/FightLook.cpp`, atau pengali lampu `5000.f` di `StageActor.cpp`. Nilai ini belum disetel di Unreal; Neon City dan Steel Factory paling mungkin perlu dinaikkan |
| Tidak ada suara announcer | WAV harus PCM 16-bit dengan nama yang sama |
| FPS rendah | Turunkan **Settings > Quality**; lalu coba matikan Lumen (`r.DynamicGlobalIlluminationMethod=0`) |

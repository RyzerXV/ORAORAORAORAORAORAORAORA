# IRON CLASH - versi Godot

## Main

Ekstrak zip rilis, lalu jalankan `IronClash.exe`. File `iron_core.windows.x86_64.dll` harus tetap di folder yang sama. Perlu Windows 10/11 64-bit dan GPU dengan OpenGL 3.3.

Kontrol ada di [README utama](../README.md#kontrol-bawaan). Menu juga bisa diklik dengan mouse. Pengaturan disimpan di `%APPDATA%\Godot\app_userdata\IRON CLASH\iron_clash.cfg`.

## Mengubah game

1. Unduh [Godot 4.5](https://godotengine.org/download/archive/4.5-stable/) (versi standar, bukan .NET), lalu ekstrak.
2. Jalankan Godot, pilih **Import**, buka `Godot/project.godot`, tekan **F5**.

Visual Studio tidak diperlukan: inti C++ sudah dikompilasi di `bin/`.

| Ingin mengubah | File |
|---|---|
| Damage, kecepatan, jurus | `data/*.ini` (panduan: [FIGHTERS.md](../Docs/FIGHTERS.md)) |
| Alur game, event, mode | `scripts/main.gd` |
| Menu dan HUD | `scripts/ui.gd` |
| Kamera, efek, arena, suara | `scripts/cam.gd`, `fx.gd`, `arena.gd`, `sound.gd` |
| Tombol bawaan | `scripts/controls.gd` |
| Tampilan petarung | `scripts/fighter.gd`; bentuknya dari `Source/IronClash/Presentation/FightLook.cpp` |

`data/` dan `audio/` adalah salinan dari `Content/`. Kalau Anda mengubah `Content/`, jalankan `./build.sh data`. Kalau mengubah `data/` langsung, salin juga ke `Content/Data/Fighters`, karena `build.sh` menimpanya.

## Membuat .exe

Di editor: **Editor > Manage Export Templates > Download**, lalu **Project > Export > Windows > Export Project**.

## Kompilasi ulang inti C++

Hanya perlu setelah mengubah `Source/IronClash/Core`, `Source/IronClash/Presentation`, atau `extension/`. Di Linux atau WSL dengan `scons`, `g++`, dan `g++-mingw-w64-x86-64`:

```bash
./build.sh all
```

## Tes

```bash
godot --headless --path Godot --script res://tests/smoke.gd                    # alur game lengkap
godot --path Godot --script res://tests/smoke.gd -- shots=/folder/hasil        # sekaligus screenshot
Tests/run_tests.sh                                                             # inti pertarungan
```

Pada Godot 4.5.x, `--headless --import` pertama bisa crash saat keluar, setelah impor selesai. Jalankan sekali lagi. Ini tidak terjadi di Godot 4.7 atau saat membuka editor biasa; penyebab pastinya belum diketahui.

## Lisensi pihak ketiga

- Godot Engine: MIT (`GODOT_LICENSE.txt`)
- Font Saira Condensed: SIL OFL 1.1 (`fonts/OFL.txt`)

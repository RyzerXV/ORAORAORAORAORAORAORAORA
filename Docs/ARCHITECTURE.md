# Arsitektur

## Struktur folder

```
IronClash.uproject
Config/                     pengaturan engine, input, packaging
Content/Data/Fighters/      base.ini, roster.ini, satu .ini per petarung
Content/Audio/              WAV announcer
Source/IronClash/
  Core/                     simulasi, data, AI, rollback (C++ murni, tanpa Unreal)
  Presentation/             pose, bentuk karakter dan arena, synth (C++ murni)
  Game/                     aktor Unreal: game mode, petarung, arena, kamera, efek, input, save
  UI/                       menu dan HUD
Tests/                      tes dan laporan balance
Docs/
```

## Alur satu frame

```
Enhanced Input -> AFightPlayerController (bitmask tombol)   AI -> bitmask tombol
                         \                                  /
                    AFightingGameMode: fc::Step() tepat 60x per detik
                         |                     |
                    MatchState              daftar Event
                         |                     |
   AFighterActor, AFightingCamera, HUD      AFightFx, UFightAudio, AStageActor, OnFightEvent
```

- Simulasi memakai bilangan bulat dan langkah tetap 1/60 detik. Input yang sama selalu memberi hasil yang sama, berapa pun FPS-nya.
- Tampilan hanya membaca `MatchState` dan menginterpolasi. Mesh, animasi, atau efek tidak bisa mengubah hasil pertarungan.
- AI hanya menekan tombol, dengan aturan yang sama seperti pemain.

## Padanan dengan nama Blueprint di spesifikasi

| Nama di spesifikasi | Implementasi | Untuk Blueprint |
|---|---|---|
| BP_FighterBase, petarung turunan | `AFighterActor` + file `.ini` | Buat subclass |
| BP_CombatManager, hitbox, combo, ultimate, health | `fc::Step` di `Core/FightSim.cpp` | Baca lewat getter game mode |
| BP_FightingGameMode, round manager | `AFightingGameMode` | Buat subclass |
| BP_FightingCamera | `AFightingCamera` | Buat subclass |
| BP_AIController | `fc::ThinkAi` di `Core/FightAI.cpp` | - |
| BP_FightPlayerController, input mapping | `AFightPlayerController` | - |
| BP_Arena | `AStageActor` + `fc::BuildStage` | Buat subclass |
| Audio manager | `UFightAudio` | - |
| WBP_* (menu, HUD, pilih karakter, pause, hasil) | `AFightHUD` | HUD laga bisa diganti UMG |

Logika tidak dipecah menjadi Blueprint terpisah karena simulasi harus deterministik untuk rollback dan bisa diuji tanpa editor.

## Aturan utama

- Best of 3, 99 detik; KO, waktu habis, dan seri ditangani.
- Input buffer 6 frame. Serangan normal yang kena bisa di-cancel ke special di dalam jendela `cancel`.
- Damage combo per hit: 100, 100, 90, 80, 70, 60, 50, 42, 35, 30%. Ultimate tidak turun di bawah 60%.
- **Rage**: sekali per ronde ketika health di bawah 20%, aktif 10 detik, damage +20%.
- High luput dari lawan jongkok; low harus di-block sambil jongkok; throw tidak bisa di-block tetapi bisa dilepas dengan Grab.

## Level AI

Parameter ada di `kTuning` (`Core/FightAI.cpp`). Health dan damage tidak berubah antar level.

| Level | Reaksi (frame) | Peluang block | Peluang combo |
|---|---|---|---|
| Beginner | 36 | 15% | 10% |
| Easy | 27 | 35% | 35% |
| Normal | 19 | 58% | 60% |
| Hard | 13 | 78% | 85% |
| Nightmare | 8 | 92% | 97% |

Pada tes 48 laga, setiap level menang 40-47 kali melawan level tepat di bawahnya.

## Online (belum dibuat)

`Core/RollbackSession.h` sudah berisi prediksi input, penyimpanan state, dan simulasi ulang, dan sudah diuji 6000 frame dengan input terlambat. Langkah berikutnya:

1. Lobi dan sesi lewat Online Subsystem EOS atau Steam.
2. Kirim paket UDP tiap frame berisi 8-10 input terakhir beserta nomor `LocalInputFrame()`.
3. Teruskan paket ke `AddRemoteInput()` berurutan; panggil `Advance()` sebagai ganti `fc::Step()`.
4. Tunda efek dan suara sampai frame terkonfirmasi, atau tandai event agar tidak diputar dua kali.
5. Bandingkan `fc::Checksum()` tiap 60 frame untuk mendeteksi desync.

## Roadmap

| Fase | Status |
|---|---|
| 1. Prototipe dua petarung yang bisa dimainkan | Kode selesai; perlu diverifikasi di Unreal |
| 2. Semua petarung, combo, special, ultimate, AI | Kode selesai; perlu playtest dengan manusia |
| 3. Arena, mode, UI, audio | Kode selesai dengan seni dan suara placeholder |
| 4. Aset final, polish, optimasi, online | Belum |

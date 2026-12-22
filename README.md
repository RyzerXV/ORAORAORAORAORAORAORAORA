# IRON CLASH

Game fighting 3D untuk Unreal Engine 5 (Windows, 60 FPS): 8 petarung + 1 bos, 5 arena, mode Arcade, Versus (2 pemain), Versus CPU, Training, dan Survival.

![Pratinjau roster](Docs/preview_roster.jpg)

> Gambar di repo ini **bukan screenshot Unreal**. Gambar dirender di browser dari data pose dan bentuk yang sama dengan yang dipakai game. Pencahayaan di Unreal akan berbeda. Arena: [preview_arenas.jpg](Docs/preview_arenas.jpg).

## Status

| Bagian | Status |
|---|---|
| Inti pertarungan, data petarung, AI, rollback, pose, synth | Dikompilasi dengan g++; 699 pemeriksaan otomatis lulus |
| Lapisan Unreal (`Game/`, `UI/`, `Config/`, `.Build.cs`) | **Belum pernah dikompilasi di Unreal.** Hanya diperiksa sintaksnya memakai header tiruan. Build pertama mungkin butuh perbaikan kecil |
| Model karakter dan arena | Placeholder dari bentuk dasar (bola, kubus, silinder) |
| Animasi | Prosedural, dihitung dari kode; belum ada Animation Montage atau Control Rig |
| Musik dan efek suara | Disintesis dari kode |
| Announcer | Placeholder dari espeak-ng (`Content/Audio/*.wav`) |
| Efek visual | Partikel mesh dan lampu; Niagara belum dibuat, hook-nya tersedia |
| Online | Inti rollback ada dan diuji; transport jaringan dan matchmaking belum ada |

## Mulai cepat

1. Pasang Unreal Engine 5.6 dan Visual Studio 2022 (workload **Game development with C++**).
2. Klik kanan `IronClash.uproject` > **Generate Visual Studio project files**.
3. Buka `IronClash.sln`, pilih **Development Editor / Win64**, lalu Build.
4. Buka `IronClash.uproject`, tekan **Play**. Tidak ada map atau aset yang perlu dibuat dulu.

## Kontrol bawaan

| Aksi | Keyboard P1 | Gamepad (Xbox) | Keyboard P2 |
|---|---|---|---|
| Gerak, lompat, jongkok | W A S D | D-pad / stik kiri | Panah |
| Light / Heavy Punch | J / K | X / Y | Num 4 / 5 |
| Light / Heavy Kick | U / I | A / B | Num 1 / 2 |
| Block | L | LB | Num 6 |
| Grab | O | RB | Num 3 |
| Sidestep (menjauh / ke arah kamera) | Q / E | LT / LT + bawah | Num 7 / 9 |
| Dash | Space | L3 | Num 0 |
| Special | P | RT | Num 8 |
| Ultimate | H, atau Special + HP | R3, atau RT + Y | Num + |
| Pause | Esc | Start | - |

Menu: Light Kick atau Enter untuk memilih, Heavy Kick atau Esc untuk kembali. Semua tombol bisa diubah di **Settings > Controls**.

## Dokumentasi

- [Docs/SETUP.md](Docs/SETUP.md): pembuatan proyek, plugin, build, packaging, pengujian, dan debugging
- [Docs/ARCHITECTURE.md](Docs/ARCHITECTURE.md): struktur folder, alur frame, padanan nama BP_/WBP_, AI, dan rencana online
- [Docs/FIGHTERS.md](Docs/FIGHTERS.md): menambah atau mengubah petarung dan jurus
- [Docs/BLUEPRINTS.md](Docs/BLUEPRINTS.md): langkah node demi node untuk UMG, mesh, montage, Niagara, serta kebutuhan aset

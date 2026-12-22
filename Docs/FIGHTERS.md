# Mengubah dan menambah petarung

Semua angka ada di `Content/Data/Fighters`. Setiap petarung mewarisi `base.ini`, lalu menimpa yang perlu. Tidak perlu kompilasi ulang: simpan, hentikan Play, lalu Play lagi.

## Menambah petarung

1. Salin `kaizen.ini` menjadi `nama.ini`; ubah `id=nama`, `name=`, warna, dan jurusnya.
2. Tambahkan `nama` di satu baris baru pada `roster.ini`. Bos memakai `boss=1` dan tidak muncul di layar pilih.
3. Opsional: tambahkan `Content/Audio/name_nama.wav` (PCM 16-bit).
4. Jalankan `Tests/run_tests.sh balance`.

## `[fighter]`

| Kunci | Arti |
|---|---|
| `health`, `crit` | Darah; peluang critical (%) |
| `walk=maju,mundur` | cm/detik |
| `dash=kecepatan,frame` | |
| `backdash=kecepatan,frame,frame kebal` | |
| `jump=kecepatan naik,kecepatan maju` | |
| `sidespeed`, `sideframes` | Sidestep |
| `height`, `radius`, `bulk` | Tinggi (cm), radius badan (cm), kekekaran (%) |
| `primary`, `secondary`, `skin`, `hair`, `glow` | Warna RRGGBB |
| `hairstyle`, `accessories` | Lihat `Presentation/FightLook.cpp` |
| `idle`, `win`, `lose` | Pose, lihat `Presentation/FightPose.cpp` |

## `[move id]`

| Kunci | Contoh | Arti |
|---|---|---|
| `cmd` | `qcf+hp,sp` | Perintah, beberapa dipisah koma. Tombol: `lp hp lk hk sp ult grab`. Arah: `f b d u ff bb qcf qcb` |
| `kind` | `special` | `normal`, `special`, `ultimate`, `throw` |
| `stance` | `crouch` | `stand`, `crouch`, `air`, `guardcancel`, `none` |
| `anim`, `fx` | `uppercut`, `fire` | Animasi; elemen `lightning crimson earth shadow fire ice slash energy` |
| `total` | `40` | Durasi, frame |
| `hit` | lihat di bawah | Boleh lebih dari satu (maksimal 8) |
| `cost` | `200` | Energi; penuh = 1000 |
| `cancel` | `15,28` | Jendela cancel setelah kena atau di-block |
| `chain` | `hk>lk2` | Tombol > jurus lanjutan |
| `whiffchain` | `1` | Chain boleh walau luput |
| `move` | `6,14,140` | Dari frame, sampai frame, kecepatan maju |
| `invuln`, `armor` | `1,7` | Rentang frame |
| `parry` | `4,18,sp3b` | Rentang frame, jurus balasan |
| `projectile` | `900,70` | Kecepatan, umur (frame) |
| `lift`, `track` | `320`, `8` | Kecepatan naik; frame terakhir yang masih mengikuti lawan |

Baris `hit=` pertama di file petarung mengganti semua hit warisan:

```
hit = startup, active, reach, halfWidth, zLo, zHi, level, damage, hitstun, blockstun, push, launch, reaction
hit = 15,      3,      94,    24,        95,  155, M,     70,     27,      16,        360,  0,      stagger
```

`level`: H, M, L, T. `reaction`: `stagger`, `knockback`, `knockdown`, `launch`, `freeze`.

Advantage saat di-block = `blockstun - (total - startup)`. Contoh di atas: 16 - 25 = **-9**. Patokan: jab -3 sampai +1, heavy -8 sampai -12.

## Animasi prosedural baru

Tambahkan pose kunci di `Presentation/FightPose.cpp` dengan nama baru, lalu pakai di `anim=`. Tes memeriksa apakah tangan atau kaki benar-benar mencapai hitbox.

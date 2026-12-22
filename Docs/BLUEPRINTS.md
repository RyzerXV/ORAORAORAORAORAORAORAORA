# Panduan Blueprint dan aset

Game berjalan tanpa Blueprint. Ikuti panduan ini saat Anda mulai mengganti placeholder. Kerjakan berurutan; tiap langkah bisa diuji sendiri.

## 1. BP_FightingGameMode

1. Content Browser: buat folder `Blueprints`. **Add > Blueprint Class > All Classes > FightingGameMode**, beri nama `BP_FightingGameMode`.
2. Di `Config/DefaultEngine.ini` ubah:
   ```ini
   GlobalDefaultGameMode=/Game/Blueprints/BP_FightingGameMode.BP_FightingGameMode_C
   ```
3. Buka **Class Defaults > Iron Clash**. Kelas Blueprint buatan Anda dipasang di sini: **Fighter Class**, **Stage Class**, **Fx Class**, **Camera Class**.

## 2. Material

Buat dua material di `/Game/Materials`. Game memakainya otomatis bila ada.

- **M_FightSolid** (Default Lit): `VectorParameter` bernama `Color` -> **Base Color**; `Constant` 0.55 -> **Roughness**.
- **M_FightGlow** (Unlit): `VectorParameter` bernama `Color` -> **Emissive Color**.

Untuk packaging, tambahkan `/Game/Materials` di **Project Settings > Packaging > Additional Asset Directories to Cook**, karena material hanya dirujuk dari C++.

## 3. HUD laga dengan UMG (WBP_CombatHUD)

**Matikan HUD bawaan**

1. Blueprint baru dari **FightHUD**, nama `BP_FightHUD`. Class Defaults: **Draw Combat = false**. Menu tetap memakai HUD bawaan.
2. Di `BP_FightingGameMode`, set **HUD Class = BP_FightHUD**.

HUD bawaan juga menggambar banner (ROUND 1, K.O.), nama saat intro, dan panel Training. Setelah dimatikan, buat gantinya di widget.

**Buat widget**

1. **Add > User Interface > Widget Blueprint > User Widget**, nama `WBP_CombatHUD`.
2. Designer: `Canvas Panel` bernama `Root` berisi `PB_Health0`, `PB_Health1`, `PB_Energy0`, `PB_Energy1`, `PB_Ult0`, `PB_Ult1` (Progress Bar) dan `TXT_Timer`, `TXT_Combo0`, `TXT_Combo1`, `TXT_Banner` (Text). Centang **Is Variable** untuk semuanya. Bar P1: **Bar Fill Type = Right to Left**, agar kosong ke arah luar.
3. Warna: latar `#030305`, merah `#D9080F`, emas `#FF9E1F`, neon `#0DBFFF`.

**Graph: inisialisasi**

```
Event Construct
  -> Cast To BP_FightingGameMode   (Object <- Get Game Mode)
  -> SET GM                        (promosikan "As BP Fighting Game Mode" menjadi variabel)
  -> Bind Event to On Fight Event  (Target <- GM, Event <- Create Event: HandleFightEvent)
```

**Graph: tiap frame**

```
Event Tick
  -> Is Valid (GM)
  -> Set Visibility (Target: Root)  In Visibility <- Select (Index: GM.GetScreen == Fight; true = Self Hit Test Invisible, false = Hidden)
  -> PB_Health0.Set Percent <- GM.GetHealthPercent(0)
  -> PB_Health1.Set Percent <- GM.GetHealthPercent(1)
  -> PB_Energy0 / 1         <- GM.GetEnergyPercent(0 / 1)
  -> PB_Ult0 / 1            <- GM.GetUltimatePercent(0 / 1)
  -> TXT_Timer.SetText      <- To Text (Integer) <- GM.GetSecondsLeft
  -> TXT_Combo0.SetText     <- Format Text "{n} HITS" (n <- GM.GetComboHits(0))
```

Sembunyikan panel `Root`, jangan widget-nya sendiri: widget yang tersembunyi tidak menerima Tick, sehingga tidak akan muncul kembali.

**Graph: event**

```
HandleFightEvent (EventName: Name, Player: Integer, Value: Integer)
  -> Switch on Name (EventName)
       RoundCall -> TXT_Banner.SetText (Format Text "ROUND {n}", n <- Value) -> Play Animation (Anim_Slam)
       KO        -> TXT_Banner.SetText ("K.O.")                              -> Play Animation (Anim_Slam)
       Counter   -> TXT_Banner.SetText ("COUNTER!")                          -> Play Animation (Anim_Slam)
       RageStart -> Play Animation (Anim_Rage)
```

`Anim_Slam`: Render Scale `TXT_Banner` 1.6 -> 1.0 dalam 0,14 detik, opacity 1 -> 0 di akhir.

Nama event: `MoveStart Whoosh Hit HeavyHit Counter Critical Punish Block PerfectBlock ThrowConnect ThrowEscape Parry Armor Knockdown Land Jump Dash WallHit Projectile ProjectileEnd UltStart RageStart UltReady RoundCall Fight KO Perfect TimeUp Draw RoundWon MatchWon NoEnergy`.

**Tampilkan** (Event Graph `BP_FightHUD`)

```
Event BeginPlay
  -> Branch (Condition <- Get Owning Player Controller == Get Player Controller (0))
       True -> Create Widget (Class: WBP_CombatHUD, Owning Player <- Get Owning Player Controller) -> Add to Viewport
```

## 4. Skeletal mesh dan montage

Siapkan satu skeleton untuk semua petarung (skeleton UE5 Mannequin paling mudah untuk retarget).

1. Blueprint dari **FighterActor**, nama `BP_Fighter`. Class Defaults: **Build Primitive Body = false**.
2. Tambah komponen **Skeletal Mesh** `Body` di bawah Rig: Rotation Z = -90 (mesh Mannequin menghadap +Y, game memakai +X), Location Z = 0.
3. Buat **Structure** `S_FighterVisual`: `Mesh` (Skeletal Mesh), `AnimClass` (Anim Instance Class), `Montages` (Map: Name -> Anim Montage). Buat **Data Table** `DT_Fighters` dengan struct itu; nama baris = id petarung (`kaizen`, `reina`, ...).
4. Buat variabel `Montages` (Map Name -> Anim Montage).

```
Event On Built (FighterId)
  -> Get Data Table Row (DT_Fighters, Row Name <- FighterId)
       Row Found -> Body.Set Skeletal Mesh Asset <- Mesh
                 -> Body.Set Anim Instance Class <- AnimClass
                 -> SET Montages <- Montages

Event On Move Started (MoveId, AnimId, PlaySeconds)
  -> Montages.Find (Key <- AnimId) -> Branch (Return bool)
       True -> Body.Get Anim Instance -> Montage Play
                 Montage to Play <- hasil Find
                 In Play Rate    <- (hasil Find).Get Play Length / PlaySeconds

Event On State Changed (NewState)
  -> Cast To ABP_Fighter (Body.Get Anim Instance) -> SET State <- NewState
```

5. Pasang `BP_Fighter` di **Fighter Class**.

Nilai `NewState`: 0 Idle, 1 WalkF, 2 WalkB, 3 Crouch, 4 JumpSquat, 5 Air, 6 Dash, 7 Backdash, 8 Sidestep, 9 Attack, 10 BlockStun, 11 HitStun, 12 Launched, 13 Knockdown, 14 GetUp, 15 Throwing, 16 Thrown, 17 ThrowBreak, 18 KO, 19 Win, 20 Lose.

**ABP_Fighter**: variabel `State` (Byte). AnimGraph: `State Machine` (Idle, Walk, Crouch, Air, Block, Hit, Down, Win, Lose; syarat transisi `State == n`) -> `Slot 'DefaultSlot'` -> `Output Pose`.

Aturan montage:

- **Root Motion harus mati.** Posisi datang dari simulasi.
- Waktu kena di montage harus sama dengan `startup / total` di file `.ini`. Periksa di Training dengan Hitboxes: On.
- Hit-stop belum membekukan montage. Tambahkan dengan `Montage Pause` dan `Montage Resume` pada event `Hit` / `HeavyHit`.
- **Motion Warping** membutuhkan root motion, jadi jangan dipakai untuk serangan. Gunakan hanya untuk adegan kosmetik. Untuk kaki menapak dan tangan mengenai badan lawan, gunakan **Control Rig / Two Bone IK** di AnimGraph.

## 5. Niagara

Blueprint dari **FightFx**, nama `BP_FightFx`, lalu pasang di **Fx Class**.

```
Event On Impact (Location, Direction, Element, bHeavy, bBlocked)
  -> Branch (bBlocked)
       True  -> Spawn System at Location (NS_Block, Location, Rotation <- Make Rot from X (Direction))
       False -> Spawn System at Location (System <- Select (Element), Location, Rotation <- Make Rot from X (Direction))
                -> Set Niagara Variable (Float) "User.Scale" <- Select Float (bHeavy; 1.6 / 1.0)
```

`Element`: 0 None, 1 Lightning, 2 Crimson, 3 Earth, 4 Shadow, 5 Fire, 6 Ice, 7 Slash, 8 Energy. Partikel bawaan tetap berjalan bersama Niagara.

## 6. Arena dan kamera

- `BP_Stage` dari **StageActor**: tambahkan mesh atau lampu yang muncul di semua arena. Untuk mengubah satu arena, edit fungsinya di `Presentation/FightLook.cpp`.
- `BP_Camera` dari **FightingCamera**: ubah **Margin** dan **Min Half Width** untuk jarak kamera.

## 7. Input

Input Action dan Mapping Context dibuat di `FightPlayerController.cpp`, bukan sebagai aset, agar rebinding memakai satu sumber data (`UFightSave`). Untuk mengganti tombol bawaan, ubah `UFightSave::ResetBindings()`, lalu pilih **Settings > Controls > Reset to Defaults** di game.

## 8. Kebutuhan aset

| Aset | Jumlah | Spesifikasi |
|---|---|---|
| Karakter | 9 | 40-60 ribu triangle, skeleton sama, 2-3 material, tekstur 2K-4K, LOD |
| Animasi serangan | 33 nama `anim` | 60 FPS, tanpa root motion |
| Idle / menang / kalah | 9 / 6 / 3 | Idle loop 2-4 detik |
| Reaksi dan gerak | sekitar 20 | Jalan, jongkok, lompat, dash, block, hit high/mid/low, jatuh, bangun, throw |
| Arena | 5 | Modular, jalur tempur 18 x 12 m bebas halangan |
| Prop hancur | 2-4 per arena | Geometry Collection Chaos |
| Niagara | 10 | 8 elemen, block, debu |
| Musik | 3 track minimal | Loop: menu, laga, bos |
| Announcer | nama file di `Content/Audio` | WAV PCM 16-bit; timpa file dengan nama sama |

Gunakan hanya aset buatan sendiri atau yang lisensinya mengizinkan. Jangan memakai karakter, animasi, atau suara dari game fighting lain.

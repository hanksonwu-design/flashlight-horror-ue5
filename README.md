# 手電筒 Flashlight（UE 5.8 版）

第一人稱、定點視角、點擊解謎的恐怖遊戲 Demo。你手上只有一支手電筒：光一熄，鬼就會靠近。
這是網頁版原型（[flashlight-horror-prototype](https://github.com/hanksonwu-design/flashlight-horror-prototype) 的 `demo3d/`）的 Unreal Engine 5 移植，遊戲規則、謎題和數值面板都一樣。

![走廊裡的鬼](Screenshots/08_hall_B_E_ghost.png)

**直接玩**：到 [Releases](https://github.com/hanksonwu-design/flashlight-horror-ue5/releases) 下載 Windows 版壓縮檔，解壓後執行 `Flashlight.exe`（需要支援 DirectX 12 的顯示卡，建議戴耳機）。

| | |
|---|---|
| ![標題](Screenshots/00_title.png) | ![書房](Screenshots/11_study_lit_W.png) |
| ![保險絲盒](Screenshots/09_study_T_E_fusebox.png) | ![夜光數字](Screenshots/06_hall_A_N_dark.png) |

## 環境

- Unreal Engine 5.8（Windows）、Visual Studio 2022（MSVC 14.44、Windows SDK）
- 建議使用支援硬體光線追蹤的顯示卡（專案開啟 Lumen 硬體光追、Virtual Shadow Maps、TSR、Nanite）

## 建置與執行

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" FlashlightEditor Win64 Development -Project="E:\FlashlightUE5\Flashlight.uproject" -WaitMutex
```

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "E:\FlashlightUE5\Flashlight.uproject" -game -windowed -ResX=1600 -ResY=900
```

自動測試（跑完會自動關閉）：

- `-autotest`：依序拍 20 張關鍵畫面，存到 `Saved/AutoShots/`（打包版存到 `%LOCALAPPDATA%\Flashlight\Saved\AutoShots\`）
- `-autoplay`：用真正的遊戲規則從頭玩到逃出，再測被抓、重生、開燈嚇退鬼，共 24 步，結果寫在 log 的 `AUTOPLAY` 行

## 打包（Windows Shipping）

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="E:\FlashlightUE5\Flashlight.uproject" -noP4 -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -iostore -archive -archivedirectory="E:\FlashlightUE5\Build\Package" -prereqs -nodebuginfo -utf8output -unattended
```

輸出：`Build\Package\Windows\Flashlight.exe`（約 584 MB）。

## 操作

| 按鍵 | 功能 |
|---|---|
| 移動滑鼠 | 手電筒照向哪裡（只點得到照亮的東西） |
| 左鍵 | 互動；門和箭頭在黑暗中也能走 |
| F／空白鍵／右鍵 | 開關手電筒 |
| R | 換電池（換的時候是全黑的） |
| ← → ↑ ↓ 或 A D W S | 左轉、右轉、前進、轉身 |
| Tab | 數值調整面板（改了立刻生效，存到 `Saved/FlashlightParams.txt`） |
| H／Esc | 即時數值／暫停 |

## 程式結構

| 檔案 | 內容 |
|---|---|
| `Source/Flashlight/HorrorGameMode.*` | 沒有 Pawn 的 GameMode，開場時生出 Director |
| `Source/Flashlight/HorrorDirector.*` | 遊戲規則、手電筒與燈光、鬼、音效、後製、自動測試 |
| `Source/Flashlight/HorrorWorld.cpp` | 在執行時用程式蓋出整棟房子、家具、物品和互動熱點 |
| `Source/Flashlight/HorrorUI.*` | Slate 介面：標題、HUD、紙條、密碼鎖、暫停、結局、數值面板、游標 |
| `Scripts/*.py` | 匯入素材、建立材質的編輯器腳本 |
| `Look.txt`（可選） | 畫面調校值（曝光、燈光強度、霧、模型朝向），改了不用重新編譯 |

## 素材來源

- 3D 模型：Tripo 生成（書桌、保險絲盒、層架、手電筒、鬼與其走路/待機動畫）
- 貼圖、主視覺：GPT 圖片中轉站生成
- 音效：ElevenLabs 生成
- 字型：Noto Sans TC / Noto Serif TC（SIL Open Font License）

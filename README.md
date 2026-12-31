# UTG Timer

An **UNOFFICIAL** standalone Windows desktop timer and HUD overlay for Roblox *Untitled Tag Game* (UTG) 1v1s (both 2-round `275s` Timed Classic LB 1v1s and Infinite Classic).

> **Disclaimer:** This is an unofficial community tool and is **not** affiliated with, endorsed by, or associated with `_create` or the official UTG team.

This project is *majority* vibecoded. Although I could code this myself, I do not have the time to spend on a project like this, and I do not see a feasible alternative for the competitive community.

## Setup
To calibrate the program, follow these steps.
* Open the program. Join a private server and walk up to a green wall.
* Open settings
* Open **display**, scroll down and set **round ui visuals** to **default**
* Open **misc.**, then set your **speedometer** to **bottom-left**
* Set the mode to **Infinite classic** or **classic**
* If you've done everything correctly up till this point, your screen and HUD should look like this.
<img width="1920" height="1080" alt="image" src="https://github.com/user-attachments/assets/8cb45f11-1d7e-451e-ae7f-624a2225c4aa" />

Now, just Click **F5** and switch your role *(If your runner, switch to tagger. If your tagger, switch to runner)*

The program should now be ready for use! *(Note that most custom fonts are not compatible with the program)*


---

## Safety & Transparency (How It Works)

Because community `.exe` tools should always be verifiable, the full C++ source code is published here so anyone can audit every line before running or building it:

* **Read-only screen capture only:** Uses standard Windows **DXGI Desktop Duplication** (with automatic Win32 GDI fallback) to read tiny HUD regions (top banner, bottom-left role icon/speedometer, and menu icon).
* **Zero game tampering:** Never reads, writes, hooks, or injects into Roblox's memory or process.
* **Zero network calls:** Does not connect to the internet, send telemetry, or link WinSock/WinHTTP.
* **Verified releases:** Prebuilt `utg_timer.exe` downloads under **Releases** are compiled directly from this public repository by GitHub Actions (see `.github/workflows/build.yml` and public build logs in the **Actions** tab).
* **Windows SmartScreen note:** Unsigned C++ executables commonly trigger a Windows SmartScreen "Unknown Publisher" prompt at first. If you prefer not to run the prebuilt release binary, you can inspect the code and compile it yourself in seconds using `build.bat`.

---

## File Map

Every file in this repository and what it does:

| File | Purpose |
| :--- | :--- |
| `utg_timer.cpp` | Main application loop, hotkeys, calibration, DXGI/GDI frame capture, and overlay coordination. |
| `utg_app_window.h` | Standalone UTG browser-styled desktop window (`dashboard` and `settings` tabs, editable hotkeys, startup wipe). |
| `favor_overlay.h` | Click-through in-game Runner vs. Tagger favor bar overlay. |
| `summary_overlay.h` | Post-match browser-style summary card overlay, `[F6]` PNG/clipboard screenshot export, and verification stamp. |
| `overlay_common.h` | Shared Win32 layered-window helpers, anti-aliased vector primitives, PNG encoder, and Roblox font loader. |
| `session_state.h` | Mode state machine (2-round `280s -> 275s` Timed Classic auto-end, Infinite Classic instant summary, mode-switch reset). |
| `speed_templates.h` | Template matchers for the speedometer and `"classic"` / `"infinite classic"` banner, plus `>40` speed-stacking detection with smooth ramp/lake slide and burst-deceleration exemptions. |
| `clock_scanner.h` | Reads the Timed Classic countdown (`time left: XXXs`) directly from the top-center strip for `275s` round gating. |
| `dxgi_capture.h` | Zero-copy-overhead DXGI Desktop Duplication capturer for 2 pixel probes and 2 small HUD strips. |
| `match_verify.h` | Self-contained SHA-256 used for release screenshot verification codes. |
| `summary_sounds.h` | Embedded PCM WAV byte arrays extracted from UTG UI sound clips (played locally via Win32 `PlaySoundA`). |
| `utg_font.h` | Embedded pixel bitmap glyphs for the speedometer differential readout. |
| `utg_timer.ico` / `.rc` | Windows application icon resource. |
| `build.bat` | One-click Windows build script supporting MinGW-w64 (`g++`) and Visual Studio (`cl`). |

---

## Building Locally

You only need **MinGW-w64 (`g++`)** (e.g., via MSYS2 or WinLibs) or **Visual Studio Build Tools (`cl`)** in your `PATH`:

1. Download or clone this repository.
2. Double-click **`build.bat`** to compile a standalone `utg_timer.exe` (no external DLLs required).

*(Local builds compiled with `build.bat` automatically display a **`local build`** badge on the summary card. GitHub Releases built via Actions display **`release <version>`** and a 6-character verification code.)*

---

## Quick Setup & Default Controls

1. Launch **UTG Timer** and open Roblox.
2. Click inside Roblox, stand still at `0` speed facing a clean background, and press **`[F5]`** to calibrate (switch roles once when prompted to lock the role pixel).
3. All hotkeys can be rebound inside the **`settings`** tab:
   * **`F1`** — Pause / Resume (or close summary card)
   * **`F2`** — Lock onto active Roblox window
   * **`F3`** — End match early & open summary
   * **`F4`** — Reset current session
   * **`F5`** — Auto-calibrate HUD
   * **`F6`** — Save summary PNG + copy to clipboard

---

## License & Usage

**All Rights Reserved — Source Available for Inspection and Personal Builds.**

You are welcome to read, audit, and compile this source code for personal use. Please do not redistribute modified versions or rebranded builds without permission.

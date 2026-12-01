# EfzExtendedPractice

Modern training mode for Eternal Fighter Zero with a live in-game overlay, frame analysis, robust auto-actions, macro playback, and online-safe behavior. Designed for players first, with practical tools and clear UI.

This project is a DLL mod that loads via EFZ Mod Manager. It adds a configurable overlay menu, accurate frame and RG analysis, input automation, macros, and quality-of-life training tools while automatically disabling risky features during online play to avoid desyncs.

---

**Installation**

1. **Get the mod DLL**
   - Build from source (see **Building from Source** below), or download a release from [GitHub Releases](https://github.com/Aquat1c/EfzExtendedPractice/releases).

2. **Install EFZ Mod Manager** (if you don't have it already)
   - Download: [EFZ Mod Manager spreadsheet](https://docs.google.com/spreadsheets/d/1r0nBAaQczj9K4RG5zAVV4uXperDeoSnXaqQBal2-8Us/edit?usp=sharing)

3. **Place the DLL in your mods folder**

   The mod expects this layout inside your game directory:

   ```
   EFZ/                          <- your game folder (where efz.exe lives)
   ├── efz.exe
   ├── EfzRevival.dll
   ├── EfzRevival.exe
   ├── EfzModManager.ini         <- mod enable list (edit this)
   └── mods/
       └── efz_training_mode/    <- mod folder (name matches the DLL)
           └── efz_training_mode.dll
   ```

   Example full path: `EFZ\mods\efz_training_mode\efz_training_mode.dll`

   Fonts, input icons and move classifications are embedded in the DLL; no
   separate assets folder is required.

4. **Enable the mod in `EfzModManager.ini`**

   Open `EfzModManager.ini` in your **game folder** (next to `efz.exe`, not inside `mods/`) and add:

   ```ini
   efz_training_mode=1
   ```

   If other mods are already listed, add this line alongside them.

5. **Launch the game**

   Launch the game with Revival for full functionality (Practice mode, snapshots, and other Revival features). With the mod enabled in `EfzModManager.ini`, EFZ Mod Manager loads it automatically on startup.

   > **Note:** If you also use **InGameNetplay**, that mod has its own launch requirement - launch through **`efz.exe`** when it is enabled. See the InGameNetplay README for details. That rule does not apply to EfzExtendedPractice on its own.

**First Run**
- The mod loads in-game. Open the training menu with `Esc` (rebindable).
- A config file `efz_training_config.ini` is created next to the DLL (`mods\efz_training_mode\`).
- The debug console is **off** by default. Enable it in Settings → Debug → Logging → SHOW DEBUG CONSOLE. Logs since startup are buffered and appear when you turn it on.

---

**Quick Start**
- Press the menu hotkey to open the overlay and explore the Basics/Help sections.
- Try Auto-Actions: choose a trigger (e.g., After Block), then select an action (jump, macro, etc.).
- Record a macro: press Record, perform inputs, press Record again; then Play.
- Use the Teleport tools to position players quickly for testing.

---

**Features**

- **Auto-Actions:** Configurable triggers and actions that fire at precise training moments:
  - Triggers: After Block, After Hitstun, On Wakeup, After Airtech
  - Actions: Macro slot playback, auto-jump, buffered dashes, button/direction inputs
  - Designed for stability in practice mode and disabled automatically during online play

- **Auto-Airtech:** Automatic air recovery with direction (Forward/Neutral/Back) and optional delay; tuned for actionable states around FALLING.

- **Frame Analysis:** Shows frame advantage on block, hit, and RG, plus the gap between blocked hits. The frame bar (Main → Display → Frame Bar) shows both fighters as two rows of cells, one per frame: startup, active, recovery, blockstun, hitstun, jumps and free frames in their own colours, run lengths inside the cells, the frame advantage of the last exchange above them and each fighter's last attack as startup / active / recovery. Point at a cell to see the raw values of that frame.

- **Combo String:** SHOW COMBO STRING (off by default, separate from Combo Statistics) lists the inputs of the current combo as one chain in numpad notation with input icons. A multi-hit move shows its hit count (`j.B(4)`), a move that whiffed inside the combo is in parentheses, a follow-up shows only its own input, and held movement such as an air dash is listed once. Projectile and helper hits count toward the move that produced them. Akiko's rekka finisher and Rumi's swing after her command throw are marked clean hit, partial clean hit or no clean hit. The string sits under the statistics when those are on, and otherwise where the trial notation is drawn; it stays for the summary time after the combo ends. Moves without a known notation appear as `#` and their move ID.

- **Values on the HUD:** Main → Values → SHOW VALUES ON HUD (off by default) writes HP, meter and RF as numbers next to each gauge. Character gauges the game draws without a number get one too: Akiko curse, Ikumi blood and genocide, Kano magic, Mai, Mishio, Misuzu poison, Mizuka, Rumi kimchi, Nayuki snowbunnies and Shiori shield. The text statistics page of older versions is under Settings → Debug → Overlays → STATS DISPLAY. In the menu, the HP, METER and RF rows of Player Values and the character gauge rows on the Chars tab draw the game's own bar sprites (read from the game's `system\object.dat` and the character's `.dat` / `.pat`); drag a bar with the mouse to set the value.

- **Collision Display:** Show character and projectile boxes with separate layer and player choices. SHOW COLLISION OVERLAY hides or restores the display without changing those choices.

- **Jumps and Dashes:**
  - Jumps use immediate input injection (direction respects facing)
  - Dashes use buffer-accurate double-tap motions

- **Macros:** Record and play inputs with engine-accurate timing:
  - Captures both immediate button presses and the real input buffer at 64 Hz
  - Slots: select and play any slot; overlays show the active slot
  - Random: AUTO → MACROS → RANDOM SLOT makes Play pick any recorded slot, and a trigger's MACRO SLOT can be set to RANDOM
  - Triggers integration: auto-run a macro from Auto-Actions
  - Facing-aware: directions flip appropriately based on character facing
  - Frame-step aware: recording advances only when the game consumes a buffer frame

- **Position Tools:**
  - Record current positions and teleport players
  - Move both players to a side, center, or round-start positions
  - Quick swap of P1/P2

- **Player State Editor:**
  - Adjust HP, meter, RF, and positions from the overlay

- **Character-Specific Settings:**
  - Toggle or adjust unique character parameters directly from the overlay
  - Examples: Ikumi (Blood/Genocide), Misuzu (Feathers), Mishio (Element/Awakened), Rumi (Stance/Kimchi), Akiko (Current Bullet Cycle/Time-Slow), Neyuki (Jam 0–9), Kano (Magic), Mio (Stance), Doppel (Gold Doppel), Mai (Ghost/Awakening), Minagi (Michiru position + Always readied)

- **Palette Editor:** Open the **Palette** tab in offline Practice. Edit either fighter's 40 colours with a visual colour picker, RGB/HSV sliders or hex values. Ramp edits preserve shade relationships and pins; clicking a sprite selects its ramp or individual shade. **Tools** adds a random palette (hair, clothes and accessories each get a new colour while skin and eye whites stay), selected-color randomization, RGB/HSV gradients and a full reset. Small icon buttons provide Pin, Reset, Undo, Lighten/Darken and Copy/Paste, with descriptions on hover or keyboard focus. Choose preview animations from classification tabs, then play, step, zoom, pan or compare colours. Hover a control or select it with the keyboard/gamepad for a description; the page supports Japanese. **Preview** temporarily recolours the fighter, **Apply** keeps the colours for the current match, and **Restore** stops the temporary preview. The **Color** selector picks one of the character's six stock colours or a custom palette saved for one of them, the folder icon loads colours from any `.pal` file into the draft, and **Save** writes the draft as the game's custom palette for whichever of the six colours you pick (`<character>/<character><n>.pal` in the game folder), asking before it replaces an existing file. Back closes the editor without discarding the draft.

- **Random Defense Tools:**
  - Random Block and Random RG for realistic defensive variance
  - Adaptive Guard: automatically chooses Stand/Crouch/Air guard based on incoming attack properties and state. Doesn't walk backwards on high-block.
  - Guard overrides (force stand/crouch/air where applicable)

- **Japanese UI:** Settings → General → Interface → LANGUAGE switches both menus and the in-game overlays between English and Japanese. In the config file this is `language = en` or `language = ja` under `[General]`.

- **Overlay Controls:**
  - Toggle overlay visibility and stats
  - Optional debug console view; log buffering from startup

- **Settings UI:**
  - General → Interface: USE CUSTOM MENU, UI scale, LANGUAGE, MENU ANIMATIONS, CHECK FOR UPDATES
  - General: SAVE ALL TO DISK and RELOAD FROM DISK
  - Hotkeys: press-to-bind directly in the UI
  - Debug → Logging: detailed logging, debug file log, SHOW DEBUG CONSOLE

- **Online-Safe Behavior:**
  - Detects active online sessions and automatically disables training hotkeys and injected inputs
  - Restores them after the session ends

---

**Online Play Safety**
- When connected to another player, training-only features are disabled to avoid desyncs.
- Hotkeys are suppressed and injected inputs are blocked.

**Update Check**
- When you open the training menu, the mod asks GitHub whether a newer release exists, until one check
  succeeds in that session. It sends nothing but a `User-Agent` of `EfzExtendedPractice/<version>` and the
  request path - no machine name, no identifier, no usage data - and it never runs during online play.
- A `[!]` appears on the **Help** tab and its **About** page when an update is available; opening **About**
  dismisses it until a newer release ships.
- Turn it off under **Settings > General > Interface > CHECK FOR UPDATES**. Any failure (no network, or
  Windows XP, whose TLS is too old for GitHub) is silent; the next menu open retries once 5 minutes have passed.

---

**Default Hotkeys**

- `1`: Teleport players to recorded/default positions
  - With Left/Right: move both to that side
  - With Up: swap P1 and P2
  - With Down: place at center; with Down+Z: round-start positions
- `2`: Record current player positions
- `Esc` (default): open the training menu

Macros (configurable):
- `I`: Record
- `O`: Play
- `K`: Next Slot

Controller binds live in Settings → Hotkeys → Controller, including savestates, framestep, and menu navigation (confirm, cancel, directions, tabs). GUIDE, the PlayStation touchpad click, and stick directions can be bound too. New binds start disabled.

Most hotkeys are configurable in Settings → Hotkeys or in `efz_training_config.ini`; the menu key defaults to `Esc` and can be changed under Settings → Hotkeys → Menu Control (`MenuKey`). With any other key, Esc goes back to its normal EFZ behaviour.

---

**Configuration**
- Config file is created next to `efz_training_mode.dll` as `efz_training_config.ini`.
- Settings → General:
  - Interface holds USE CUSTOM MENU, UI scale, LANGUAGE, MENU ANIMATIONS, and CHECK FOR UPDATES
  - Turning USE CUSTOM MENU off shows the classic window-style menu; its "Return to custom menu" button (bottom-right) switches back
  - SAVE ALL TO DISK / RELOAD FROM DISK from within the UI
  - Shift + Up / Down (right stick up / down on a controller) jumps between the section headers of a page
- Main → Display → Frame Bar:
  - SHOW FRAME BAR, CELL STEP (frames or subframes), DETAIL, and MOVE DATA
- Settings → Debug → Logging:
  - Detailed logging, debug file log, SHOW DEBUG CONSOLE (off by default; logs are buffered)
- Settings → Hotkeys:
  - Click Bind to reassign; or edit INI (virtual-key codes, hex like `0x31`)

---

**Troubleshooting**
- Console shows nothing when enabled
  - Ensure Settings → Debug → Logging → SHOW DEBUG CONSOLE is ON; logs are buffered and should flush immediately
- Hotkeys don't respond
  - Verify online mode isn't active (features are disabled during online play)
  - Rebind hotkeys in Settings → Hotkeys and try again
- Menu not visible
  - Press your menu key (`Esc` by default) during a Practice match, and check that `useImGui = 1` is set in `efz_training_config.ini`
- Revival side switch does nothing
  - Side switching in Revival is now intentionally blocked until the mod has confirmed the live Practice controller pointer during an active Practice match
  - If it stays blocked, check the startup/match logs for `[PAUSE] Match-entry confirmed Practice controller=0x...` or `[SWITCH] Revival swap blocked: Practice controller not yet confirmed`
- Performance issues on lower-end systems
  - Disabling the EfzRevival GUI (default key Enter) can improve FPS if for some reason there're issues with it.

---

**Building from Source**

Windows, 32-bit (Win32/x86), CMake + Visual Studio (2022 or newer with the VS 2026 presets):

```bat
cmake --preset vs18-win32
cmake --build --preset vs18-release
```

(or the `vs17-*` presets for Visual Studio 17 2022). The DLL lands in `build\bin\Release\efz_training_mode.dll`.

The workspace also provides a VS Code build task (`tools/build-task.ps1`) that wraps the same presets, including the XP-compatible toolchain build (`v141_xp`) via `-Target xp`.

Run the test suite with:

```bat
ctest --test-dir build -C Release --output-on-failure
```

External libraries (bundled under `3rdparty/`):
- MinHook (function hooking)
- Microsoft Detours (Win32 API interception)
- Dear ImGui (UI)
- nlohmann/json (mission pack parsing)
- DirectX SDK (D3D9 overlay rendering; system components)

---

**Compatibility**
- The mod fully tested on:
  - Vanilla EFZ (no Revival, launched via efz.exe)
  - Eternal Fighter Zero -Revival- 1.02e/1.02g/1.02f/1.02h!!!/1.02i!!!/1.02j
- On other versions, the mod should work fine as well but some features might not work properly.

Volume and music fades are handled by EFZ and Revival. The training mod keeps
the Practice OST selector and menu sounds, but no longer overrides BGM or SE
volume. Old volume settings in its configuration file are ignored.

---

**Special Thanks**
- fishshapedfish - early tables and references as well as consultations.
- Ev.Geniy, yagelbagel, Micro and others - testing and feedback

---

**License**
- This project is provided for educational purposes. Eternal Fighter Zero is property of Twilight Frontier and its respective owners.
- Fonts embedded in the DLL keep their own licenses:
  - ITC Bolt (`assets/fonts/ITC Bolt.ttf`): fonts made from [Web Fonts](http://www.onlinewebfonts.com) are licensed by CC BY 4.0. Vertical metrics were adjusted; see `assets/fonts/ITC Bolt License.txt`.
  - Noto Sans CJK JP subset (`assets/fonts/NotoSansJP-subset.ttf`): © 2014-2021 Adobe, with Reserved Font Name 'Source', SIL Open Font License 1.1; see `assets/fonts/OFL-NotoSansCJK.txt`.

---

## For modders and developers

- [How it works](docs/HOW_IT_WORKS.md): a tour of every subsystem, the repository
  map, and where to make common changes.
- Missions and tutorials are experimental and not in release builds; configure with
  `-DEFZ_ENABLE_EXPERIMENTAL_TRIAL_TUTORIAL=ON` to build them.
- [Overlay reset contract](docs/displaymanager-reset-contract.md): how this mod's
  ImGui backend cooperates when another mod (EfzDisplayManager) resets the
  Direct3D 9 device (`EFZ_QueryOverlayResetApiV1`).

### Notes for maintainers

- Code comments carry short, load-bearing constraints only (offsets, byte
  layouts, safety rules, cross-references). Explanations of how a subsystem
  works belong in `docs/HOW_IT_WORKS.md`, not in the code.
- The exported headers other mods build against (`include/compat/`,
  `include/utils/efz_netplay_state.h`) are cross-mod ABI:
  change them deliberately and bump the ABI version, not casually.

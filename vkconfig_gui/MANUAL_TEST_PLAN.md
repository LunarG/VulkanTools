# Vulkan Configurator Manual Test Plan

This plan is written so that each case can be executed by a human **or** by Claude (using computer use for GUI steps and a shell for verification). Every case has an objective pass/fail check against files, the registry, CLI output or the Vulkan Loader's behavior. Screenshots are only used to confirm a GUI step was performed, never as the pass criterion.

Cases tagged **[Human]** require visual judgment and are not Claude-verifiable.

## 1. Reference: what Vulkan Configurator writes

| Artifact | Windows | Linux |
|---|---|---|
| Vulkan Configurator state | `%LOCALAPPDATA%\LunarG\vkconfig\vkconfig.json` | `~/.local/share/vulkan/lunarg-vkconfig/vkconfig.json` |
| Stored configurations | `%LOCALAPPDATA%\LunarG\vkconfig\configurations\*.json` | `~/.local/share/vulkan/lunarg-vkconfig/configurations/*.json` |
| Loader settings (override) | `%LOCALAPPDATA%\LunarG\vulkan\vk_loader_settings.json` | `~/.local/share/vulkan/loader_settings.d/vk_loader_settings.json` |
| Layer settings (global) | `%LOCALAPPDATA%\LunarG\vkconfig\override\vk_layer_settings.txt` (or `VK_LAYER_SETTINGS_PATH`) | `~/.local/share/vulkan/settings.d/vk_layer_settings.txt` (or `VK_LAYER_SETTINGS_PATH`) |
| Layer settings (per executable) | `<executable working folder>\vk_layer_settings.txt` | same |
| Registry (Windows only) | `HKCU\SOFTWARE\Khronos\Vulkan\LoaderSettings` and `...\Vulkan\Settings`, value name = file path, `REG_DWORD 0`. **HKLM** instead when vkconfig runs elevated. | n/a |

Sources: `vkconfig_core/path.cpp`, `vkconfig_core/configurator.cpp` (`WriteLoaderSettings`, `Override`, `Surrender`, `Reset`), `vkconfig_core/registry.cpp`.

`vk_loader_settings.json` shape (see `Configurator::CreateJsonSettingObject`):

```json
{
  "file_format_version": "1.0.0",
  "settings_array": [
    {
      "app_keys": ["<exe path>"],            // only when the scope is not "Any Running Vulkan Executable"
      "layers": [ { "name": "...", "path": "...", "treat_as_implicit_manifest": false, "control": "on|off|auto" },
                  { "control": "unordered_layer_location" } ],
      "stderr_log": [ ... ],
      "device_configurations": [ ... ]        // only when a physical device is forced
    }
  ]
}
```

Layer control tokens: `auto`, `on`, `off` (`discard` layers are omitted). GUI labels: *Auto*, *Enable*, *Disable*, *Discard*.

Executable scope (Preferences / Configurations tab): *Any Running Vulkan Executable* (`ANY`), *All Enabled Vulkan Executables* (`ALL`), *Per Vulkan Working Directory* (`PER`).

## 2. Environment and safety

Tests change **machine-wide** Vulkan Loader state for the current user. Run them on a test machine or account, or back up first.

### 2.1 Preflight (run once)

```powershell
$VK  = "$env:LOCALAPPDATA\LunarG"
$BAK = "$env:TEMP\vkconfig-test-backup-$(Get-Date -Format yyyyMMdd-HHmmss)"
New-Item -ItemType Directory -Force $BAK | Out-Null
if (Test-Path "$VK\vkconfig") { Copy-Item -Recurse "$VK\vkconfig" "$BAK\vkconfig" }
if (Test-Path "$VK\vulkan")   { Copy-Item -Recurse "$VK\vulkan"   "$BAK\vulkan" }
reg export "HKCU\SOFTWARE\Khronos\Vulkan" "$BAK\khronos_hkcu.reg" /y
reg export "HKCU\SOFTWARE\LunarG" "$BAK\lunarg_hkcu.reg" /y   # QSettings: `vkconfig reset` clears these
$BAK
```

Check the binaries under test are current: compare the `vkconfig.exe` / `vkconfig-gui.exe` timestamps with `git log -1 --format=%cd`. Rebuild with the CMake the build folder was configured with (`CMAKE_COMMAND` in `build/CMakeCache.txt`), not whichever `cmake` is first on `PATH`.

Record:
- `vkconfig version` output and the commit under test (`git rev-parse HEAD`)
- `$env:VULKAN_SDK` and whether the Validation layer and `VK_LAYER_LUNARG_monitor` are found by `vkconfig layers --list`
- `vulkaninfo --summary` GPU list
- Whether the shell is elevated (determines HKCU vs HKLM)

### 2.2 Reset between cases

Unless a case says otherwise, start from a clean state:

```powershell
vkconfig reset --hard
```

Verify the clean state:

```powershell
Test-Path "$env:LOCALAPPDATA\LunarG\vulkan\vk_loader_settings.json"       # expect False
Test-Path "$env:LOCALAPPDATA\LunarG\vkconfig\override\vk_layer_settings.txt" # expect False
reg query "HKCU\SOFTWARE\Khronos\Vulkan\LoaderSettings" 2>$null             # expect no vkconfig path values
```

### 2.3 Helpers used by the checks

```powershell
function Get-LoaderSettings { Get-Content "$env:LOCALAPPDATA\LunarG\vulkan\vk_loader_settings.json" -Raw | ConvertFrom-Json }
function Get-LayerSettings  { Get-Content "$env:LOCALAPPDATA\LunarG\vkconfig\override\vk_layer_settings.txt" }
function Get-VkconfigState  { Get-Content "$env:LOCALAPPDATA\LunarG\vkconfig\vkconfig.json" -Raw | ConvertFrom-Json }
# Which layers the loader actually activates for a real Vulkan application:
function Get-ActiveLayers   { $env:VK_LOADER_DEBUG = "layer"; vulkaninfo --summary 2>&1 | Out-String; Remove-Item Env:VK_LOADER_DEBUG }
```

`Get-ActiveLayers` is the end-to-end check: grep its output for the layer name (e.g. `VK_LAYER_KHRONOS_validation`). The exact loader log wording differs between loader versions, so match on the layer name, not a full line.

### 2.4 Restore (run at the end)

```powershell
vkconfig reset --hard
Remove-Item -Recurse -Force "$env:LOCALAPPDATA\LunarG\vkconfig", "$env:LOCALAPPDATA\LunarG\vulkan" -ErrorAction SilentlyContinue
Copy-Item -Recurse "$BAK\vkconfig" "$env:LOCALAPPDATA\LunarG\vkconfig" -ErrorAction SilentlyContinue
Copy-Item -Recurse "$BAK\vulkan"   "$env:LOCALAPPDATA\LunarG\vulkan"   -ErrorAction SilentlyContinue
reg import "$BAK\khronos_hkcu.reg"
reg import "$BAK\lunarg_hkcu.reg"
```

### 2.5 Rules learned from running the plan

- **The CLI refuses to run while the GUI is open** (`Vulkan Configurator GUI is running which is incompatible with Vulkan Configurator command line`). Close the GUI before every CLI verify step. File, registry and `vulkaninfo` checks are fine while it runs.
- **Close the GUI gracefully.** Force-killing it makes the next CLI run print `crashed during last run...`. Use `(Get-Process vkconfig-gui).CloseMainWindow()`, which only works once the main window exists.
- **GUI startup has a time limit.** The main window must appear within 60 s (Debug) or 15 s (Release). Wait for it by polling `(Get-Process vkconfig-gui).MainWindowTitle`; no title by the limit is a **Fail** for the case, not a reason to keep waiting.
- **Without computer use**, the GUI can be read and partly driven with Windows UI Automation (`System.Windows.Automation`): list controls, toggle checkboxes (`TogglePattern`), read selection. On the configurations list, `SelectionItemPattern.Select()` changes the selection but does **not** fire `currentRowChanged`, so vkconfig ignores it: use keyboard navigation (Home / Down) instead, and only after checking vkconfig is the foreground window. The settings tree, drag-and-drop and file dialogs remain out of reach; those cases are **Blocked**.
- The loader's `VK_LOADER_DEBUG=layer` output contains `Insert instance layer "<name>"` and `Inserted device layer "<name>"` (loader shipped with SDK 1.4.370 beta); match on those when available, on the bare layer name otherwise.

## 3. Test cases

Format: **Steps** (GUI or CLI), **Expect**, **Verify** (commands whose output decides pass/fail).

### A. Startup and persistence

**A1. First launch after hard reset**
- Steps: `vkconfig reset --hard`; launch `vkconfig-gui`; wait for the main window (time limit in 2.5); close it with `CloseMainWindow()`.
- Expect: main window within the time limit; no crash; `vkconfig.json` created on exit; built-in configurations present.
- Verify: `Test-Path` on `vkconfig.json` is True; `vkconfig loader --list` lists *API dump*, *API dump with Validation*, *Crash Diagnostic*, *Disable All Vulkan Layers*, *Discard Ordering and Enabling Layers*, *Frame Capture*, *Performance Overview*, *Portability*, *Validation*.

**A2. State persists across restart**
- Steps: in *Vulkan Layers Configuration*, select *Validation*; switch to *Preferences* tab; close vkconfig; relaunch.
- Expect: *Validation* still selected; same tab restored.
- Verify: `Get-VkconfigState | ConvertTo-Json -Depth 10 | Select-String Validation` matches before and after relaunch.

**A3. Soft reset keeps user configurations, hard reset removes them**
- Steps: create a user configuration (duplicate *Validation* as `TestCfg`); run `vkconfig reset --soft`; check; run `vkconfig reset --hard`; check.
- Verify: after soft, `vkconfig loader --list` still contains `TestCfg`; after hard, it does not. A backup of `vkconfig.json` is left next to the original after each reset (`Path::Backup()`).

### B. Layers override (Configurations tab)

**B1. Enable a built-in configuration**
- Steps: scope *Any Running Vulkan Executable*; select *Validation*; ensure layers override is on.
- Expect: loader settings file written and registered.
- Verify:
  - `(Get-LoaderSettings).settings_array[0].layers | ? name -eq VK_LAYER_KHRONOS_validation | % control` → `on`
  - `(Get-LoaderSettings).settings_array[0].app_keys` → empty / absent
  - `reg query "HKCU\SOFTWARE\Khronos\Vulkan\LoaderSettings"` contains the `vk_loader_settings.json` path
  - `Get-ActiveLayers` output contains `VK_LAYER_KHRONOS_validation`

**B2. Performance Overview built-in configuration** (new in 3.5.3)
- Steps: select *Performance Overview*.
- Verify: `VK_LAYER_LUNARG_monitor` has `control` = `on` in loader settings; `Get-ActiveLayers` contains `VK_LAYER_LUNARG_monitor`; run `vkcube` and visually confirm the FPS title overlay **[Human]**.

**B3. Disable All Vulkan Layers**
- Steps: select *Disable All Vulkan Layers*.
- Verify: every entry in `layers` has `control` = `off` or is `unordered_layer_location`; `Get-ActiveLayers` contains no explicit layer names from `vkconfig layers --list`.

**B4. Layer control values**
- Steps: duplicate *Validation*; for one layer cycle the control through *Auto*, *Enable*, *Disable*, *Discard*.
- Verify after each: the layer's `control` is `auto`, `on`, `off`, and for *Discard* the layer is absent from `layers`.

**B5. Layer ordering**
- Steps: in a user configuration with *API dump* and *Validation* both enabled, drag *API dump* above *Validation*, then below.
- Verify: the order of `name` entries in `layers` matches the GUI order after each move.

**B6. Turn the override off (surrender)**
- Steps: turn off the layers override in the GUI.
- Verify: global `vk_layer_settings.txt` no longer exists; `Get-ActiveLayers` contains no layers enabled only by vkconfig. `vk_loader_settings.json` and its registry value may remain (other override areas: devices, loader log); with nothing else overridden it holds `"settings_array": [ {} ]`. Turning the override back on re-applies the previous configuration.

**B7. Override survives vkconfig exit (no system tray)**
- Steps: B1, then close vkconfig with system tray disabled in *Preferences*.
- Verify: with the system tray off, closing vkconfig removes both override files and their registry values (observed in 3.5.3). Flag any change from that.

### C. Layer settings (`vk_layer_settings.txt`)

For each case: select a user configuration with `VK_LAYER_KHRONOS_validation` enabled, change one setting in the settings tree, then grep `Get-LayerSettings`. Keys are `<namespace>.<setting key>` where namespace is the lowercase layer key without `VK_LAYER_` (e.g. `khronos_validation.`).

| ID | Widget type | Action | Verify |
|---|---|---|---|
| C1 | bool | toggle a boolean setting | line `khronos_validation.<key> = true/false` flips |
| C2 | enum | change an enum setting | line value matches the enum token |
| C3 | flags | tick two flags | value contains both tokens, comma-separated |
| C4 | int | enter a value, then an out-of-range value | in-range value written; out-of-range rejected or clamped (record which) |
| C5 | float | enter a decimal value | written value parses to the same float |
| C6 | string | enter text with spaces | value written unchanged |
| C7 | list | add and remove list entries | value lists exactly the remaining entries |
| C8 | filesystem | pick a log file path | path written; directory exists |
| C9 | frames | enter `0-5,10` style value | value written unchanged; invalid input rejected |
| C10 | reset | click the layer setting reset button | all settings return to manifest defaults: `Get-LayerSettings` matches a baseline captured before C1 with `vkconfig settings --generate txt --configuration <cfg> --output "$env:TEMP\baseline.txt"` |
| C11 | preset | choose a layer preset, then reset | preset label shows the preset name, not *User-Defined Settings*, when defaults match a preset (3.5.3 fix) **[screenshot check]** |
| C12 | external file toggle | toggle the single "external `vk_layer_settings.txt`" action (3.5.3) | vkconfig stops writing / resumes writing the global file; no stale file left behind |

**C13. CLI parity for layer settings**
- Steps: after C1–C9, run `vkconfig settings --generate txt --configuration <cfg> --output "$env:TEMP\cli_settings.txt"`.
- Verify: `Compare-Object (Get-LayerSettings) (Get-Content "$env:TEMP\cli_settings.txt")` reports no differences apart from comments/header lines.

### D. Executable scopes and the executables list

**D1. All Enabled Vulkan Executables**
- Steps: scope *All Enabled Vulkan Executables*; add `vkcube.exe` and `vulkaninfo.exe`; disable `vulkaninfo.exe`; select *Validation*.
- Verify: `settings_array` contains a global object plus one entry whose `app_keys` contains the `vkcube.exe` path; no entry for `vulkaninfo.exe`. `Get-ActiveLayers` (vulkaninfo) does **not** show the Validation layer.

**D2. Per Vulkan Working Directory**
- Steps: scope *Per Vulkan Working Directory*; assign *Validation* to `vkcube.exe` and *API dump* to `vulkaninfo.exe`, both enabled.
- Verify: two `settings_array` entries with the right `app_keys` and layers; `vk_layer_settings.txt` exists in each executable's working folder.

**D3. Removing executables while all are enabled** (regression for `9c604c4c1`)
- Steps: scope *All Enabled Vulkan Executables*; add three executables, all enabled; remove them one by one until the list is empty; add one back.
- Verify: no crash (process still running: `Get-Process vkconfig-gui`); final `settings_array` reflects only the remaining executable.

**D4. Per-directory cleanup on surrender**
- Steps: after D2, turn off the override.
- Verify: per-executable `vk_layer_settings.txt` files are removed (`Configurator::Surrender`).

**D5. Missing executable path**
- Steps: add an executable, then rename the file on disk; re-apply the configuration.
- Verify: vkconfig log contains `Executable path not found`; no crash.

### E. Vulkan Layers Available tab

**E1. Add a user layer path**
- Steps: add a folder containing a copy of a valid layer manifest.
- Verify: `vkconfig layers --path` lists the folder and the layer; the layer appears in the Configurations tab.

**E2. Invalid manifest reporting** (3.5.3)
- Steps: add a folder containing a manifest with a schema error; relaunch.
- Verify: an invalid-manifest message appears on each launch until "Do not show again" is checked **[screenshot check]**; after checking it, relaunch shows no message for that manifest; `vkconfig.json` records the hidden message.

**E3. Same layer, different paths** (3.5.3 fix)
- Steps: add two folders containing the same layer with the same API version.
- Verify: both entries are listed with their last-modified dates; `vkconfig layers --list-verbose` shows both paths.

**E4. `VULKAN_SDK` unset** (3.5.3 fix)
- Steps: launch vkconfig from a shell with `Remove-Item Env:VULKAN_SDK`.
- Verify: no attempt to create a `${VULKAN_SDK}` directory (no new folder literally named `${VULKAN_SDK}` or rooted at `\Bin` in the working dir); no crash.

### F. Vulkan Drivers tab

**F1. Force a physical device**
- Steps: on a multi-GPU machine, select a specific device.
- Verify: `device_configurations` in loader settings names that device; `vulkaninfo --summary` reports only that GPU (or it first, depending on mode — record).

**F2. Additional driver path**
- Steps: enable driver override with an additional driver manifest path.
- Verify: loader settings contain `additional_drivers` with that `path`.

### G. Diagnostics, loader log, documentation

**G1. Loader log via vkconfig**
- Steps: enable loader log levels in the GUI.
- Verify: `stderr_log` in loader settings lists the selected levels; running `vulkaninfo --summary` (without `VK_LOADER_DEBUG`) prints loader messages.

**G2. Documentation generation**
- Steps: `vkconfig settings --generate html|markdown|bash|bat|hpp|hxx --configuration Validation --output-dir "$env:TEMP\vkgen_<mode>"` (one directory per mode). `vkconfig doc` is deprecated and exits 1.
- Verify: each expected file exists and is non-empty; the `.hpp` compiles: `cl /c /std:c++17 /I"$env:VULKAN_SDK\Include" <a .cpp that includes it>`.

**G3. Diagnostics tab**
- Steps: open the Diagnostics tab.
- Verify: displayed text contains the vkconfig version, loader version and GPU names that match `vulkaninfo --summary` **[screenshot check]**.

### H. CLI coverage

| ID | Command | Verify |
|---|---|---|
| H1 | `vkconfig version` | prints version; exit code 0 |
| H2 | `vkconfig help`; `vkconfig layers` (no args) | `help`: usage, exit 0. `layers` alone: "Invalid 'layers' command usage" plus usage, non-zero exit |
| H3 | `vkconfig layers --list-verbose` | lists layers, does **not** print help (3.5.3 fix) |
| H4 | `vkconfig loader --override Validation` then `--surrender` | file and registry checks as B1 / B6 |
| H5 | `vkconfig loader --export Validation "$env:TEMP\v.json"`, `--delete <copy>`, `--import "$env:TEMP\v.json"` | round-trip: imported configuration identical to exported JSON (ignoring name) |
| H6 | `vkconfig loader --override <nonexistent>` | non-zero exit code, error message, no files written |
| H7 | `vkconfig settings --generate txt --configuration Validation --output <file> --dry-run` | the requested `<file>` **is** written; the system override files, registry values and `vkconfig.json` are unchanged (compare before and after) |

### I. Preferences and system tray

**I1. Theme** **[Human]** — force light/dark; check readability of every tab.

**I2. System tray** — enable *keep running in system tray*; close the main window.
- Verify: `Get-Process vkconfig-gui` still running; tray menu lets you select a configuration, physical device and loader log; each selection is reflected in loader settings (same checks as B1, F1, G1).

**I3. Application Launcher** — set `vkcube` with arguments; launch; exit vkconfig; relaunch.
- Verify: launcher output shows the loader/layer log; arguments are kept after restart (3.5.2 fix): present in `vkconfig.json`.

### J. Human-only

- **[Human]** High-DPI scaling (125 %, 150 %, 200 %) and window resizing/docking on every tab.
- **[Human]** Tooltips and status text are readable and correct.
- **[Human]** macOS: app bundle runs without a system-wide loader (3.5.3); Dock icon hidden when in tray.
- **[Human]** Linux: dark-mode message only shown when expected.

## 4. Running with Claude

1. Ask Claude to run section 2.1 and record the environment.
2. For each case, Claude performs GUI steps via computer use (screenshot before and after each step), then runs the **Verify** commands.
3. Claude records the result in the table below with the command output that decided it. Any case that needed a judgment call is marked *Needs review*, not *Pass*.
4. Claude runs section 2.4 at the end and confirms the backup was restored.

### Results template

| ID | Result (Pass / Fail / Blocked / Needs review) | Evidence (command + key output) | Notes |
|---|---|---|---|
| A1 | | | |
| ... | | | |

Record: vkconfig commit, Vulkan SDK version, loader version, OS build, GPU(s), elevated or not.

# Vulkan Configurator Manual Test Plan

This plan is executed and verified by Claude alone, on Windows, macOS or Linux, with no step for a person. Claude decides each case from files, the registry (Windows), CLI output, the Vulkan Loader's behavior, or text read from the GUI:

- **Windows**: the GUI is driven through Windows UI Automation and guarded mouse input.
- **macOS**: the GUI is driven by a test library loaded in a local build of `vkconfig-gui` ([`unix/vkconfig_driver.mm`](unix/vkconfig_driver.mm)), through Python helpers ([`unix/vkdrive.py`](unix/vkdrive.py)). It needs neither the Accessibility nor the Screen Recording permission.
- **Linux**: the same test library and helpers, loaded with `LD_PRELOAD`. It works the same with Wayland and X11.

The cases of section 3 are written for Windows. They apply to macOS and Linux with the translation of sections 2.6 and 2.7; a **macOS** or **Linux** line in a case gives what differs.

Cases tagged **[image check]** are decided by Claude reading a PNG capture of the vkconfig window (`Save-VkWindowPng` on Windows, section 2.3; `Gui.grab()` on macOS, section 2.6), for example to check colors or readability.

Out of scope because Claude cannot verify them in this setup: high-DPI scaling (a system display setting), tooltip wording (not exposed to UI Automation), a real mouse drag on macOS and Linux (B5), and the click on the system tray icon on macOS and Linux (I2).

## 1. Reference: what Vulkan Configurator writes

| Artifact | Windows | macOS | Linux |
|---|---|---|---|
| Vulkan Configurator state | `%LOCALAPPDATA%\LunarG\vkconfig\vkconfig.json` | same as Linux | `~/.local/share/vulkan/lunarg-vkconfig/vkconfig.json` |
| Stored configurations | `%LOCALAPPDATA%\LunarG\vkconfig\configurations\*.json` | same as Linux | `~/.local/share/vulkan/lunarg-vkconfig/configurations/*.json` |
| Loader settings (override) | `%LOCALAPPDATA%\LunarG\vulkan\vk_loader_settings.json` | same as Linux | `~/.local/share/vulkan/loader_settings.d/vk_loader_settings.json` |
| Layer settings (global) | `%LOCALAPPDATA%\LunarG\vkconfig\override\vk_layer_settings.txt` (or `VK_LAYER_SETTINGS_PATH`) | same as Linux | `~/.local/share/vulkan/settings.d/vk_layer_settings.txt` (or `VK_LAYER_SETTINGS_PATH`) |
| Layer settings (per executable) | `<executable working folder>\vk_layer_settings.txt` | same | same |
| Registry (Windows only) | `HKCU\SOFTWARE\Khronos\Vulkan\LoaderSettings` and `...\Vulkan\Settings`, value name = file path, `REG_DWORD 0`. **HKLM** instead when vkconfig runs elevated. | n/a | n/a |
| Window layout, last folders (`QSettings`) | `HKCU\SOFTWARE\LunarG` | `com.lunarg.vkconfig` preferences (`defaults export com.lunarg.vkconfig -`) | `~/.config/LunarG/vkconfig.conf` |
| Single instance lock | named pipe, gone with the process | `$TMPDIR/vkconfig_single_instance` socket file | `$TMPDIR/vkconfig_single_instance` socket file, `/tmp` when `TMPDIR` is not set |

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
      "device_configurations": [ ... ]        // only when the GUI overrides the physical devices, never written by the CLI
    }
  ]
}
```

Layer control tokens: `auto`, `on`, `off` (`discard` layers are omitted). GUI labels: *Auto*, *Enable*, *Disable*, *Discard*.

Executable scope (Preferences / Configurations tab): *Any Running Vulkan Executable* (`ANY`), *All Enabled Vulkan Executables* (`ALL`), *Per Vulkan Working Directory* (`PER`).

## 2. Environment and safety

Tests change **machine-wide** Vulkan Loader state for the current user. Run them on a test machine or account, or back up first.

**Run a single Vulkan Configurator instance at a time.** Every instance writes the same loader and layer settings files, so a second one silently replaces the configuration of the first. Before each case, check that no other `vkconfig-gui` is running, including one hidden in the system tray and one left by a failed case. Only case A4 starts a second instance, to check that vkconfig refuses it.

Sections 2.1 to 2.5 are for Windows. On macOS, use section 2.6 instead, on Linux sections 2.6 and 2.7, and read the rules of 2.5 that are not about UI Automation or PowerShell.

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

Set `$env:VULKAN_SDK` explicitly in the shell that starts vkconfig, to the SDK under test: the machine-wide value may point to another SDK, and the GUI inherits it (`${VULKAN_SDK}` and `${VULKAN_BIN}` in the Diagnostics tab show which one it used).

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

Window capture for **[image check]** cases. `PrintWindow` renders the window even when other windows cover it; Claude then opens the PNG with its file Read tool and judges it:

```powershell
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class Cap {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
}
"@
[void][Cap]::SetProcessDPIAware()
function Save-VkWindowPng([string]$Path) {
    $h = (Get-Process vkconfig-gui | Select-Object -First 1).MainWindowHandle
    $r = New-Object Cap+RECT; [void][Cap]::GetWindowRect($h, [ref]$r)
    # On a scaled monitor, GetWindowRect can return logical units while PrintWindow renders physical pixels
    $s = [Cap]::GetDpiForWindow($h) / 96.0
    $bmp = New-Object System.Drawing.Bitmap ([int](($r.R - $r.L) * $s)), ([int](($r.B - $r.T) * $s))
    $g = [System.Drawing.Graphics]::FromImage($bmp); $hdc = $g.GetHdc()
    [void][Cap]::PrintWindow($h, $hdc, 2)   # PW_RENDERFULLCONTENT
    $g.ReleaseHdc($hdc); $g.Dispose(); $bmp.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
}
```

UI Automation and the mouse input use the same coordinates, so the rectangles of UI Automation can be clicked directly. When the capture was scaled by `s`, the pixel `(x, y)` of the capture is at `(Left + x / s, Top + y / s)` on the screen, with `Left` and `Top` from `GetWindowRect`.

`Get-ActiveLayers` is the end-to-end check: grep its output for the layer name (e.g. `VK_LAYER_KHRONOS_validation`). The exact loader log wording differs between loader versions, so match on the layer name in a loader log line (`Insert instance layer "<name>"` with a recent loader). The layer name alone is not enough: `vulkaninfo --summary` also lists every installed layer.

### 2.4 Restore (run at the end)

```powershell
vkconfig reset --hard
Remove-Item -Recurse -Force "$env:LOCALAPPDATA\LunarG\vkconfig", "$env:LOCALAPPDATA\LunarG\vulkan" -ErrorAction SilentlyContinue
Copy-Item -Recurse "$BAK\vkconfig" "$env:LOCALAPPDATA\LunarG\vkconfig" -ErrorAction SilentlyContinue
Copy-Item -Recurse "$BAK\vulkan"   "$env:LOCALAPPDATA\LunarG\vulkan"   -ErrorAction SilentlyContinue
Remove-Item -Recurse -Force HKCU:\SOFTWARE\LunarG -ErrorAction SilentlyContinue   # `reg import` only adds values
reg import "$BAK\khronos_hkcu.reg"
reg import "$BAK\lunarg_hkcu.reg"
```

Check each `Remove-Item` really removed its folder before copying (`-ErrorAction Stop`, then `Test-Path`): a short-lived file lock can leave the folder in place, and `Copy-Item` then nests the backup inside it (`LunarG\LunarG`). Don't name another variable `$bak`: it is the same variable as `$BAK`, and the copy then finds no backup. Finish by comparing file hashes and the `reg export` of `HKCU\SOFTWARE\LunarG` with the backup.

### 2.5 Rules learned from running the plan

- **The CLI refuses to run while the GUI is open** (`Vulkan Configurator GUI is running which is incompatible with Vulkan Configurator command line`). Close the GUI before every CLI verify step. File, registry and `vulkaninfo` checks are fine while it runs.
- **Close the GUI gracefully.** Force-killing it makes the next CLI run print `crashed during last run...`. Use `(Get-Process vkconfig-gui).CloseMainWindow()`, which only works once the main window exists.
- **GUI startup has a time limit.** The main window must appear within 60 s (Debug) or 15 s (Release). Wait for it by polling `(Get-Process vkconfig-gui).MainWindowTitle`; no title by the limit is a **Fail** for the case, not a reason to keep waiting.
- **A message box can block the main window at startup or on exit.** List the top-level windows of the process before deciding that vkconfig hangs:
  - *A new version of the Vulkan SDK is available*: shown after a hard reset when the machine is online and a newer SDK exists. Press *No*: *Yes* starts a download. It is not a failure.
  - *Vulkan Configurator crashed during last run...*: shown after a killed instance. Answer *No*.
  - A C++ runtime assertion box (Debug build): this is a **Fail**, record the expression.
- **If no physical device is visible any more**, the CLI refuses every command except `loader --surrender` and `reset`. Run one of them to recover. In versions where they also fail, start and close the GUI, or delete `vk_loader_settings.json`.
- **Drive the GUI with Windows UI Automation** (`System.Windows.Automation`):
  - Find widgets by Qt object name: UI Automation exposes the widget path as `AutomationId` (e.g. `...tab_configurations...configurations_list`), so match `AutomationId -like "*.<objectName>"`. Labels change between versions; object names rarely do.
  - Widgets of a hidden tab are not in the automation tree. Select the tab first (`SelectionItemPattern.Select()` on the `TabItem` works for tabs).
  - Checkboxes: `TogglePattern`. Line edits: `ValuePattern`. Buttons and message box buttons: `InvokePattern`.
  - On the configurations list, `SelectionItemPattern.Select()` and `InvokePattern.Invoke()` change nothing in vkconfig (no `currentRowChanged`), and `SetFocus()` on the list throws `ElementNotAvailableException`. Since 3.5.3-20261211 keyboard focus lands on the layers display mode combo box, so Home/Down keys change that combo box instead. Select a configuration with a real mouse click at the item's `BoundingRectangle` center, after checking that `WindowFromPoint` at that point belongs to the vkconfig process.
  - Message boxes are separate top-level windows of the vkconfig process: list them with a `ProcessIdProperty` condition on the root's children, read their `Text` elements, press their buttons with `InvokePattern`. A message box parented to the main window, such as *Vulkan Configurator will remain in the system tray*, is a child `Window` of the main window instead: look for both.
  - The layer settings tree does not expose its setting widgets, and its rows have no names. Find the setting in a window capture, then click inside the matching `TreeItem` row: UI Automation gives each row's `BoundingRectangle`, and the capture shows which row holds which setting. Read the result from the files, not from the tree.
  - Drag-and-drop: the same guarded mouse input, with the button held down while moving between the two items' rectangles.
  - Native file dialogs: avoid them. A line edit plus Enter usually does the same (see E1).
  - Text in read-only views is readable: the Diagnostics log is the `ValuePattern` value of `diagnostic_status_text`, and combo boxes report their current text (`configurations_presets`).
  - Tooltips are not exposed (`HelpText` is empty), so tooltip text is not checked.
- **Seed `vkconfig.json` only while vkconfig is closed**, preferably with Python `json`. In PowerShell 5.1, `Set-Content -Encoding utf8` adds a BOM, quotes inside native-command arguments are stripped, and variable names are case-insensitive (`$j` overwrites `$J`). After seeding, read the file back and check the seeded values are there. The GUI saves `vkconfig.json` on startup and again on exit.
- The *Per Vulkan Working Directory* and *All Enabled* scopes need `interface.PREFERENCES.layers_show_scope` = `true` to be visible; seed both.
- `vkconfig loader --import` names the configuration `<name> (Imported)`, and `<name> (Imported) (2)` on a second import. Use that name for later `--export` and `--delete`.
- The loader's `VK_LOADER_DEBUG=layer` output contains `Insert instance layer "<name>"` and `Inserted device layer "<name>"` (loader shipped with SDK 1.4.370 beta); match on those when available, on a `LAYER:` line with the layer name otherwise.
- **An invalid int or float value shows its message 2 s after the last key**, and Enter does nothing. Wait at least 3 s before reading the message boxes, and don't press Enter while a message may come: it presses the default button, *Yes*, which writes the default value. Select the field text with Ctrl+A and type the new value over it, so that no empty value is entered in between.
- With a static Qt, as in the SDK, a Qt plugin can't be loaded in `vkconfig-gui`: drive it with UI Automation only.
- On Windows 10, UI Automation doesn't expose the icons of the notification area (I2). The vkconfig icon can be in the hidden icons: click the chevron (the `Button` window at the left of `TrayNotifyWnd`), capture the `ToolbarWindow32` of `NotifyIconOverflowWindow` to find the icon, and right-click it. Before each click, check with `WindowFromPoint` that the point is in the expected taskbar window: the overflow closes on its own. An instance that was killed or crashed can leave a stale icon, which goes away when the mouse moves over it. After a choice, open the menu again and check which items are checked.
- PowerShell 5.1 turns the stderr lines of a native command into errors when `$ErrorActionPreference` is `Stop`, and stops reading its output: the command can be terminated before vkconfig saves `vkconfig.json`, and the next GUI start shows *crashed during last run*. Run `vkconfig` and `vulkaninfo` with `$ErrorActionPreference = 'Continue'`.

### 2.6 macOS

#### Build and set up

Build the commit under test with CMake, Debug, with the Qt version the driver is built with. The driver can't be loaded in the notarized application of the SDK (hardened runtime), so the packaged application is not covered.

```bash
export VKC_TEST_ROOT=/tmp/vkc                      # throwaway folder, short: it holds Unix sockets
export VKC_BUILD="$PWD/build"
export VULKAN_SDK="$HOME/VulkanSDK/<version>/macOS"
export VKC_DRIVER="$VKC_TEST_ROOT/vkconfig_driver.dylib"
mkdir -p "$VKC_TEST_ROOT"
automation/unix/build_driver_macos.sh "$HOME/Qt/<version>/macos" "$VKC_DRIVER"
```

Record the same information as in 2.1, with `sw_vers`, `vulkaninfo --summary` and the driver in use (KosmicKrisp or MoltenVK).

#### Isolation, backup and restore

No backup step is needed:
- `vkdrive.py` runs vkconfig and the Vulkan applications with `HOME` and `TMPDIR` in `VKC_TEST_ROOT`, so the files of the user are never touched.
- The `com.lunarg.vkconfig` preferences are **not** isolated by `HOME`: macOS reads them through `cfprefsd`. `vkconfig reset` clears them. Importing `vkdrive.py` backs them up (also as a `.plist` file in `VKC_TEST_ROOT`), and they are restored on exit, when every remaining test instance is also killed. If Python itself is killed, run `defaults import com.lunarg.vkconfig <the .plist file>` with vkconfig closed.

#### Helpers

```python
import sys
sys.path.insert(0, "automation/unix")
from vkdrive import *

reset()                                            # vkconfig reset --hard
gui = Gui()                                        # start and wait for the main window
gui.select("Validation")                           # click in the configurations list
gui.set_setting("CPU Centric Validation > Synchronization", True)
print(layer_settings()["khronos_validation.validate_sync"], active_layers())
print(gui.close())                                 # exit code
```

| Windows | macOS |
|---|---|
| `vkconfig ...` | `cli(...)` returns the exit code and the output |
| `Get-LoaderSettings`, `Get-LayerSettings`, `Get-VkconfigState` | `loader_settings()`, `layer_settings()`, `state()` |
| `Get-ActiveLayers` | `active_layers()`, or `active_layers(<executable>, cwd=<folder>)` |
| Registry checks | none: check that the files exist, `os.path.exists(LOADER)` and `os.path.exists(LAYER)` |
| Seed `vkconfig.json` | `seed(lambda state: ...)` with vkconfig closed. Start and close the GUI once after `reset()` to create the file |
| UI Automation patterns | `gui.get`, `gui.set`, `gui.click`, `gui.tab`, `gui.context`, `gui.message`, by Qt object name. `gui.send("tree", name=...)` lists the child widgets, `gui.send("qwindows")` every Qt window |
| `Get-Process vkconfig-gui`, `CloseMainWindow()` | `gui.p.poll() is None`, `gui.close()` |
| `Save-VkWindowPng` | `gui.grab(path)` |
| `vkcube.exe`, `vulkaninfo.exe` | `/Applications/vkcube.app/Contents/MacOS/vkcube` (`CUBE`), `$VULKAN_SDK/bin/vulkaninfo` (`INFO`) |
| `$env:TEMP` | `ROOT` |

#### Rules learned from running the plan on macOS

- **Match `Insert instance layer "<name>"`**, as `active_layers()` does. The bare layer name is always in the output of `vulkaninfo`, which lists the available layers.
- Message box titles are empty on macOS: check `text`.
- Message boxes are native alerts. The driver clicks the native button and check box, since the native state replaces the Qt one when the alert closes.
- Native file dialogs can't be filled. Start vkconfig with `Gui(VKC_DRIVER_QT_DIALOGS="1")` and use `gui.choose_file(path)`.
- `*.app` in `/Applications` belong to root. For the *Per Vulkan Working Directory* scope, use copies in `ROOT`: vkconfig writes `vk_layer_settings.txt` next to the executable.
- A string setting is written 2 seconds after the last key, or with Enter.
- After a hard reset, the CLI lists *Discard Ordering and Enabling Layers* only once the GUI has run (cause not known).
- The unit tests pass with `VULKAN_SDK` unset. With it set, `test_executable_manager` fails when the SDK has no `vkcube` in `bin`.

### 2.7 Linux

Use the helpers of section 2.6, with these differences.

#### Build and set up

Build the commit under test with CMake, Debug, with the Qt of the distribution or of the Qt installer. The driver can't be loaded in the `vkconfig-gui` of the SDK, which is linked with a static Qt.

```bash
export VKC_TEST_ROOT=/tmp/vkc
export VKC_BUILD="$PWD/build"
export VKC_DRIVER="$VKC_TEST_ROOT/vkconfig_driver.so"
source ~/vulkan/<version>/setup-env.sh              # the SDK under test, installed from the .tar.xz
mkdir -p "$VKC_TEST_ROOT"
automation/unix/build_driver_linux.sh "$(grep ^Qt6_DIR build/CMakeCache.txt | cut -d= -f2)" "$VKC_DRIVER"
```

A shell started before the SDK was installed keeps the variables of the previous SDK, and `setup-env.sh` prepends to them: `PATH` and `VK_ADD_LAYER_PATH` then hold both SDKs. Set `VULKAN_SDK`, `PATH`, `LD_LIBRARY_PATH` (`$VULKAN_SDK/lib/VulkanLoader/lib`) and `VK_ADD_LAYER_PATH` (`$VULKAN_SDK/share/vulkan/explicit_layer.d`) explicitly instead.

Record the same information as in 2.1, with `/etc/os-release`, the desktop and session type (`XDG_CURRENT_DESKTOP`, `XDG_SESSION_TYPE`), the locale (`LANG`, `LC_NUMERIC`) and the Qt version.

#### Isolation, backup and restore

No backup step is needed: `vkdrive.py` sets `HOME` and `TMPDIR` in `VKC_TEST_ROOT`, and removes `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_STATE_HOME` and `XDG_CACHE_HOME`, so every file of section 1, the `QSettings` file and the single instance lock are in `VKC_TEST_ROOT`. At the end, check that no `vkconfig-gui` is left and that nothing under `~/.local/share/vulkan` and `~/.config/LunarG` changed during the run (`find ... -newermt <start time>`).

The unit tests are not isolated: they run with the real `HOME` and create and delete files in `~/.local/share/vulkan/lunarg-vkconfig/configurations`.

#### Differences with macOS

| macOS | Linux |
|---|---|
| `DYLD_INSERT_LIBRARIES` | `LD_PRELOAD` |
| `vkconfig_gui/vkconfig-gui.app/Contents/MacOS/vkconfig-gui` | `vkconfig_gui/vkconfig-gui` (`APP`) |
| `/Applications/vkcube.app/Contents/MacOS/vkcube` | `$VULKAN_SDK/bin/vkcube` (`CUBE`) |
| `com.lunarg.vkconfig` preferences | `HOME/.config/LunarG/vkconfig.conf`, isolated |

#### Rules learned from running the plan on Linux

- `vkdrive.py` runs the processes under test with English messages (`LANGUAGE=en`, `LANG=C.UTF-8`), since the platform theme translates the message box buttons, but it keeps the `LC_*` variables of the user: run the plan with a locale that uses a decimal comma, such as `LC_NUMERIC=fr_FR.UTF-8`, at least once (C5).
- It keeps `VK_ADD_LAYER_PATH`: the Vulkan Loader finds the layers of an SDK installed from the `.tar.xz` only through it.
- With the KDE platform theme, the message box buttons are named `&Ok` and `&Cancel`; `gui.message("OK")` matches them, the driver ignores the case and `&`.
- **A menu opened without real input closes at once**, with Wayland, X11 and the `offscreen` platform alike. `gui.context(configuration, action)` gives the action to the driver, which chooses it as soon as the menu is shown. Menus can't be listed.
- The label of a list setting is hidden while its field has text: find the row first, then type the entry with `gui.send("set", id=<field id>, value=..., enter=True)`.
- With the *All Enabled Vulkan Executables* scope, `configurations_list` is disabled while the executable selected in `configurations_executable_list` is disabled: select an enabled one first.
- The window of another application, such as vkcube, can't be captured on Wayland without a screen capture. To see what an application draws, enable `VK_LAYER_LUNARG_screenshot` for it (`VK_LOADER_LAYERS_ENABLE=*screenshot`, `VK_SCREENSHOT_FRAMES`, `VK_SCREENSHOT_DIR`) and read the `.ppm` file, converted to PNG.
- When `${VULKAN_SDK}/bin` has no `vulkaninfo` or `vkcube`, vkconfig uses the ones of `/usr/bin` (Fedora `vulkan-tools` package): K3 needs a machine without them, and `test_executable` and `test_executable_manager` fail with them.
- Error exit codes are 255 (-1).
- Don't stop a test instance with `pkill -f vkconfig-gui`: the pattern also matches the shell that runs the command. Use `gui.kill()`.

## 3. Test cases

Format: **Steps** (GUI or CLI), **Expect**, **Verify** (commands whose output decides pass/fail).

### A. Startup and persistence

**A1. First launch after hard reset**
- Steps: `vkconfig reset --hard`; launch `vkconfig-gui`; wait for the main window (time limit in 2.5); close it with `CloseMainWindow()`.
- Expect: main window within the time limit; no crash; `vkconfig.json` created on exit; built-in configurations present.
- Verify: `Test-Path` on `vkconfig.json` is True; `vkconfig loader --list` lists *API dump*, *API dump with Validation*, *Crash Diagnostic*, *Disable All Vulkan Layers*, *Discard Ordering and Enabling Layers*, *Frame Capture*, *Frame Rate Overlay*, *Portability*, *Validation*. *Performance Overview* was renamed *Frame Rate Overlay* after SDK 1.4.370.0-beta1 (`fe9ddf289`); a *Performance Overview* left from an older version is a user configuration and a hard reset removes it.
- **macOS**: *Crash Diagnostic* is not listed, the layer is for Windows and Linux only.

**A2. State persists across restart**
- Steps: in *Vulkan Layers Configuration*, select *Validation*; switch to *Preferences* tab; close vkconfig; relaunch.
- Expect: *Validation* still selected; same tab restored.
- Verify: `Get-VkconfigState | ConvertTo-Json -Depth 10 | Select-String Validation` matches before and after relaunch. *Validation* is also the configuration selected after a hard reset, so this half of the check only proves that the selection is not lost. After the relaunch, the selected `TabItem` is *Preferences* (`gui.get("tab_widget")` on macOS), and `interface.active_tab` in `vkconfig.json` is not the *Vulkan Layers Configuration* tab.

**A3. Soft reset keeps user configurations, hard reset removes them**
- Steps: create a user configuration (duplicate *Validation* as `TestCfg`); run `vkconfig reset --soft`; check; run `vkconfig reset --hard`; check.
- Verify: after soft, `vkconfig loader --list` still contains `TestCfg`; after hard, it does not. A backup of `vkconfig.json` is left next to the original after each reset (`Path::Backup()`).

**A4. A single instance runs at a time**
- Steps:
  1. Start the GUI. Run `vkconfig version`. Start a second GUI and press *Cancel*.
  2. Start a second GUI again, close the first one, then press *OK* in the second.
  3. Kill the GUI (`Stop-Process -Force`; `gui.kill()` on macOS), start it again, answer *No* to the crash message, then repeat step 1.
- Verify, in steps 1 and 3: the CLI prints `Vulkan Configurator GUI is running which is incompatible with Vulkan Configurator command line.` and exits non-zero; the second GUI shows `Another instance of Vulkan Configurator is currently running. Please close it to continue.` **before any other message** and exits non-zero on *Cancel*; the first GUI and its override files are unchanged. In step 2, the second GUI starts.
- **macOS**: after step 3, closing the GUI removes the `SINGLETON` socket file. Step 3 is the important one: the killed instance leaves the socket file behind.

**A5. Termination signals** (macOS and Linux)
- Steps: start the GUI with *Validation* selected; send `SIGTERM`. Repeat with `SIGINT` and `SIGSEGV`.
- Verify: the process terminates with that signal within a few seconds (a hang is a **Fail**); both override files are removed. The next start shows the crash message.

### B. Layers override (Configurations tab)

**B1. Enable a built-in configuration**
- Steps: scope *Any Running Vulkan Executable*; select *Validation*; ensure layers override is on.
- Expect: loader settings file written and registered.
- Verify:
  - `(Get-LoaderSettings).settings_array[0].layers | ? name -eq VK_LAYER_KHRONOS_validation | % control` → `on`
  - `(Get-LoaderSettings).settings_array[0].app_keys` → empty / absent
  - `reg query "HKCU\SOFTWARE\Khronos\Vulkan\LoaderSettings"` contains the `vk_loader_settings.json` path
  - `Get-ActiveLayers` output contains `VK_LAYER_KHRONOS_validation`

**B2. Frame Rate Overlay built-in configuration** (new in 3.5.3, named *Performance Overview* in SDK 1.4.370.0-beta1)
- Steps: select *Frame Rate Overlay*.
- Verify: `VK_LAYER_LUNARG_monitor` has `control` = `on` in loader settings; `Get-ActiveLayers` contains `VK_LAYER_LUNARG_monitor`; start `vkcube --suppress_popups`, wait 4 s, check that the frame rate is displayed, then close vkcube.
- Where the frame rate is displayed depends on the layer version. With SDK 1.4.363.1, it is in the window title: `(Get-Process vkcube).MainWindowTitle` contains `FPS =`. With SDK 1.4.370.0-beta1, the title stays `Vulkan Cube` and the layer draws it in the image **[image check]**: capture the vkcube window with the `PrintWindow` code of section 2.3, using the window of the `vkcube` process, and read the `FPS` line.
- **macOS**: the window title doesn't change, the layer draws the frame rate in the image. Check `active_layers(CUBE)`. The overlay itself needs a screen capture of vkcube: without the Screen Recording permission, record *Needs review*.
- **Linux**: run vkcube with `VK_LAYER_LUNARG_screenshot` (section 2.7) and read the saved frame **[image check]**.

**B3. Disable All Vulkan Layers**
- Steps: select *Disable All Vulkan Layers*.
- Verify: every entry in `layers` has `control` = `off` or is `unordered_layer_location`; `Get-ActiveLayers` contains no explicit layer names from `vkconfig layers --list`.

**B4. Layer control values**
- Steps: duplicate *Validation*; for one layer cycle the control through *Auto*, *Enable*, *Disable*, *Discard*.
- Verify after each: the layer's `control` is `auto`, `on`, `off`, and for *Discard* the layer is absent from `layers`.

**B5. Layer ordering**
- Steps: in a user configuration with *API dump* and *Validation* both enabled, drag *API dump* above *Validation*, then below, in `configurations_layers_list` (guarded mouse drag, section 2.5).
- Verify: the order of `name` entries in `layers` matches the GUI order after each move.
- **macOS**: Qt uses a native drag session, which needs real mouse input. The driver moves the row instead (`gui.send("move_row", name="configurations_layers_list", **{"from": 2, "to": 1})`): this checks the order written to the file, not the mouse drag.

**B6. Turn the override off (surrender)**
- Steps: turn off the layers override in the GUI.
- Verify: global `vk_layer_settings.txt` no longer exists; `Get-ActiveLayers` contains no layers enabled only by vkconfig. `vk_loader_settings.json` and its registry value may remain (other override areas: devices, loader log); with nothing else overridden it holds `"settings_array": [ {} ]`. Turning the override back on re-applies the previous configuration.

**B7. Override survives vkconfig exit (no system tray)**
- Steps: B1, then close vkconfig with system tray disabled in *Preferences*.
- Verify: with the system tray off, closing vkconfig removes both override files and their registry values (observed in 3.5.3). Flag any change from that.

### C. Layer settings (`vk_layer_settings.txt`)

For each case: select a user configuration with `VK_LAYER_KHRONOS_validation` enabled, change one setting in the settings tree, then grep `Get-LayerSettings`. The setting widgets are not exposed to UI Automation, so change them with the capture-then-click method of section 2.5 and decide from the file. On macOS, `gui.rows()` lists the settings and `gui.set_setting(path, value)` edits them. To check only the file format without the widgets, edit the layer settings in a copy of a configuration file and run `vkconfig settings --generate txt --configuration <name>`. Keys are `<namespace>.<setting key>` where namespace is the lowercase layer key without `VK_LAYER_` (e.g. `khronos_validation.`).

| ID | Widget type | Action | Verify |
|---|---|---|---|
| C1 | bool | toggle a boolean setting | line `khronos_validation.<key> = true/false` flips |
| C2 | enum | change an enum setting | line value matches the enum token |
| C3 | flags | tick two flags | value contains both tokens, comma-separated |
| C4 | int | enter `42`, then `2147483648`, `99999999999`, `abc`, `-`, `0x` and an empty value, then `0x1F`. Type the values as keys, and after each message answered *No*, change another setting to force a write | `42` is written; each of the others shows a message, except `0x1F` which is written as `31`. *Yes* writes the default value. No unrelated number is written, also with the next write (`99999999999` was written as `1215752191`, `-` and `0x1F` as `0`, and later as `999999999`, the part of it typed before it was out of range) |
| C5 | float | enter a decimal value, then invalid ones (`abc`, `-`, `.`), and answer *Yes* | written value parses to the same float; each invalid value shows a message; *Yes* writes the default value to the file, not only to the field |
| C6 | string | enter text with spaces | value written unchanged |
| C7 | list | add and remove list entries | value lists exactly the remaining entries |
| C8 | filesystem | enter a log file path | path written. vkconfig doesn't create the directory |
| C9 | frames | enter `0-5,10` style value | value written unchanged; invalid input (`abc`, `5-`, `1,,2`) rejected, with a message quoting the entered value |
| C10 | reset | change three settings, one of them under a flag value such as *Debug Action > Log Message > Log Filename*, restart vkconfig, then click the layer setting reset button | the button stays enabled after each change and after the restart; all settings return to manifest defaults: `Get-LayerSettings` matches a baseline captured before C1 with `vkconfig settings --generate txt --configuration <cfg> --output "$env:TEMP\baseline.txt"`. Compare only the lines of the layer that was reset (`khronos_validation.`) |
| C11 | preset | choose a layer preset, then reset | preset label shows the preset name, not *User-Defined Settings*, when defaults match a preset (3.5.3 fix): read the `ValuePattern` value of `configurations_presets` |
| C12 | external file toggle | toggle the single "external `vk_layer_settings.txt`" action (3.5.3) | turning it on writes the content of the external file to the global file **at once**; turning it off restores the settings of the configuration at once, with nothing left from the external file. Change a few settings first: using the reset button while the external file is on must not lose them |

**C5**: on Linux and macOS, run it with a locale that uses a decimal comma (`LC_NUMERIC=fr_FR.UTF-8`): the file must hold `80.250000`, not `80,250000`.

**C6**: the validation layer has no string setting: use *Output Range* of the API dump layer.

**C5 and C9**: no layer of the SDK has a float or frames setting any more. Use the reference layer of the repository: copy `vkconfig_core/test/layers/VK_LAYER_LUNARG_reference_1_2_1.json` to a folder, remove its `platforms` and `dependence` entries, set an absolute `library_path` to an existing layer library, and add the folder as in E1. The settings are in the file once the layer is set to *Enable*. The tree shows only `float_required_only` and `frames_required_only`, both labeled *Float* and *Frames*.

**C13. CLI parity for layer settings**
- Steps: after C1–C9, run `vkconfig settings --generate txt --configuration <cfg> --output "$env:TEMP\cli_settings.txt"`.
- Verify: `Compare-Object (Get-LayerSettings) (Get-Content "$env:TEMP\cli_settings.txt")` reports no differences apart from comments/header lines.

### D. Executable scopes and the executables list

**D1. All Enabled Vulkan Executables**
- Steps: scope *All Enabled Vulkan Executables*; add `vkcube.exe` and `vulkaninfo.exe`; disable `vulkaninfo.exe`; select *Validation*.
- Verify: `settings_array` contains a global object plus one entry whose `app_keys` contains the `vkcube.exe` path; no entry for `vulkaninfo.exe`. `Get-ActiveLayers` (vulkaninfo) does **not** show the Validation layer.
- **macOS**: `app_keys` contains the path of the executable inside the bundle, `.../vkcube.app/Contents/MacOS/vkcube`.

**D2. Per Vulkan Working Directory**
- Steps: scope *Per Vulkan Working Directory*; assign *Validation* to `vkcube.exe` and *API dump* to `vulkaninfo.exe`, both enabled.
- Verify: two `settings_array` entries with the right `app_keys` and layers; `vk_layer_settings.txt` exists in each executable's working folder.

**D3. Removing executables while all are enabled** (regression for `9c604c4c1`)
- Steps: scope *All Enabled Vulkan Executables*; add three executables, all enabled; remove them one by one until the list is empty; add one back.
- Verify: no crash (process still running: `Get-Process vkconfig-gui`); final `settings_array` reflects only the remaining executable.
- The *vulkaninfo* entry can't be removed. To empty the list, seed `executables.list` with a single removable executable, start the GUI, remove it in the *Applications* tab, then open the *Vulkan Layers Configuration* tab: vkconfig must stay responsive.

**D4. Per-directory cleanup on surrender**
- Steps: after D2, turn off the override.
- Verify: per-executable `vk_layer_settings.txt` files are removed (`Configurator::Surrender`).

**D5. Missing executable path**
- Steps: add an executable, then rename the file on disk; re-apply the configuration.
- Verify: no crash, and the other executables are still in `settings_array`.
- The `Executable path not found` log line is not checked: its code is disabled in `Configurator` (`if (false && ...)`).

### E. Vulkan Layers Available tab

**E1. Add a user layer path**
- Steps: add a folder containing a copy of a valid layer manifest (rename the layer, use an absolute `library_path`). Without a file dialog: set the `layers_path_lineedit` value to the folder and press Enter; a *Loading Layers Completed.* message box reports `1 layer manifests added`.
- Verify: `vkconfig layers --path` lists the folder and `vkconfig layers --list` the layer; `layers_list` gains one item; the folder is saved in `vkconfig.json`.
- **macOS**: `gui.set("layers_path_lineedit", folder, enter=True)`, then `gui.message()`.

**E2. Invalid manifest reporting** (3.5.3)
- Steps: add a folder containing a manifest with a schema error; relaunch.
- Verify: an invalid-manifest message box (a top-level window of the vkconfig process; read its `Text` elements) appears on each launch until its "Do not show again." checkbox is toggled (`TogglePattern`, then press OK); after checking it, relaunch shows no message for that manifest; `vkconfig.json` records the hidden message.
- Manifest validation is off by default (K8): turn on `preferences_validate_layer` first. Answer *No* to the question about saving the log.
- Use a schema error that still loads, such as `"device_extensions": "not an array"`. A manifest without a usable `api_version`, such as a number, is not loaded: the message is shown when adding the folder but not on the next launches.

**E3. Same layer, different paths** (3.5.3 fix)
- Steps: add two folders containing the same layer with the same API version.
- Verify: both entries are listed with their last-modified dates; `vkconfig layers --list-verbose` shows both paths.

**E4. `VULKAN_SDK` unset** (3.5.3 fix)
- Steps: launch vkconfig from a shell with `Remove-Item Env:VULKAN_SDK`.
- Verify: no attempt to create a `${VULKAN_SDK}` directory (no new folder literally named `${VULKAN_SDK}` or rooted at `\Bin` in the working dir); no crash.
- **macOS**: `Gui(VULKAN_SDK=None, cwd=<empty folder>)`. The folder stays empty, and the layers of `/usr/local/share/vulkan/explicit_layer.d` are listed when the SDK was installed with *System Global Installation*.

**E5. User layers** (macOS and Linux)
- Steps: copy a layer manifest, renamed, with an absolute `library_path`, to `~/.local/share/vulkan/explicit_layer.d`, and another one with a `disable_environment` entry to `~/.local/share/vulkan/implicit_layer.d` (`DATA` on macOS). Run `vkconfig layers --list` from the home folder, from `/` and from another folder.
- Verify: both layers are listed from every folder, as the Vulkan Loader finds them from every folder. Delete them afterwards.

### F. Vulkan Drivers tab

**F1. Force a physical device**
- Steps: on a multi-GPU machine, select a specific device.
- Verify: `device_configurations` in loader settings names that device; `vulkaninfo --summary` reports only that GPU (or it first, depending on mode — record).
- **macOS**: on a single-GPU Mac, check `device_configurations` only.

**F2. Additional driver path**
- Steps: enable driver override with an additional driver manifest path.
- Verify: loader settings contain `additional_drivers` with that `path`.
- **macOS**: add `$VULKAN_SDK/share/vulkan/icd.d`. The GPU is then listed once per driver, KosmicKrisp and MoltenVK, and F1 can force either.

**F3. The CLI ignores the physical devices override** (`b5e966919`)
- Steps: in the GUI, check `driver_group_box_override` and select a `driver_mode`; close the GUI; run `vkconfig loader --override Validation`, then `vkconfig loader --surrender`. Repeat with each `driver_mode`: force a single device, order the devices, no device available.
- Verify: after the override, `settings_array[0]` has no `device_configurations`, `vulkaninfo --summary` lists the same GPUs as before the test, and the Validation layer is active. `--surrender` exits with code 0. The `interface.DRIVERS` values in `vkconfig.json` are unchanged.
- With *Order Vulkan physical devices*, the CLI used to write an empty `device_configurations`: no GPU was visible, and `--surrender` and `reset` refused to run.

### G. Diagnostics, loader log, documentation

**G1. Loader log via vkconfig**
- Steps: in *Diagnostics*, check `diagnostic_group_box_loader_log`, then levels such as `diagnostic_loader_warns` and `diagnostic_loader_layers`; uncheck them at the end.
- Verify: `stderr_log` in loader settings lists the selected levels; running `vulkaninfo --summary` (without `VK_LOADER_DEBUG`) prints loader messages (`LAYER:` lines). After unchecking, `stderr_log` is gone.

**G2. Documentation generation**
- Steps: `vkconfig settings --generate html|markdown|bash|bat|hpp|hxx --configuration Validation --output-dir "$env:TEMP\vkgen_<mode>"` (one directory per mode). `vkconfig doc` is deprecated and exits with an error.
- Verify: each expected file exists and is non-empty; the `.hpp` compiles: `cl /c /std:c++17 /I"$env:VULKAN_SDK\Include" <a .cpp that includes it>`.
- The output directories must exist: vkconfig doesn't create them, and fails with a non-zero exit code.
- **macOS**: compile both headers with `clang++ -std=c++17 -fsyntax-only -I"$VULKAN_SDK/include"`.
- In the `txt`, `bash` and `bat` outputs, no line of a setting description is left without its comment prefix.

**G3. Diagnostics tab**
- Steps: open the Diagnostics tab.
- Verify: the `ValuePattern` value of `diagnostic_status_text` contains the vkconfig version, the Vulkan API version and the GPU names that `vulkaninfo --summary` reports, and `${VULKAN_SDK}` is the SDK under test.
- Select each item of `diagnostic_mode` and check that it displays text. *Loader Log* asks to enable the loader log. Answering *Yes* selects all the levels but *Debug*, unless another level than *Errors* was already selected, and the log is not empty.

### H. CLI coverage

| ID | Command | Verify |
|---|---|---|
| H1 | `vkconfig version` | prints version; exit code 0 |
| H2 | `vkconfig help`; `vkconfig layers` (no args) | `help`: usage, exit 0. `layers` alone: "Invalid 'layers' command usage" plus usage, non-zero exit |
| H3 | `vkconfig layers --list-verbose` | lists layers, does **not** print help (3.5.3 fix) |
| H4 | `vkconfig loader --override Validation` then `--surrender` | file and registry checks as B1 / B6 |
| H5 | `vkconfig loader --export Validation "$env:TEMP\v.json"`, `--delete <copy>`, `--import "$env:TEMP\v.json"` | round-trip: imported configuration identical to exported JSON (ignoring name). Import adds ` (Imported)` to the name. Also export by list index: `--export <index> <file>` |
| H6 | `vkconfig loader --override <nonexistent>` | non-zero exit code, error message, no files written |
| H7 | `vkconfig settings --generate txt --configuration Validation --output <file> --dry-run` | the requested `<file>` **is** written; the system override files, registry values and `vkconfig.json` are unchanged (compare before and after). Force a physical device in the GUI first: `interface.DRIVERS` must be kept |

### K. Regressions for fixes after SDK 1.4.370.0-beta1

Each case seeds state while vkconfig is closed (rules in 2.5), then runs one GUI session or one CLI command.

**K1. Per-application layer settings file without a working folder** (`eb4fb24eb`)
- Steps: seed scope `PER`, `layers_show_scope` = `true`, and an executable (a copy of `vkcube.exe` in its own folder) whose only option has `"working_folder": ""` and configuration *Validation*. Start the GUI, then close it with the system tray off.
- Verify: while running, `vk_layer_settings.txt` exists next to the executable and `settings_array` has an entry whose `app_keys` names it; after exit the file is gone.

**K2. One failing executable does not skip the others** (`b08c76b2a`)
- Steps: as K1 with three executables in path order: the first with a `working_folder` that does not exist, the second without working folder, the third with an existing working folder.
- Verify: while running, the second and third `vk_layer_settings.txt` files exist (next to the executable, in the working folder); none remains after exit.

**K3. vulkaninfo missing** (`3b2d01998`)
- Steps: start the GUI with `VULKAN_SDK` set to an empty folder that has a `Bin` subfolder. Separately, remove the `vulkaninfo` entry from `executables.list` and start the GUI twice.
- Verify: first case shows a *vulkaninfo not found* message box naming the missing path, with *Do not show again.*; after OK the main window works and the exit code is 0. Second case: no crash on either start.
- The message appears when opening a *VulkanInfo* mode of the *Diagnostics* tab, not at startup.
- **macOS**: the subfolder is named `bin`.
- **Linux**: the subfolder is named `bin`. vkconfig falls back to `/usr/bin/vulkaninfo`: the message only appears without it.

**K4. Applications output log display mode persists** (`9a213fa27`)
- Steps: seed `interface.APPLICATIONS.stdout_display` = `STREAM`; start and close the GUI.
- Verify: the saved value is still `STREAM`.

**K5. Old export directory key is migrated** (`3c0599a18`)
- Steps: seed `configurations.last_path_export` = `<folder>` and remove `last_path_export_config`; start and close the GUI.
- Verify: `last_path_export_config` = `<folder>`.

**K6. Imported configuration names must be portable filenames** (`ea3d107ed`)
- Steps: export *Validation*, then import copies renamed `Bad"Quote`, `Bad/Slash`, `Bad:Colon`, a 300-character name and `Good Name`.
- Verify: the four invalid names fail (non-zero exit, no file added to `configurations`); `Good Name (Imported)` is imported. Delete it afterwards.

**K7. No Vulkan driver** (`55c5ea46e`)
- Steps: set `VK_LOADER_DRIVERS_DISABLE=*`; run `vkconfig layers --list`, then start the GUI.
- Verify: CLI prints `Cannot find any Vulkan Physical Devices. Please install a Vulkan driver.` and exits non-zero; the GUI shows a *Vulkan Configurator failed to start...* message box with the same text and exits after OK (exit code -1), with no crash dialog.
- **macOS**: the exit code is 255, and the message also says that the SDK must be installed with *System Global Installation*.
- **Linux**: the exit code is 255.

**K9. Command line without a display** (Linux)
- Steps: run `vkconfig version` and `vkconfig layers --list` with `DISPLAY` and `WAYLAND_DISPLAY` unset.
- Verify: both print their output and exit with 0. The command line used to abort, silently in a Release build.

**K8. Layer manifest validation is off by default** (`64c19119c`)
- Steps: after `vkconfig reset --hard`, start the GUI and open *Preferences*.
- Verify: `preferences_validate_layer` is unchecked.

### I. Preferences and system tray

**I1. Theme** **[image check]**
- Steps: with vkconfig closed, seed `interface.PREFERENCES.current_theme_mode` = `Light`; start the GUI; select each tab and capture it with `Save-VkWindowPng`; close. Repeat with `Dark`, then restore `Auto`.
- Verify: the value is kept after exit; in every capture the background matches the theme (light or dark) and all labels, list items, values and button icons are legible against their background, with no text drawn in the background color.
- **macOS**: `gui.grab()` captures the window without its title bar.
- **Linux**: the theme follows the desktop color scheme: *Force Light Theme* and *Force Dark Theme* only change the icons, and vkconfig warns about it when the theme is changed in *Preferences*. Compare the captures of both themes, and check the icons against the background of the desktop scheme.

**I2. System tray** — check `preferences_keep_running`; close the main window with `CloseMainWindow()`.
- Steps for the tray menu: find vkconfig's button in the taskbar notification area with UI Automation (Explorer process), right-click it with the guarded mouse input, then use the menu, which is a top-level window of the vkconfig process.
- Verify: `Get-Process vkconfig-gui` still running; the tray menu lets you select a configuration, physical device and loader log; each selection is reflected in loader settings (same checks as B1, F1, G1).
- *Quit Vulkan Configurator* in the tray menu exits with code 0 and removes both override files.
- Use *Quit* with the main window hidden, then with the main window open. It exits without a message in both cases. Closing the main window still shows the *Vulkan Configurator will remain in the system tray* message.
- **macOS**: `gui.send("tray")` lists the tray menu and `gui.send("tray", text="Quit")` triggers an item. The menu is called directly, so the click on the menu bar icon is not covered.
- **Linux**: the same helpers. Make each choice of the tray menu while the main window is closed: vkconfig must keep running with the override.

**I3. Applications tab launcher** — select `vkcube` in `launch_executable_list`, set arguments by typing into `launch_options_args_edit` (keys, not `ValuePattern`: vkconfig saves on user edits only), press `launch_button`; exit vkconfig; relaunch.
- Verify: the `launch_log_text` value shows the loader/layer log; arguments are kept after restart (3.5.2 fix): present in `vkconfig.json`.
- The log is displayed when the application exits: add `--c 200` so that vkcube stops by itself. It holds the loader and layer messages only when the loader log is enabled (G1); otherwise, check the output of vkcube.

## 4. Running with Claude

1. Ask Claude to run section 2.1 (2.6 on macOS, 2.7 on Linux) and record the environment.
2. For each case, Claude performs the GUI steps with the helpers of section 2.5 (2.6 on macOS and Linux), one vkconfig instance at a time, then runs the **Verify** commands. **[image check]** cases add a window capture that Claude reads.
3. Claude records the result in the table below with the command output that decided it. Any case that needed a judgment call is marked *Needs review*, not *Pass*.
4. Claude runs section 2.4 at the end and confirms the backup was restored. On macOS, Claude confirms that `defaults export com.lunarg.vkconfig -` is the same as before, and that no `vkconfig-gui` is left running. On Linux, Claude confirms that no `vkconfig-gui` is left running and that the files of the user did not change (2.7).
5. Claude reports the time and the tokens of the run, as described below.

### Timing and tokens

Claude marks the start and the end of the preflight (as case `Preflight`), of each case and of the restore (`Restore`) with [`run_usage.py`](run_usage.py), outside the vkconfig test folders:

```
python automation/run_usage.py --marks <run folder>/marks.csv mark A1 start
python automation/run_usage.py --marks <run folder>/marks.csv mark A1 end
```

At the end of the run, `python automation/run_usage.py --marks <run folder>/marks.csv report` prints a table with the duration, the number of API requests and the tokens of each case, read from the Claude Code session transcript, and a *Whole run* row from the first mark to the last one. Claude copies the table into the report as is, and doesn't estimate any value.

- A case run again keeps the marks of its last run. The *Whole run* row includes the time between cases and every run of a case.
- Tokens are counted per request, at the time of the response. *Input* is the uncached input, *Cache write* and *Cache read* the cached input written and read. Most of the input of a long run is read from the cache, so compare runs on *Output* and on the sum of the input columns.
- The transcript is the most recently modified one, which is the running session. Run the report from that session, or pass `--transcript`. Transcripts of subagents, if any, are included.
- Keep the run in one Claude Code session: the requests of a run continued in another session are in another transcript, and the report of either session misses them.
- Mark a case from the conversation, around the investigation of its failures, not from inside the script that runs it: a mark in the script only measures the run of the script.

### Results template

| ID | Result (Pass / Fail / Blocked / Needs review) | Evidence (command + key output) | Notes |
|---|---|---|---|
| A1 | | | |
| ... | | | |

Record: vkconfig commit, Vulkan SDK version, loader version, OS build, GPU(s), elevated or not, Claude model and effort.

Then the table printed by `run_usage.py report`:

| Case | Duration | Requests | Input | Cache write | Cache read | Output |
|---|---|---|---|---|---|---|
| Preflight | | | | | | |
| A1 | | | | | | |
| ... | | | | | | |
| **Whole run** | | | | | | |

## 5. macOS run of December 2026

Vulkan Configurator 3.5.4 Debug (`4771ed7ac`), Vulkan SDK 1.4.370.0-beta2b, Vulkan Loader 1.4.370, macOS 27.2.1, Apple M5 with KosmicKrisp, Qt 6.12.0.

| Case | Result | Notes |
|---|---|---|
| A4 | Fail, fixed | After a kill, the CLI and a second GUI could run along with the GUI |
| A5 | Fail, fixed | `SIGTERM` was ignored and a crash became a hang |
| C4 | Fail, fixed | `99999999999` was written as `1215752191` |
| C5 | Fail, fixed | *Yes* didn't write the default value; an out-of-range value truncated the previous one |
| C10 | Fail, fixed | Button disabled from the second change |
| C12 | Fail, fixed | The global file was not updated until the next setting change |
| D3 | Fail, fixed | Hang with an empty executables list |
| E5 | Fail, fixed | Layers found only from the home folder |
| G2 | Fail, fixed | The generated headers didn't compile |
| B2 | Needs review | Layer inserted in vkcube; the overlay was not looked at |
| B5 | Needs review | Order in the file is correct; the mouse drag was not tested |
| D5 | Needs review | No crash; the expected log line is disabled in the code |
| F1 | Pass | Single GPU; KosmicKrisp and MoltenVK were each forced |
| All others | Pass | |

Each *Fail, fixed* case passes on the `vkconfig-fix-manual-test-bugs` branch, with one commit per fix, since merged in `main`. G2, K3 (missing folder) and I1 to I3 were run on that branch only.

Timing and tokens were not recorded for this run.

At the time, the *Verify* step of A2 only covered the selected configuration. The check of the restored tab was added after the Windows run.

## 6. Windows run of December 2026

Vulkan Configurator 3.5.4 Debug (`e1ff7ed77`, same source as `d81e6b97b` in `main`), Vulkan SDK 1.4.370.0-beta1, Vulkan Loader 1.4.370.0, Windows 10 Pro 19045, NVIDIA GeForce RTX 3080 Ti and AMD Radeon RX 6600 XT, Qt 6.9.1, not elevated.

The GUI was driven by a Windows port of the macOS driver, loaded as a Qt plugin, instead of UI Automation and mouse input. The port is not in the repository. It blocked the online check for a new SDK.

| Case | Result | Notes |
|---|---|---|
| A2 | Fail, fixed | The tab was not restored: `active_tab` was never updated when the tab changes |
| C4, C5 | Fail, fixed | `-` and `0x1F` (int), `-` and `.` (float) were written as 0 without a message |
| C9 | Fail, fixed | The message for an invalid value quoted the previous value instead of the entered one |
| C12 | Fail, fixed | The reset button lost the settings of the configuration without a message |
| E2 | Fail, fixed | Assertion in a Debug build with a number as `api_version` |
| F3 | Fail, fixed | Found outside the plan, then added. Fixed by `b5e966919` |
| G3 | Fail, fixed | *Loader Log* was empty after answering *Yes* |
| H7 | Fail, fixed | `--dry-run` rewrote `vkconfig.json` and lost the physical devices override |
| I1 | Fail, fixed | In the dark theme, the icons of the remove buttons in *Vulkan Layers Available* were hard to see with an orange Windows accent color. Two typos in *Preferences* |
| I2 | Fail, fixed | *Quit* with the main window open said that vkconfig remains in the system tray. The tray menu was called directly; the click on the icon was not tested |
| K3 | Fail, fixed | The message named `vulkaninfoSDK.exe` without its path |
| B2 | Pass | The frame rate is drawn in the image: `FPS 119.8` |
| B5 | Pass | Reviewed. Order in the file is correct; the rows were moved by code, the mouse drag was not tested |
| D5 | Pass | Reviewed. No crash, and the other executables are kept |
| A5, E5 | Not applicable | macOS and Linux only |
| All others | Pass | |

Except F3, each *Fail, fixed* case is fixed on the `vkconfig-fix-windows-test-bugs` branch, with one commit per fix, since merged in `main`.

The full plan was then run on that branch (`b4690fb16` in `main`, Debug): no case failed, except the C9 and I1 issues above, which were fixed afterwards. With these fixes (`45a3c9af1` in `main`), C9 passes, and the dark theme was checked again in *Vulkan Layers Available*, *Vulkan Drivers* and *Preferences*. The other cases were not run again. The 44 unit tests pass.

Before the merge, the E2 fix was changed to reject the invalid layer manifest before loading it. Its unit tests pass; E2 was not run again.

Timing and tokens were not recorded for these runs.

Not tested on Windows: a Release build, the real mouse drag (B5) and the click on the system tray icon (I2).

## 7. Linux run of December 2026

Vulkan Configurator 3.5.4 Debug (`9038488af` in `main`, then the fix branch), Vulkan SDK 1.4.370.0 installed from the `.tar.xz`, Vulkan Loader 1.4.370, Fedora 44 with kernel 7.3.4, KDE Plasma with Wayland, AMD Radeon 840M (RADV, Mesa 26.2.7) and llvmpipe, Qt 6.11.2 of the distribution, not root, `LC_NUMERIC=fr_FR.UTF-8`.

| Case | Result | Notes |
|---|---|---|
| A1 | Fail, fixed | The GUI didn't exit when its window was closed: the KDE tray icon kept Qt running |
| C4 | Fail, fixed | After `99999999999` was rejected, the part typed before it was out of range, `999999999`, was written with the next setting change |
| C5 | Fail, fixed | With a decimal comma locale, the file held `76,500` and `80.25` was read as `80`. The reference layer, with an absolute `library_path`, made a Debug build abort |
| C10 | Fail, fixed | *Log Filename*, a setting under a flag value, was not reset |
| I2 | Fail, fixed | Any choice in the tray menu quit vkconfig and removed the override |
| I1 | Fail, not fixed | The theme follows the KDE color scheme: with Breeze Dark, *Force Light Theme* keeps the dark background, and the dark icons are hard to see on the dark buttons. vkconfig warns about it |
| K3 | Blocked | vkconfig falls back to `/usr/bin/vulkaninfo`, so the message never appears. The main window works |
| B2 | Pass | Frame saved by `VK_LAYER_LUNARG_screenshot`: `FPS 120.3`. The glyphs of the overlay have stray marks |
| B5 | Pass | Order in the file is correct; the rows were moved by code, the mouse drag was not tested |
| D5 | Pass | No crash, both entries kept. The expected log line is disabled in the code |
| All others | Pass | |

Each *Fail, fixed* case passes on the `vkconfig-fix-linux-test-bugs` branch, with one commit per fix. The branch also fixes the command line aborting without a display (K9, found while installing the SDK) and typos in four messages (A4, C12, G3 and *Use External Layers Settings file*).

Other findings, not fixed:

- A3: the `vkconfig-<date>.json` backups are never removed: 31 after one morning of runs.
- D3: the removal message names the executable *'Vulkan Configurator'*.
- D4: entries with only `app_keys` remain in `vk_loader_settings.json` after the override is removed.
- G3: *Vulkan API version* shows the header version of the build (1.4.371), not the version of the loader.
- H5: an import whose file can't be saved still exits with 0.
- The *Vulkan Layers Available* layout is cut at the default window size.

48 of the 50 unit tests pass. `vkconfig_test_executable` and `vkconfig_test_executable_manager` fail because `/usr/bin/vkcube` exists (section 2.7).

The whole run, setup and fixes included, took 0:52:38, with 203 requests: 410 input, 261,431 cache write, 48,598,241 cache read and 135,472 output tokens. The marks were set inside the case scripts, so the rows of the cases only measure the scripts, and are not given here.

## 8. Windows run with a static Qt, December 2026

Vulkan Configurator 3.5.4 Debug (`vkconfig-fix-linux-test-bugs` at `7c4c03b06`, then the fix below), built with a static Qt 6.12.1 (`qtbase` only, static MSVC runtime), Vulkan SDK 1.4.370.0-beta1, Vulkan Loader 1.4.370.0, Windows 10 Pro 19045 with a French locale (decimal comma), NVIDIA GeForce RTX 3080 Ti and AMD Radeon RX 6600 XT, not elevated. Claude Opus 5.5.

Only the cases changed for the Linux run that apply to Windows, and the cases whose code the Linux fixes changed, were run. The GUI was driven with UI Automation and guarded mouse and keyboard input, section 2.5.

| Case | Result | Notes |
|---|---|---|
| Startup | Fail, fixed | Found outside the plan. With a static Qt, `vkconfig-gui` crashed at startup, in `QHttpHeaders::append`: Qt and vkconfig both defined a global `struct Header` |
| A1, A2 | Pass | |
| C4 | Pass | `99999999999` leaves nothing in the file after the next write |
| C5 | Pass | With the French locale, `80.250000` is written and read back. The reference layer, with an absolute `library_path`, loads in a Debug build |
| C6, C10, G2, I3 | Pass | |
| I2 | Pass | The tray icon, in the hidden icons, was right-clicked: each choice of the tray menu keeps vkconfig running with the main window hidden |

The startup crash is fixed on the `vkconfig-fix-linux-test-bugs` branch: the vkconfig struct is renamed `MetaHeader`. Qt 6.8 and 6.9 also define the struct, so a static build of vkconfig with them could crash the same way.

Not run: the other cases of the plan.

| Case | Duration | Requests | Input | Cache write | Cache read | Output |
|---|---|---|---|---|---|---|
| Preflight | 0:01:14 | 3 | 6 | 8,726 | 469,167 | 7,851 |
| A1 | 0:00:33 | 1 | 2 | 827 | 162,237 | 731 |
| A2 | 0:00:55 | 4 | 8 | 4,983 | 663,647 | 3,430 |
| C4 | 0:04:26 | 14 | 28 | 21,849 | 2,526,596 | 12,660 |
| C10 | 0:00:51 | 4 | 8 | 3,399 | 777,277 | 2,717 |
| C6 | 0:01:07 | 5 | 10 | 7,516 | 995,242 | 3,592 |
| C5 | 0:02:20 | 12 | 24 | 13,370 | 2,513,943 | 6,004 |
| G2 | 0:00:58 | 2 | 4 | 2,215 | 435,245 | 1,455 |
| I3 | 0:00:55 | 3 | 6 | 3,437 | 661,804 | 3,007 |
| I2 | 0:06:22 | 35 | 70 | 38,559 | 8,394,289 | 25,766 |
| Restore | 0:00:14 | 0 | 0 | 0 | 0 | 0 |
| **Whole run** | 0:21:04 | 87 | 174 | 109,122 | 18,454,610 | 69,692 |

C4 and I2 include the time spent on the timing of the int messages and on the notification area, now rules of section 2.5. The build of Qt and the investigation of the startup crash are not included.

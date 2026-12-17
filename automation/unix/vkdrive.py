#!/usr/bin/env python3
# Copyright (c) 2026 Valve Corporation
# Copyright (c) 2026 LunarG, Inc.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""macOS and Linux helpers for the Vulkan Configurator manual test plan: isolated environment, CLI and GUI driver client.

Environment variables:
  VKC_BUILD      CMake build folder of the commit under test
  VULKAN_SDK     SDK under test, e.g. ~/VulkanSDK/1.4.370.0/macOS or ~/vulkan/1.4.370.0/x86_64
  VKC_DRIVER     vkconfig_driver.dylib or .so built by build_driver_macos.sh or build_driver_linux.sh
  VKC_TEST_ROOT  throwaway folder. Keep its path under 60 characters: it holds Unix sockets

On macOS, importing this module backs up the vkconfig preferences of the user, they are restored on exit. On Linux, they
are in HOME, which is isolated.
"""
import atexit
import json
import os
import socket
import subprocess
import sys
import time

MACOS = sys.platform == "darwin"

BUILD = os.environ["VKC_BUILD"]
SDK = os.environ["VULKAN_SDK"]
DRIVER = os.environ["VKC_DRIVER"]
ROOT = os.environ["VKC_TEST_ROOT"]

HOME = f"{ROOT}/home"
TMP = f"{ROOT}/tmp"
SINGLETON = f"{TMP}/vkconfig_single_instance"
DATA = f"{HOME}/.local/share/vulkan"
STATE = f"{DATA}/lunarg-vkconfig/vkconfig.json"
CONFIGS = f"{DATA}/lunarg-vkconfig/configurations"
LOADER = f"{DATA}/loader_settings.d/vk_loader_settings.json"
LAYER = f"{DATA}/settings.d/vk_layer_settings.txt"
CLI = f"{BUILD}/vkconfig_cmd/vkconfig"
INFO = f"{SDK}/bin/vulkaninfo"
if MACOS:
    APP = f"{BUILD}/vkconfig_gui/vkconfig-gui.app/Contents/MacOS/vkconfig-gui"
    CUBE = "/Applications/vkcube.app/Contents/MacOS/vkcube"
    PRELOAD = "DYLD_INSERT_LIBRARIES"
else:
    APP = f"{BUILD}/vkconfig_gui/vkconfig-gui"
    CUBE = f"{SDK}/bin/vkcube"
    PRELOAD = "LD_PRELOAD"
PREFERENCES = "com.lunarg.vkconfig"

for folder in (HOME, TMP):
    os.makedirs(folder, exist_ok=True)


# Environment


def env(**extra):
    """Environment of every process under test. A None value removes the variable.

    On Linux, the XDG base directories would bypass HOME, and VK_ADD_LAYER_PATH, set by setup-env.sh, is how the Vulkan
    Loader finds the layers of an SDK that is not installed system-wide: it is kept.
    """
    keep = () if MACOS else ("VK_ADD_LAYER_PATH",)
    dropped = ("VK_", "VKC_", "DYLD_", "LD_PRELOAD", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_STATE_HOME", "XDG_CACHE_HOME")
    result = {k: v for k, v in os.environ.items() if k in keep or not k.startswith(dropped)}
    result.update(HOME=HOME, TMPDIR=TMP, VULKAN_SDK=SDK)
    if not MACOS:
        # The platform theme translates the message box buttons, which are found by their text
        result.update(LANG="C.UTF-8", LANGUAGE="en")
        result.pop("LC_ALL", None)
        result.pop("LC_MESSAGES", None)
    for key, value in extra.items():
        if value is None:
            result.pop(key, None)
        else:
            result[key] = value
    return result


def run(*args, timeout=90, cwd=None, **extra):
    """Run a command, returns (exit code, output)."""
    p = subprocess.run(args, env=env(**extra), capture_output=True, text=True, timeout=timeout, cwd=cwd or ROOT)
    return p.returncode, p.stdout + p.stderr


def cli(*args, **extra):
    return run(CLI, *args, **extra)


def reset():
    code, output = cli("reset", "--hard")
    assert code == 0, output


def other_instances():
    """vkconfig-gui processes that this module did not start."""
    found = subprocess.run(["pgrep", "-x", "vkconfig-gui"], capture_output=True, text=True).stdout.split()
    return [int(pid) for pid in found if int(pid) not in [gui.p.pid for gui in Gui.running]]


# Files and Vulkan Loader checks


def read(path):
    if not os.path.exists(path):
        return None
    with open(path) as file:
        return file.read()


def loader_settings():
    text = read(LOADER)
    return json.loads(text) if text else None


def layer_settings():
    """vk_layer_settings.txt as a dictionary, without the comments."""
    lines = [line for line in (read(LAYER) or "").splitlines() if "=" in line and not line.startswith("#")]
    return {key.strip(): value.strip() for key, value in (line.split("=", 1) for line in lines)}


def state():
    return json.loads(read(STATE))


def seed(change):
    """Edit vkconfig.json while vkconfig is closed: change(dict) modifies the state in place."""
    assert not Gui.running or all(gui.p.poll() is not None for gui in Gui.running), "close vkconfig first"
    data = state()
    change(data)
    with open(STATE, "w") as file:
        json.dump(data, file, indent=4)


def active_layers(executable=INFO, cwd=None, **extra):
    """Layers the Vulkan Loader really inserts for an application."""
    output = run(executable, "--summary", cwd=cwd, VK_LOADER_DEBUG="layer", **extra)[1]
    return [line.split('"')[1] for line in output.splitlines() if "Insert instance layer" in line]


# GUI


class Gui:
    """A vkconfig-gui process with the driver loaded."""

    running = []  # every started instance, so that a failed case never leaves one behind

    def __init__(self, wait=True, timeout=60, cwd=None, **extra):
        assert not other_instances(), "close the running Vulkan Configurator first"
        self.socket_path = f"{ROOT}/driver{len(Gui.running)}"
        if os.path.exists(self.socket_path):
            os.unlink(self.socket_path)
        self.log = open(f"{ROOT}/gui.log", "w+")
        self.start = time.time()
        self.p = subprocess.Popen([APP], cwd=cwd or ROOT, stdout=self.log, stderr=self.log,
                                  env=env(**{PRELOAD: DRIVER}, VKC_DRIVER_SOCKET=self.socket_path, **extra))
        Gui.running.append(self)
        while not os.path.exists(self.socket_path):
            assert self.p.poll() is None and time.time() - self.start < timeout, f"no driver, exit {self.p.poll()}"
            time.sleep(0.05)
        if wait:
            self.wait_window("MainWindow", timeout)
            self.startup = time.time() - self.start

    def send(self, cmd, **args):
        with socket.socket(socket.AF_UNIX) as s:
            s.settimeout(15)
            s.connect(self.socket_path)
            s.sendall(json.dumps({"cmd": cmd, **args}).encode() + b"\n")
            data = b""
            while not data.endswith(b"\n"):
                chunk = s.recv(1 << 20)
                assert chunk, "driver closed the connection"
                data += chunk
        reply = json.loads(data)
        assert reply["ok"], (cmd, args, reply)
        if cmd not in ("windows", "qwindows", "menu_result", "get", "tree", "rows", "grab"):
            time.sleep(0.4)
        return reply

    def windows(self):
        return self.send("windows")["windows"]

    def wait_window(self, class_name, timeout=20):
        end = time.time() + timeout
        while time.time() < end:
            assert self.p.poll() is None, f"vkconfig-gui exited with {self.p.poll()}"
            for window in self.windows():
                if window["class"] == class_name:
                    return window
            time.sleep(0.1)
        raise AssertionError(f"no {class_name} after {timeout}s: {self.windows()}")

    def get(self, name):
        """State of a widget, by Qt object name."""
        return self.send("get", name=name)["widget"]

    def set(self, name, value, **kw):
        """Combo box text, check box or group box state, or line edit text (enter=True to press Enter)."""
        self.send("set", name=name, value=value, **kw)

    def click(self, name, **kw):
        self.send("click", name=name, **kw)

    def tab(self, text):
        self.send("tab", name="tab_widget", text=text)

    def grab(self, path):
        """Capture the vkconfig window for the [image check] cases."""
        self.send("grab", path=path)

    def select(self, configuration):
        items = self.get("configurations_list")["items"]
        self.click("configurations_list", row=items.index(configuration))

    def context(self, configuration, action):
        """Context menu of the configurations list, the first action containing the text is triggered."""
        items = self.get("configurations_list")["items"]
        self.send("context", name="configurations_list", row=items.index(configuration), action=action)
        result = self.send("menu_result")["result"]
        assert action in result, f"context menu: {result or 'not shown'}"

    def message(self, button="OK", timeout=20, check=False):
        """Wait for a message box, press a button and return the box. check=True ticks "Do not show again."."""
        box = self.wait_window("QMessageBox", timeout)
        self.send("button", id=box["id"], text=button, check=check)
        return box

    def rows(self):
        """Rows of the layer settings tree."""
        return self.send("rows", name="configurations_settings")["rows"]

    def set_setting(self, path, value, field=0):
        """Edit a layer setting, e.g. set_setting("CPU Centric Validation > Synchronization", True)."""
        found = [row for row in self.rows() if row["path"].strip() == path]
        assert found, f"no '{path}' setting"
        self.send("set", id=found[0]["fields"][field]["id"], value=value)
        time.sleep(1)  # vkconfig writes the file after a short delay, 2 seconds for strings

    def choose_file(self, path):
        """Fill a file dialog. Start vkconfig with Gui(VKC_DRIVER_QT_DIALOGS="1") to use Qt file dialogs."""
        self.send("set", id=self.wait_window("QFileDialog")["id"], value=path)
        time.sleep(3)

    def close(self, timeout=30):
        """Close the main window, returns the exit code."""
        self.send("close")
        return self.p.wait(timeout)

    def kill(self):
        """SIGKILL: vkconfig can't clean up, as with a crash."""
        if self.p.poll() is None:
            self.p.kill()
            self.p.wait()


# Cleanup


def _export_preferences():
    return subprocess.run(["defaults", "export", PREFERENCES, "-"], capture_output=True).stdout


def _restore():
    while Gui.running:
        Gui.running.pop().kill()
    if MACOS:
        subprocess.run(["defaults", "delete", PREFERENCES], capture_output=True)
        subprocess.run(["defaults", "import", PREFERENCES, "-"], input=_preferences, check=True)


assert not other_instances(), "close the running Vulkan Configurator first"
if MACOS:
    _preferences = _export_preferences()
    with open(f"{ROOT}/{PREFERENCES}.{int(time.time())}.plist", "wb") as backup:
        backup.write(_preferences)
atexit.register(_restore)

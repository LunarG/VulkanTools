/*
 * Copyright (c) 2020-2026 Valve Corporation
 * Copyright (c) 2020-2026 LunarG, Inc.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *    http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * Authors:
 * - Christophe Riccio <christophe@lunarg.com>
 */

#include "executable_manager.h"
#include "version.h"
#include "type_platform.h"
#include "util.h"

#include <QJsonArray>

const char* GetExecutableFilter() {
    static const char* TABLE[] = {
        "Executables (*.exe)",     // PLATFORM_WINDOWS_X86
        "Executables (*.exe)",     // PLATFORM_WINDOWS_ARM
        "Executables (*)",         // PLATFORM_LINUX
        "Executables (*.app, *)",  // PLATFORM_MACOS
        "N/A",                     // PLATFORM_ANDROID
        "N/A"                      // PLATFORM_IOS
    };
    static_assert(std::size(TABLE) == PLATFORM_COUNT, "The tranlation table size doesn't match the enum number of elements");

    return TABLE[VKC_PLATFORM];
}

const char* GetExecutable(ExecutableId id) {
    switch (id) {
        default: {
            assert(0);
            return nullptr;
        }
        case EXECUTABLE_VKCONFIG_GUI: {
            static const char* TABLE[] = {
                "vkconfig-gui.exe",  // PLATFORM_WINDOWS_X86
                "vkconfig-gui.exe",  // PLATFORM_WINDOWS_ARM
                "vkconfig-gui",      // PLATFORM_LINUX
                "vkconfig-gui.app",  // PLATFORM_MACOS
                "N/A",               // PLATFORM_ANDROID
                "N/A"                // PLATFORM_IOS
            };
            static_assert(std::size(TABLE) == PLATFORM_COUNT,
                          "The tranlation table size doesn't match the enum number of elements");

            return TABLE[VKC_PLATFORM];
        }
        case EXECUTABLE_VKCUBE: {
            static const char* TABLE[] = {
                "vkcube.exe",  // PLATFORM_WINDOWS_X86
                "vkcube.exe",  // PLATFORM_WINDOWS_ARM
                "vkcube",      // PLATFORM_LINUX
                "vkcube.app",  // PLATFORM_MACOS
                "N/A",         // PLATFORM_ANDROID
                "N/A"          // PLATFORM_IOS
            };
            static_assert(std::size(TABLE) == PLATFORM_COUNT,
                          "The tranlation table size doesn't match the enum number of elements");

            return TABLE[VKC_PLATFORM];
        }
        case EXECUTABLE_VKCUBEPP: {
            static const char* TABLE[] = {
                "vkcubepp.exe",  // PLATFORM_WINDOWS_X86
                "vkcubepp.exe",  // PLATFORM_WINDOWS_ARM
                "vkcubepp",      // PLATFORM_LINUX
                "vkcubepp.app",  // PLATFORM_MACOS
                "N/A",           // PLATFORM_ANDROID
                "N/A"            // PLATFORM_IOS
            };
            static_assert(std::size(TABLE) == PLATFORM_COUNT,
                          "The tranlation table size doesn't match the enum number of elements");

            return TABLE[VKC_PLATFORM];
        }
        case EXECUTABLE_VKINFO: {
            static const char* TABLE[] = {
                "vulkaninfoSDK.exe",  // PLATFORM_WINDOWS_X86
                "vulkaninfoSDK.exe",  // PLATFORM_WINDOWS_ARM
                "vulkaninfo",         // PLATFORM_LINUX
                "vulkaninfo",         // PLATFORM_MACOS
                "N/A",                // PLATFORM_ANDROID
                "N/A"                 // PLATFORM_IOS
            };
            static_assert(std::size(TABLE) == PLATFORM_COUNT,
                          "The tranlation table size doesn't match the enum number of elements");

            return TABLE[VKC_PLATFORM];
        }
        case EXECUTABLE_VKCAPSVIEWER: {
            static const char* TABLE[] = {
                "vulkanCapsViewer.exe",  // PLATFORM_WINDOWS_X86
                "vulkanCapsViewer.exe",  // PLATFORM_WINDOWS_ARM
                "vulkanCapsViewer",      // PLATFORM_LINUX
                "vulkanCapsViewer.app",  // PLATFORM_MACOS
                "N/A",                   // PLATFORM_ANDROID
                "N/A"                    // PLATFORM_IOS
            };
            static_assert(std::size(TABLE) == PLATFORM_COUNT,
                          "The tranlation table size doesn't match the enum number of elements");

            return TABLE[VKC_PLATFORM];
        }
    }
}

static const DefaultExecutable defaults_executables[] = {
    {GetExecutable(EXECUTABLE_VKCUBE),
     "vkcube",
     true,
     {{"Simple Launch", "", "--suppress_popups", ""},
      {"Help", "", "--help", ""},
      {"Frame count", "", "--suppress_popups --c 100", ""},
      {"API Validated Launch", "", "--suppress_popups --validate", ""},
      {"Env Validated Launch", "", "--suppress_popups", "VK_LOADER_LAYERS_ENABLE=*validation"}}},
    {GetExecutable(EXECUTABLE_VKCUBEPP),
     "vkcubepp",
     true,
     {{"Simple Launch", "", "--suppress_popups", ""},
      {"Help", "", "--help", ""},
      {"Frame count", "", "--suppress_popups --c 100", ""},
      {"API Validated Launch", "", "--suppress_popups --validate", ""},
      {"Env Validated Launch", "", "--suppress_popups", "VK_LOADER_LAYERS_ENABLE=*validation"}}},
    {GetExecutable(EXECUTABLE_VKINFO),
     "vulkaninfo",
     false,
     {{"Vulkan Info stdout summary", "${VULKAN_HOME}", "--summary"},
      {"GPU 0 Vulkan Profile JSON export", "${VULKAN_HOME}", "--json=0 --show-promoted-structs"}}},
    {GetExecutable(EXECUTABLE_VKCAPSVIEWER),
     "vulkanCapsViewer",
     true,
     {{"Open GUI", "${VULKAN_HOME}", ""}, {"Export GPU Info", "${VULKAN_HOME}", "--deviceindex=0 \"-s vulkanCapsViewer.json\""}}}};

static Path FindDefaultExecutablePath(const Path& executable_path) {
    for (std::size_t i = 0, n = std::size(::defaults_executables); i < n; ++i) {
        if (::defaults_executables[i].name != executable_path.Basename()) {
            continue;
        }

        const DefaultPath& default_path = ::GetDefaultExecutablePath(::defaults_executables[i].key);
        if (default_path.executable_path.Exists()) {
            return default_path.executable_path;
        }
    }

    return Path();
}

std::string ExecutableManager::Log() const {
    std::string log;
    return log;
}

bool ExecutableManager::Empty() const { return this->data.empty(); }

std::size_t ExecutableManager::Size() const { return this->data.size(); }

bool ExecutableManager::Load(const QJsonObject& json_root_object, ConfiguratorMode configurator_mode) {
    (void)configurator_mode;

    // applications json object
    const QJsonObject& json_executables_object = json_root_object.value("executables").toObject();

    if (json_executables_object.value("active_executable") != QJsonValue::Undefined) {
        this->active_executable = Path(json_executables_object.value("active_executable").toString().toStdString());
    }

    if (json_executables_object.value("last_path_executable") != QJsonValue::Undefined) {
        this->last_path_executable =
            ::TrimEndSeparator(json_executables_object.value("last_path_executable").toString().toStdString());
    }

    if (json_executables_object.value("clear_on_launch") != QJsonValue::Undefined) {
        this->launcher_clear_on_launch = json_executables_object.value("clear_on_launch").toBool();
    }

    const QJsonObject& json_list_object = json_executables_object.value("list").toObject();

    const QStringList& json_list_keys = json_list_object.keys();

    this->data.clear();
    for (int i = 0, n = json_list_keys.length(); i < n; ++i) {
        Executable executable;

        const QJsonObject& json_application_object = json_list_object.value(json_list_keys[i]).toObject();
        executable.path = ::TrimEndSeparator(json_list_keys[i].toStdString());
        executable.enabled = json_application_object.value("enabled").toBool();
        if (json_application_object.value("removable") != QJsonValue::Undefined) {
            executable.removable = json_application_object.value("removable").toBool();
        }
        if (json_application_object.value("configuration") != QJsonValue::Undefined) {
            executable.configuration = json_application_object.value("configuration").toString().toStdString();
        }

        const QJsonArray& json_options_array = json_application_object.value("options").toArray();
        for (int j = 0, o = json_options_array.size(); j < o; ++j) {
            const QJsonObject& json_options_object = json_options_array[j].toObject();

            ExecutableOptions executable_options;

            executable_options.label = json_options_object.value("label").toString().toStdString();
            executable_options.working_folder = json_options_object.value("working_folder").toString().toStdString();
            executable_options.args = json_options_object.value("arguments").toString().toStdString();

            const QJsonArray& json_environment_variables_array = json_options_object.value("environment_variables").toArray();
            for (int k = 0, p = json_environment_variables_array.size(); k < p; ++k) {
                executable_options.envs.push_back(json_environment_variables_array[k].toString().toStdString());
            }

            executable_options.log_file = json_options_array[j].toObject().value("log_file").toString().toStdString();
            // Repair the log file name generated from an application bundle path with a trailing separator ("${VULKAN_HOME}/.txt")
            if (!executable_options.log_file.Empty() && executable_options.log_file.Basename().empty()) {
                executable_options.log_file = std::string("${VULKAN_HOME}/") + executable.path.Basename() + ".txt";
            }

            executable.AddOptions(executable_options);
        }
        // Must be call after adding all options because `SetActiveOptions` check whether the label in `active_option` exist in the
        // options list
        executable.SetActiveOptions(json_application_object.value("active_option").toString().toStdString());

        // Repair a default executable that was not found when it was created and stored as a bare executable name
        if (!executable.path.Exists() && executable.path.RelativePath().find_first_of("/\\") == std::string::npos) {
            const Path repaired_path = ::FindDefaultExecutablePath(executable.path);
            if (!repaired_path.Empty()) {
                if (this->active_executable == executable.path) {
                    this->active_executable = repaired_path;
                }
                executable.path = repaired_path;
            }
        }

        this->data.push_back(executable);
    }

    if (this->data.empty()) {
        this->Reset();
    }

    return true;
}

void ExecutableManager::Reset() {
    this->data = this->CreateDefaultExecutables();
    this->active_executable = this->data[0].path;
}

bool ExecutableManager::Save(QJsonObject& json_root_object) const {
    QJsonObject json_executables_object;
    json_executables_object.insert("active_executable", this->active_executable.RelativePath().c_str());
    json_executables_object.insert("last_path_executable", this->last_path_executable.RelativePath().c_str());
    json_executables_object.insert("clear_on_launch", this->launcher_clear_on_launch);

    QJsonObject json_executables_list_object;
    for (std::size_t i = 0, n = this->data.size(); i < n; ++i) {
        const Executable& executable = this->data[i];

        QJsonObject json_executable_object;
        json_executable_object.insert("enabled", executable.enabled);
        json_executable_object.insert("removable", executable.removable);
        json_executable_object.insert("configuration", executable.configuration.c_str());
        json_executable_object.insert("active_option", executable.GetActiveOptionsName().c_str());

        QJsonArray json_options_array;
        const std::vector<ExecutableOptions>& options_list = executable.GetOptions();

        for (std::size_t j = 0, o = options_list.size(); j < o; ++j) {
            const ExecutableOptions& options = options_list[j];

            QJsonArray json_env_array;
            for (std::size_t k = 0, p = options.envs.size(); k < p; ++k) {
                json_env_array.append(TrimSurroundingWhitespace(options.envs[k], " \t\n\r").c_str());
            }

            QJsonObject json_option_object;
            json_option_object.insert("label", options.label.c_str());
            json_option_object.insert("working_folder", options.working_folder.RelativePath().c_str());
            json_option_object.insert("arguments", options.args.c_str());
            json_option_object.insert("environment_variables", json_env_array);
            json_option_object.insert("log_file", options.log_file.RelativePath().c_str());

            json_options_array.append(json_option_object);
        }
        json_executable_object.insert("options", json_options_array);

        json_executables_list_object.insert(executable.path.RelativePath().c_str(), json_executable_object);
    }

    json_executables_object.insert("list", json_executables_list_object);

    json_root_object.insert("executables", json_executables_object);

    return true;
}

void ExecutableManager::SetActiveExecutable(int executable_index) {
    assert(executable_index < static_cast<int>(this->data.size()));

    if (executable_index < 0) {
        this->active_executable.Clear();
    } else {
        this->active_executable = this->data[executable_index].path;
    }
}

int ExecutableManager::GetActiveExecutableIndex() const {
    for (std::size_t i = 0, n = this->data.size(); i < n; ++i) {
        if (this->data[i].path == this->active_executable) {
            return static_cast<int>(i);
        }
    }

    return -1;  // Not found, but the list is present, so return the first item.
}

int ExecutableManager::GetVulkanInfoIndex() const {
    for (std::size_t i = 0, n = this->data.size(); i < n; ++i) {
        if (this->data[i].path.Filename() == ::GetExecutable(EXECUTABLE_VKINFO)) {
            return static_cast<int>(i);
        }
    }

    return -1;  // Not found, but the list is present, so return the first item.
}

bool ExecutableManager::AppendExecutable(const Executable& executable) {
    this->data.push_back(executable);
    return true;
}

bool ExecutableManager::AppendExecutable(const Path& executable_path) {
    this->last_path_executable = executable_path;
    this->active_executable = executable_path;

    this->data.push_back(Executable(executable_path));
    return true;
}

bool ExecutableManager::RemoveExecutable() {
    if (this->data.empty()) {
        return false;
    }

    std::size_t executable_index = static_cast<std::size_t>(this->GetActiveExecutableIndex());

    assert(!this->data.empty());
    assert(executable_index < this->data.size());

    if (this->data.size() == 1u) {
        this->data.clear();
    } else {
        std::vector<Executable> new_executables;
        new_executables.reserve(this->data.size() - 1);

        for (std::size_t i = 0, n = this->data.size(); i < n; ++i) {
            if (i == executable_index) {
                continue;
            }
            new_executables.push_back(this->data[i]);
        }

        std::swap(this->data, new_executables);
    }

    if (this->data.empty()) {
        this->active_executable.Clear();
    } else {
        this->active_executable = this->data[0].path;
    }

    return true;
}

bool ExecutableManager::RenameActiveExecutable(const Path& executable_path) {
    if (this->GetActiveExecutable() == nullptr) {
        return false;
    }

    this->GetActiveExecutable()->path = executable_path;
    this->last_path_executable = executable_path;
    this->active_executable = executable_path;

    return true;
}

bool ExecutableManager::UpdateConfigurations(std::vector<Path>& updated_executable_paths) {
    int result = 0;

    const Executable* active_executable = this->GetActiveExecutable();
    for (std::size_t i = 0, n = this->data.size(); i < n; ++i) {
        if (!this->data[i].enabled) {
            continue;
        }

        if (this->data[i].GetActiveOptions()->working_folder.AbsolutePath() !=
            active_executable->GetActiveOptions()->working_folder.AbsolutePath()) {
            continue;
        }

        ++result;
        this->data[i].configuration = active_executable->configuration;
        updated_executable_paths.push_back(this->data[i].path);
    }

    return result > 1;
}

const Executable* ExecutableManager::GetActiveExecutable() const {
    return const_cast<ExecutableManager*>(this)->GetActiveExecutable();
}

Executable* ExecutableManager::GetActiveExecutable() {
    for (std::size_t i = 0, n = this->data.size(); i < n; ++i) {
        if (this->data[i].path == this->active_executable) {
            return &this->data[i];
        }
    }

    return nullptr;  // Not found, but the list is present, so return the first item.
}

const Executable* ExecutableManager::GetExecutable(std::size_t executable_index) const {
    return const_cast<ExecutableManager*>(this)->GetExecutable(executable_index);
}

Executable* ExecutableManager::GetExecutable(std::size_t executable_index) {
    assert(executable_index < this->data.size());

    return &this->data[executable_index];
}

std::vector<Executable> ExecutableManager::CreateDefaultExecutables() const {
    std::vector<Executable> new_executables;

    for (std::size_t name_index = 0, name_count = std::size(::defaults_executables); name_index < name_count; ++name_index) {
        const Executable executable(::defaults_executables[name_index]);

        if (executable.path.Empty()) {
            continue;
        }

        new_executables.push_back(executable);
    }

    return new_executables;
}

std::vector<Executable> ExecutableManager::RemoveMissingExecutables(const std::vector<Executable>& executables) const {
    std::vector<Executable> valid_applications;

    // Remove applications that can't be found
    for (std::size_t i = 0, n = executables.size(); i < n; ++i) {
        const Executable& application = executables[i];

        const QFileInfo file_info(application.path.AbsolutePath().c_str());
        if (!file_info.exists()) {
            continue;
        }

        valid_applications.push_back(application);
    }

    return valid_applications;
}

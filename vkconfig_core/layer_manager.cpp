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

#include "layer_manager.h"
#include "util.h"
#include "type_platform.h"
#include "registry.h"
#include "json_validator.h"

#include <QJsonArray>
#include <QDesktopServices>
#include <QFileDialog>
#include <QCheckBox>

// Layer::Load reads these values assuming they follow the layer manifest schema, so check their types first
static bool IsLayerHeaderValid(const QJsonObject& json_layer_object) {
    static const char* REQUIRED_STRINGS[] = {"name", "api_version", "implementation_version", "description"};
    for (const char* key : REQUIRED_STRINGS) {
        if (!json_layer_object.value(key).isString()) {
            return false;
        }
    }

    if (json_layer_object.value("api_version").toString().isEmpty()) {
        return false;
    }

    static const char* OPTIONAL_STRINGS[] = {"library_path", "prefix", "status", "introduction", "url"};
    for (const char* key : OPTIONAL_STRINGS) {
        const QJsonValue& json_value = json_layer_object.value(key);
        if (!json_value.isUndefined() && !json_value.isString()) {
            return false;
        }
    }

    const QJsonValue& json_platforms_value = json_layer_object.value("platforms");
    if (!json_platforms_value.isUndefined() && !json_platforms_value.isArray()) {
        return false;
    }

    return true;
}

static std::vector<Path> GetEnvVariablePaths(const char* variable_name, LayerType type) {
    std::vector<Path> result;

    const char* SEPARATOR = GetToken(PARSE_ENV_VAR);

    const std::vector<std::string>& paths = UniqueStrings(Split(qgetenv(variable_name).toStdString(), SEPARATOR));
    result.resize(paths.size());
    for (std::size_t i = 0, n = paths.size(); i < n; ++i) {
        result[i] = paths[i];
    }

    return result;
}

static std::vector<Path> GetImplicitLayerPaths() {
    std::vector<Path> result;

#if VKC_ENV == VKC_ENV_WIN32
    const std::vector<Path>& admin_registry_paths =
        LoadRegistrySoftwareLayers("HKEY_LOCAL_MACHINE\\Software\\Khronos\\Vulkan\\ImplicitLayers", LAYER_TYPE_IMPLICIT);
    result.insert(result.begin(), admin_registry_paths.begin(), admin_registry_paths.end());

    const std::vector<Path>& user_registry_paths =
        LoadRegistrySoftwareLayers("HKEY_CURRENT_USER\\Software\\Khronos\\Vulkan\\ImplicitLayers", LAYER_TYPE_IMPLICIT);
    result.insert(result.begin(), user_registry_paths.begin(), user_registry_paths.end());

    // Search for drivers specific layers
    const std::vector<Path>& drivers_registry_paths =
        LoadRegistrySystemLayers("HKEY_LOCAL_MACHINE\\System\\CurrentControlSet\\Control\\Class\\...\\VulkanImplicitLayers");
    result.insert(result.begin(), drivers_registry_paths.begin(), drivers_registry_paths.end());
#else
    if (VKC_PLATFORM == PLATFORM_MACOS) {
        static const char* LAYERS_PATHS[] = {
            "/usr/local/share/vulkan/implicit_layer.d",
        };

        for (std::size_t i = 0, n = std::size(LAYERS_PATHS); i < n; ++i) {
            result.push_back(LAYERS_PATHS[i]);
        }
    } else {
        static const char* LAYERS_PATHS[] = {
            "/usr/local/etc/vulkan/implicit_layer.d",
            "/usr/local/share/vulkan/implicit_layer.d",
            "/etc/vulkan/implicit_layer.d",
            "/usr/share/vulkan/implicit_layer.d",
#ifdef _DEBUG
#ifdef INSTALL_FULL_DATAROOTDIR
            INSTALL_FULL_DATAROOTDIR "/vulkan/implicit_layer.d",
#endif
#ifdef INSTALL_FULL_SYSCONFDIR
            INSTALL_FULL_SYSCONFDIR "/vulkan/implicit_layer.d",
#endif
#endif  //_DEBUG
        };

        for (std::size_t i = 0, n = std::size(LAYERS_PATHS); i < n; ++i) {
            result.push_back(LAYERS_PATHS[i]);
        }
    }

    // User layers, the Vulkan Loader searches them in the home directory
    result.push_back(Path(Path::APPDATA).AbsolutePath() + "/implicit_layer.d");
#endif

    return result;
}

std::vector<Path> GetExplicitLayerPaths() {
    std::vector<Path> result;

#if VKC_ENV == VKC_ENV_WIN32
    const std::vector<Path>& admin_registry_paths =
        LoadRegistrySoftwareLayers("HKEY_LOCAL_MACHINE\\Software\\Khronos\\Vulkan\\ExplicitLayers", LAYER_TYPE_EXPLICIT);
    result.insert(result.begin(), admin_registry_paths.begin(), admin_registry_paths.end());

    const std::vector<Path>& user_registry_paths =
        LoadRegistrySoftwareLayers("HKEY_CURRENT_USER\\Software\\Khronos\\Vulkan\\ExplicitLayers", LAYER_TYPE_EXPLICIT);
    result.insert(result.begin(), user_registry_paths.begin(), user_registry_paths.end());

    // Search for drivers specific layers
    const std::vector<Path>& drivers_registry_paths =
        LoadRegistrySystemLayers("HKEY_LOCAL_MACHINE\\System\\CurrentControlSet\\Control\\Class\\...\\VulkanExplicitLayers");
    result.insert(result.begin(), drivers_registry_paths.begin(), drivers_registry_paths.end());
#else
    if (VKC_PLATFORM == PLATFORM_MACOS) {
        static const char* LAYERS_PATHS[] = {
            "/usr/local/share/vulkan/explicit_layer.d",
        };

        for (std::size_t i = 0, n = std::size(LAYERS_PATHS); i < n; ++i) {
            result.push_back(LAYERS_PATHS[i]);
        }
    } else {
        static const char* LAYERS_PATHS[] = {
            "/usr/local/etc/vulkan/explicit_layer.d",
            "/usr/local/share/vulkan/explicit_layer.d",
            "/etc/vulkan/explicit_layer.d",
            "/usr/share/vulkan/explicit_layer.d",
#ifdef _DEBUG
#ifdef INSTALL_FULL_DATAROOTDIR
            INSTALL_FULL_DATAROOTDIR "/vulkan/explicit_layer.d",
#endif
#ifdef INSTALL_FULL_SYSCONFDIR
            INSTALL_FULL_SYSCONFDIR "/vulkan/explicit_layer.d",
#endif
#endif  //_DEBUG
        };

        for (std::size_t i = 0, n = std::size(LAYERS_PATHS); i < n; ++i) {
            result.push_back(LAYERS_PATHS[i]);
        }
    }

    // User layers, the Vulkan Loader searches them in the home directory
    result.push_back(Path(Path::APPDATA).AbsolutePath() + "/explicit_layer.d");
#endif

    return result;
}

LayerManager::LayerManager() {}

bool LayerManager::Load(const QJsonObject& json_root_object, ConfiguratorMode configurator_mode) {
    this->available_layers.clear();

    // LAYERS_PATHS_GUI
    if (json_root_object.value("layers") != QJsonValue::Undefined) {
        const QJsonObject& json_layers_object = json_root_object.value("layers").toObject();

        if (json_layers_object.value("last_layers_dir") != QJsonValue::Undefined) {
            this->last_layers_dir = json_layers_object.value("last_layers_dir").toString().toStdString();
        }

        if (json_layers_object.value("validate_manifests") != QJsonValue::Undefined) {
            this->validate_manifests = json_layers_object.value("validate_manifests").toBool();
        }

        if (json_layers_object.value("found") != QJsonValue::Undefined) {
            const QJsonObject& json_layers_found_object = json_layers_object.value("found").toObject();
            const QStringList& json_layers_found_keys = json_layers_found_object.keys();

            for (int i = 0, n = json_layers_found_keys.length(); i < n; ++i) {
                const QJsonObject& json_status_object = json_layers_found_object.value(json_layers_found_keys[i]).toObject();

                LayerDisplay layer;
                layer.id.manifest_path = json_layers_found_keys[i].toStdString();
                layer.descriptor.enabled = !json_status_object.value("disabled").toBool();
                layer.descriptor.validated = LAYER_VALIDATE_NONE;

                std::vector<LayerDisplay> layers;
                layers.push_back(layer);
                this->AppendInit(layer.id.manifest_path, layers);
            }
        }
    }

    this->LoadAllInstalledLayers(configurator_mode);

    return true;
}

bool LayerManager::Save(QJsonObject& json_root_object) const {
    QJsonObject json_layers_object;
    json_layers_object.insert("validate_manifests", this->validate_manifests);
    json_layers_object.insert("last_layers_dir", this->last_layers_dir.RelativePath().c_str());
    // json_layers_object.insert("found", json_layers_found_object);
    // json_layers_object.insert("removed", json_layers_removed_array);
    // json_root_object.insert("layers", json_layers_object);

    return true;
}

std::string LayerManager::Log() const {
    std::string log;

    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        const Layer* layer = &this->available_layers[i];

        if (layer->type == LAYER_TYPE_IMPLICIT) {
            log += format("   * %s - %s (Auto: %s)", layer->key.c_str(), layer->api_version.str().c_str(),
                          GetLabel(layer->GetActualControl()));
        } else {
            log += format("   * %s - %s", layer->key.c_str(), layer->api_version.str().c_str());
        }

        if (layer->status != STATUS_STABLE) {
            log += format(" (%s)", GetToken(layer->status));
        }
        log += "\n";

        log += format("     %s\n", layer->manifest_path.AbsolutePath().c_str());
        log += "\n";

        if (layer->type == LAYER_TYPE_IMPLICIT) {
            if (!layer->disable_env.empty()) {
                const std::string& value = qEnvironmentVariableIsSet(layer->disable_env.c_str()) ? "set" : "not set";
                log += format("     '%s' is %s\n", layer->disable_env.c_str(), value.c_str());
            }
            if (!layer->enable_env.empty()) {
                if (qEnvironmentVariableIsSet(layer->enable_env.c_str())) {
                    const std::string& value = qgetenv(layer->enable_env.c_str()).toStdString();
                    log += format("     '%s' is set to '%s'\n", layer->enable_env.c_str(), value.c_str());
                } else {
                    log += format("     '%s' is not set to '%s'\n", layer->enable_env.c_str(), layer->enable_value.c_str());
                }
            }
        }
    }

    log += "\n";

    return log;
}

void LayerManager::Clear() { this->available_layers.clear(); }

bool LayerManager::Empty() const { return this->available_layers.empty(); }

std::size_t LayerManager::Size() const { return this->available_layers.size(); }

std::vector<Path> LayerManager::GatherManifests(const std::string& layer_key) const {
    std::vector<Path> result;

    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        if (!this->available_layers[i].descriptor.enabled) {
            continue;
        }

        if (this->available_layers[i].key != layer_key) {
            continue;
        }

        result.push_back(this->available_layers[i].manifest_path);
    }

    std::sort(result.rbegin(), result.rend());

    return result;
}

std::vector<Version> LayerManager::GatherVersions(const std::string& layer_key) const {
    std::vector<Version> result;

    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        if (!this->available_layers[i].descriptor.enabled) {
            continue;
        }

        if (this->available_layers[i].key != layer_key) {
            continue;
        }

        result.push_back(this->available_layers[i].api_version);
    }

    std::sort(result.rbegin(), result.rend());

    return result;
}

const Layer* LayerManager::Find(LayerId id, bool enable_only) const {
    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        const Layer& layer = this->available_layers[i];

        if (!layer.descriptor.enabled && enable_only) {
            continue;
        }

        if (layer.manifest_path != id.manifest_path) {
            continue;
        }

        if (layer.key != id.key) {
            continue;
        }

        if (layer.api_version != Version::LATEST) {
            if (layer.api_version != id.api_version) {
                continue;
            }
        }

        return &this->available_layers[i];
    }

    return nullptr;
}

Layer* LayerManager::Find(LayerId id, bool enable_only) {
    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        Layer& layer = this->available_layers[i];

        if (!layer.descriptor.enabled && enable_only) {
            continue;
        }

        if (layer.manifest_path != id.manifest_path) {
            continue;
        }

        if (layer.key != id.key) {
            continue;
        }

        if (layer.api_version != Version::LATEST) {
            if (layer.api_version != id.api_version) {
                continue;
            }
        }

        return &this->available_layers[i];
    }

    return nullptr;
}

const Layer* LayerManager::Find(const std::string& layer_name, const Version& layer_version) const {
    if (layer_version == Version::LATEST) {
        const std::vector<Version>& version = this->GatherVersions(layer_name);
        if (version.empty()) {
            return nullptr;
        }

        Version latest = Version::NONE;
        for (std::size_t i = 0, n = version.size(); i < n; ++i) {
            if (latest == Version::NONE) {
                latest = version[i];
            } else if (version[i] > latest) {
                latest = version[i];
            }
        }
        assert(latest != Version::NONE);

        return this->Find(layer_name, latest);
    } else {
        const Layer* newest = this->FindLastModified(layer_name, layer_version);

        if (newest != nullptr) {
            return newest;
        } else {
            // Version not found, search for the latest available
            return this->Find(layer_name, Version::LATEST);
        }
    }

    return nullptr;
}

const Layer* LayerManager::FindLastModified(const std::string& layer_name, const Version& version) const {
    const Layer* result = nullptr;

    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        if (!this->available_layers[i].descriptor.enabled) {
            continue;
        }
        if (this->available_layers[i].key != layer_name) {
            continue;
        }
        if (this->available_layers[i].api_version != version) {
            continue;
        }

        if (result != nullptr) {
            if (result->descriptor.last_modified > this->available_layers[i].descriptor.last_modified) {
                continue;
            }
        }

        result = &this->available_layers[i];
    }

    return result;
}

const Layer* LayerManager::FindFromManifest(const Path& manifest_path, bool find_disabled_layers) const {
    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        if (!find_disabled_layers) {
            if (!this->available_layers[i].descriptor.enabled) {
                continue;
            }
        }

        if (this->available_layers[i].manifest_path == manifest_path) {
            return &this->available_layers[i];
        }
    }
    return nullptr;
}

Layer* LayerManager::FindFromManifest(const Path& manifest_path, bool find_disabled_layers) {
    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        if (!find_disabled_layers) {
            if (!this->available_layers[i].descriptor.enabled) {
                continue;
            }
        }

        if (this->available_layers[i].manifest_path == manifest_path) {
            return &this->available_layers[i];
        }
    }
    return nullptr;
}

void LayerManager::ApplyLayerDescriptor() {
    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        Layer& layer = this->available_layers[i];

        auto it = this->layer_init.find(layer.manifest_path);
        if (it == this->layer_init.end()) {
            continue;
        }

        for (std::size_t j = 0, o = it->second.size(); j < o; ++j) {
            const LayerDisplay& init = it->second[j];

            if (!init.id.key.empty()) {
                if (init.id.key != layer.key) {
                    continue;
                }
            }

            layer.descriptor.removed = init.descriptor.removed;
        }
    }
}

// Locations searched for layer manifests, in search order.
std::array<std::vector<Path>, LAYERS_PATHS_COUNT> LayerManager::BuildLayersSearchPaths() const {
    std::array<std::vector<Path>, LAYERS_PATHS_COUNT> paths;

    // Search new layers
    paths[LAYERS_PATHS_IMPLICIT_SYSTEM] = GetImplicitLayerPaths();

    // LAYERS_PATHS_IMPLICIT_ENV_SET: VK_IMPLICIT_LAYER_PATH env variables
    paths[LAYERS_PATHS_IMPLICIT_ENV_SET] = GetEnvVariablePaths("VK_IMPLICIT_LAYER_PATH", LAYER_TYPE_IMPLICIT);

    // LAYERS_PATHS_IMPLICIT_ENV_ADD: VK_ADD_IMPLICIT_LAYER_PATH env variables
    paths[LAYERS_PATHS_IMPLICIT_ENV_ADD] = GetEnvVariablePaths("VK_ADD_IMPLICIT_LAYER_PATH", LAYER_TYPE_IMPLICIT);

    // LAYERS_PATHS_EXPLICIT_SYSTEM
    paths[LAYERS_PATHS_EXPLICIT_SYSTEM] = GetExplicitLayerPaths();

    // LAYERS_PATHS_EXPLICIT_ENV_SET: VK_LAYER_PATH env variables
    paths[LAYERS_PATHS_EXPLICIT_ENV_SET] = GetEnvVariablePaths("VK_LAYER_PATH", LAYER_TYPE_EXPLICIT);

    // LAYERS_PATHS_EXPLICIT_ENV_ADD: VK_ADD_LAYER_PATH env variables
    paths[LAYERS_PATHS_EXPLICIT_ENV_ADD] = GetEnvVariablePaths("VK_ADD_LAYER_PATH", LAYER_TYPE_EXPLICIT);

    // LAYERS_PATHS_SDK
    const Path sdk_explicit_layers_path(Path::SDK_EXPLICIT_LAYERS);
    if (!sdk_explicit_layers_path.Empty()) {
        paths[LAYERS_PATHS_SDK].push_back(sdk_explicit_layers_path);
    }

    // LAYERS_PATHS_GUI
    std::vector<Path> added_paths = this->BuildLayerPaths();
    paths[LAYERS_PATHS_GUI].insert(paths[LAYERS_PATHS_GUI].begin(), added_paths.begin(), added_paths.end());

    return paths;
}

// Find all layer manifests in the layers search paths, each manifest listed once with the type of its first search path.
std::vector<InstalledLayerManifest> LayerManager::GatherInstalledLayerManifests() const {
    const std::array<std::vector<Path>, LAYERS_PATHS_COUNT>& paths = this->BuildLayersSearchPaths();

    // The same directory is commonly found through several search paths (e.g. the registry, ${VULKAN_SDK} and the user
    // added paths). Loading a manifest file a second time always ends as LAYER_LOAD_UNMODIFIED, but only after parsing
    // the entire manifest which is very costly for large layers such as VK_LAYER_KHRONOS_validation.
    std::set<Path> found_manifests;
    std::vector<InstalledLayerManifest> result;

    for (std::size_t group_index = 0, group_count = paths.size(); group_index < group_count; ++group_index) {
        const LayerType type = ::GetLayerType(static_cast<LayersPaths>(group_index));

        const std::vector<Path>& paths_group = paths[group_index];
        for (std::size_t i = 0, n = paths_group.size(); i < n; ++i) {
            const std::vector<Path>& layers_paths = ::CollectLayersPaths(paths_group[i]);

            for (std::size_t p = 0, o = layers_paths.size(); p < o; ++p) {
                if (!found_manifests.insert(layers_paths[p]).second) {
                    continue;  // Already found in a previous search path
                }

                result.push_back(InstalledLayerManifest{layers_paths[p], type});
            }
        }
    }

    return result;
}

// Find all installed layers on the system.
void LayerManager::LoadAllInstalledLayers(ConfiguratorMode configurator_mode) {
    const std::vector<InstalledLayerManifest>& manifests = this->GatherInstalledLayerManifests();

    for (std::size_t i = 0, n = manifests.size(); i < n; ++i) {
        this->LoadLayers(manifests[i].path, manifests[i].type, configurator_mode);
    }

    // this->ApplyLayerDescriptor();
}

LayerValidated LayerManager::Validate(const Path& layer_path, QString json_text, ConfiguratorMode configurator_mode) {
    JsonValidator validator;
    bool result = validator.Check(json_text);

    if (!result) {
        switch (configurator_mode) {
            default: {
            } break;
            case CONFIGURATOR_MODE_GUI: {
                if (this->hide_validation_message_paths.find(layer_path) != this->hide_validation_message_paths.end()) {
                    break;
                }

                QMessageBox alert;
                alert.setWindowTitle("Failed to load a layer manifest...");
                alert.setText(format("%s is not a valid layer file", layer_path.AbsolutePath().c_str()).c_str());
                alert.setInformativeText("Do you want to save the JSON schema validation log?");
                alert.setIcon(QMessageBox::Critical);
                alert.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
                alert.setDefaultButton(QMessageBox::Yes);
                alert.setCheckBox(new QCheckBox("Do not show again for this layer manifest."));
                int result = alert.exec();
                if (alert.checkBox()->isChecked()) {
                    this->hide_validation_message_paths.insert(layer_path);
                }
                if (result == QMessageBox::Yes) {
                    const QString& selected_path = QFileDialog::getSaveFileName(
                        nullptr, format("Export %s validation log", layer_path.AbsolutePath().c_str()).c_str(),
                        (AbsolutePath(Path::HOME) + "/" + layer_path.Basename() + "_log.txt").c_str(), "Log(*.txt)");
                    QFile log_file(selected_path);
                    const bool result = log_file.open(QIODevice::WriteOnly | QIODevice::Text);
                    if (result) {
                        QDesktopServices::openUrl(QUrl::fromLocalFile(selected_path));
                        log_file.write(validator.message.toStdString().c_str());
                        log_file.close();
                    } else {
                        QMessageBox alert;
                        alert.setWindowTitle("Failed to save layer manifest log...");
                        alert.setText(format("Couldn't not open %s file...", selected_path.toStdString().c_str()).c_str());
                        alert.setIcon(QMessageBox::Critical);
                        alert.exec();
                    }
                }
            } break;
            case CONFIGURATOR_MODE_CMD: {
                fprintf(stderr, "vkconfig: [ERROR] Couldn't validate layer file: %s\n", layer_path.AbsolutePath().c_str());
                fprintf(stderr, "\n%s\n)", validator.message.toStdString().c_str());
            } break;
        }
    }

    return result ? LAYER_VALIDATE_PASS : LAYER_VALIDATE_FAIL;
}

LayerDescriptor LayerManager::GetDescriptor(const Path& layer_path, const std::string& layer_key) const {
    // A layer already loaded has the up-to-date descriptor
    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        const Layer& layer = this->available_layers[i];
        if (layer.manifest_path == layer_path && layer.key == layer_key) {
            return layer.descriptor;
        }
    }

    // Otherwise use the descriptor stored by the previous Vulkan Configurator run
    auto it = layer_init.find(layer_path);
    if (it != layer_init.end()) {
        const std::vector<LayerDisplay>& data = it->second;
        for (std::size_t i = 0, n = data.size(); i < n; ++i) {
            const LayerDisplay& display = data[i];
            if (display.id.key == layer_key) {
                return display.descriptor;
            }
        }
    }

    return LayerDescriptor();
}

LayerLoadStatus LayerManager::LoadLayers(const Path& layer_path, LayerType type, ConfiguratorMode configurator_mode,
                                         LayerValidated* validated) {
    if (validated != nullptr) {
        *validated = LAYER_VALIDATE_NONE;
    }

    QFile file(layer_path.AbsolutePath().c_str());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        assert(0);
        return LAYER_LOAD_INVALID;
    }

    QString json_text = file.readAll();
    file.close();

    // Convert the text to a JSON document & validate it.
    // It does need to be a valid json formatted file.
    QJsonParseError json_parse_error;
    const QJsonDocument& json_document = QJsonDocument::fromJson(json_text.toUtf8(), &json_parse_error);
    if (json_parse_error.error != QJsonParseError::NoError) {
        return LAYER_LOAD_INVALID;
    }

    // Make sure it's not empty
    if (json_document.isNull() || json_document.isEmpty()) {
        return LAYER_LOAD_INVALID;
    }

    Version file_format_version;
    const QJsonObject& json_root_object = json_document.object();
    if (json_root_object.value("file_format_version") != QJsonValue::Undefined) {
        file_format_version = Version(json_root_object.value("file_format_version").toString().toStdString().c_str());
    }

    LayerLoadStatus status = LAYER_LOAD_ADDED;
    const std::string& last_modified = layer_path.LastModified();

    if (json_root_object.value("layers") != QJsonValue::Undefined) {
        const QJsonArray& json_layers_array = json_root_object.value("layers").toArray();

        for (int i = 0, n = json_layers_array.size(); i < n; ++i) {
            const QJsonObject& json_layer_object = json_layers_array[i].toObject();

            if (!IsLayerHeaderValid(json_layer_object)) {
                status = LAYER_LOAD_INVALID;
                continue;
            }

            std::string key = ReadStringValue(json_layer_object, "name");

            if (key == "VK_LAYER_LUNARG_override" || !(key.rfind("VK_", 0) == 0)) {
                status = LAYER_LOAD_IGNORED;
                continue;
            }

            const LayerDescriptor& descriptor =
                this->UpdateDescriptor(layer_path, key, last_modified, json_text, configurator_mode);

            if (validated != nullptr && *validated != LAYER_VALIDATE_FAIL) {
                *validated = descriptor.validated;
            }

            status = this->LoadLayer(json_layer_object, layer_path, type, file_format_version, descriptor);
        }
    } else if (json_root_object.value("layer") != QJsonValue::Undefined) {
        const QJsonObject& json_layer_object = json_root_object.value("layer").toObject();

        if (!IsLayerHeaderValid(json_layer_object)) {
            return LAYER_LOAD_INVALID;
        }

        std::string layer_key = ReadStringValue(json_layer_object, "name");

        if (layer_key == "VK_LAYER_LUNARG_override" || !(layer_key.rfind("VK_", 0) == 0)) {
            return LAYER_LOAD_IGNORED;
        }

        const LayerDescriptor& descriptor =
            this->UpdateDescriptor(layer_path, layer_key, last_modified, json_text, configurator_mode);

        if (validated != nullptr) {
            *validated = descriptor.validated;
        }

        status = this->LoadLayer(json_layer_object, layer_path, type, file_format_version, descriptor);
    } else {
        assert(0);
    }

    return status;
}

LayerDescriptor LayerManager::UpdateDescriptor(const Path& layer_path, const std::string& layer_key,
                                               const std::string& last_modified, const QString& json_text,
                                               ConfiguratorMode configurator_mode) {
    LayerDescriptor descriptor = this->GetDescriptor(layer_path, layer_key);

    const bool modified = descriptor.last_modified != last_modified;

    if (this->validate_manifests && (modified || descriptor.validated != LAYER_VALIDATE_PASS)) {
        descriptor.validated = this->Validate(layer_path, json_text, configurator_mode);
    } else if (modified) {
        descriptor.validated = LAYER_VALIDATE_NONE;  // The previous validation result doesn't apply to the modified manifest
    }

    descriptor.last_modified = last_modified;

    return descriptor;
}

LayerLoadStatus LayerManager::LoadLayer(const QJsonObject& json_layer_object, const Path& layer_path, LayerType type,
                                        Version file_format_version, LayerDescriptor descriptor) {
    Layer layer;
    layer.type = type;
    layer.manifest_path = layer_path;
    layer.file_format_version = file_format_version;
    layer.descriptor = descriptor;

    LayerLoadStatus status = layer.Load(json_layer_object);
    if (status == LAYER_LOAD_INVALID || status == LAYER_LOAD_IGNORED) {
        return status;
    }

    Layer* duplicated_layer = this->Find(layer.GetId(), false);
    if (duplicated_layer != nullptr) {
        if (duplicated_layer->descriptor.removed) {
            duplicated_layer->descriptor.removed = false;
            duplicated_layer->descriptor.enabled = true;
        } else if (duplicated_layer->descriptor.last_modified != layer.descriptor.last_modified) {
            // Reload when the manifest was updated
            LayerLoadStatus reloaded_status = duplicated_layer->Load(json_layer_object);
            status = reloaded_status == LAYER_LOAD_ADDED ? LAYER_LOAD_RELOADED : reloaded_status;
        } else {
            status = LAYER_LOAD_UNMODIFIED;
        }

        // Keep the descriptor of the loaded layer in sync with its manifest so the next reload only reloads further changes
        duplicated_layer->descriptor.last_modified = layer.descriptor.last_modified;
        duplicated_layer->descriptor.validated = layer.descriptor.validated;
    } else {
        this->available_layers.push_back(layer);
    }

    return status;
}

void LayerManager::RemoveLayer(LayerId id) {
    Layer* layer = this->Find(id, false);
    assert(layer);

    layer->descriptor.enabled = false;
    layer->descriptor.removed = true;
}

void LayerManager::EnableLayer(LayerId id, bool enable) {
    Layer* layer = this->Find(id, false);
    assert(layer);

    layer->descriptor.enabled = enable;
}

std::vector<std::string> LayerManager::GatherLayerNames() const {
    std::vector<std::string> result;

    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        if (!this->available_layers[i].descriptor.enabled) {
            continue;
        }

        if (std::find(result.begin(), result.end(), this->available_layers[i].key) != result.end()) {
            continue;
        }

        result.push_back(this->available_layers[i].key);
    }

    return result;
}

bool operator<(const LayerDisplay& a, const LayerDisplay& b) {
    if (a.id.key != b.id.key) {
        return a.id.key < b.id.key;
    } else if (a.id.api_version != b.id.api_version) {
        return a.id.api_version < b.id.api_version;
    } else {
        // Layers with the same key and API version but located in different paths are different layers
        return a.id.manifest_path < b.id.manifest_path;
    }
}

std::map<Path, std::map<std::string, LayerDisplay>> LayerManager::BuildLayerStoreList() const {
    std::map<Path, std::map<std::string, LayerDisplay>> result;

    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        const Layer* layer = &this->available_layers[i];
        if (layer == nullptr) {
            continue;
        }
        /*
        if (layer->descriptor.removed) {
            continue;
        }
        */
        LayerDisplay layer_display;
        layer_display.id.manifest_path = layer->manifest_path;
        layer_display.id.key = layer->key;
        layer_display.id.api_version = layer->api_version;
        layer_display.descriptor = layer->descriptor;

        auto it = result.find(layer->manifest_path);
        if (it == result.end()) {
            std::map<std::string, LayerDisplay> entry;
            entry.insert(std::make_pair(layer->key, layer_display));
            result.insert(std::make_pair(layer->manifest_path, entry));
        } else {
            auto jt = it->second.find(layer->key);
            if (jt == it->second.end()) {
                it->second.insert(std::make_pair(layer->key, layer_display));
            } else {
                assert(0);
            }
        }
    }

    for (auto it = this->layer_init.begin(), end = this->layer_init.end(); it != end; ++it) {
        auto jt = result.find(it->first);
        if (jt == result.end()) {
            const std::vector<LayerDisplay>& display = it->second;
            std::map<std::string, LayerDisplay> entry;

            for (std::size_t i = 0, n = display.size(); i < n; ++i) {
                entry.insert(std::make_pair(display[i].id.key, display[i]));
            }

            result.insert(std::make_pair(it->first, entry));
        }
    }

    return result;
}

std::set<LayerDisplay> LayerManager::BuildLayerDisplayList() const {
    std::set<LayerDisplay> result;

    for (std::size_t i = 0, n = this->available_layers.size(); i < n; ++i) {
        const Layer* layer = &this->available_layers[i];
        if (layer == nullptr) {
            continue;
        }
        if (layer->descriptor.removed) {
            continue;
        }

        LayerDisplay layer_display;
        layer_display.id.manifest_path = layer->manifest_path;
        layer_display.id.key = layer->key;
        layer_display.id.api_version = layer->api_version;
        layer_display.descriptor = layer->descriptor;
        result.insert(layer_display);
    }

    return result;
}

std::vector<Path> LayerManager::BuildLayerPaths() const {
    std::vector<Path> result;

    for (auto it = this->layer_init.begin(); it != this->layer_init.end(); ++it) {
        bool keep = false;

        for (auto jt = it->second.begin(); jt != it->second.end(); ++jt) {
            if (!jt->descriptor.removed) {
                keep = true;
                break;
            }
        }

        if (keep) {
            result.push_back(it->first);
        }
    }

    return result;
}

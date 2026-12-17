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

#include "../layer_manager.h"

#include <QTemporaryDir>
#include <QFile>
#include <QDateTime>

#include <gtest/gtest.h>

static void InitLayer(LayerManager& layer_manager) {
    const std::vector<Path>& layers_paths = ::CollectFilePaths(":/layers");

    for (std::size_t i = 0, n = layers_paths.size(); i < n; ++i) {
        layer_manager.LoadLayers(layers_paths[i], LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD);
    }
}

TEST(test_layer_manager, clear) {
    LayerManager layer_manager;

    EXPECT_TRUE(layer_manager.validate_manifests == false);
    EXPECT_TRUE(layer_manager.Empty());
    EXPECT_TRUE(layer_manager.Size() == 0);
}

TEST(test_layer_manager, load_json) {
    qunsetenv("VULKAN_SDK");

    QJsonObject json_object;

    LayerManager layer_manager;
    bool result = layer_manager.Load(json_object, CONFIGURATOR_MODE_CMD);
    EXPECT_TRUE(result);
}

TEST(test_layer_manager, save_json) {
    QJsonObject json_root_object;

    LayerManager layer_manager;
    bool result = layer_manager.Save(json_root_object);
    EXPECT_TRUE(result);
}

TEST(test_layer_manager, load_all) {
    LayerManager layer_manager;
    ::InitLayer(layer_manager);

    EXPECT_EQ(17, layer_manager.Size());
    EXPECT_TRUE(!layer_manager.Empty());

    layer_manager.Clear();
    EXPECT_TRUE(layer_manager.Empty());
}

TEST(test_layer_manager, load_dir) {
    LayerManager layer_manager;
    EXPECT_TRUE(layer_manager.Empty());

    ::InitLayer(layer_manager);
    EXPECT_TRUE(layer_manager.Find("VK_LAYER_LUNARG_reference_1_1_0", Version::LATEST) != nullptr);

    layer_manager.Clear();
    EXPECT_TRUE(layer_manager.Empty());
}

TEST(test_layer_manager, load_file) {
    qunsetenv("VULKAN_SDK");

    LayerManager layer_manager;
    EXPECT_TRUE(layer_manager.Empty());

    layer_manager.LoadLayers(":/layers/VK_LAYER_LUNARG_reference_1_1_0.json", LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD);

    EXPECT_TRUE(!layer_manager.Empty());
    EXPECT_EQ(1, layer_manager.Size());

    EXPECT_TRUE(layer_manager.Find("VK_LAYER_LUNARG_reference_1_1_0", Version::LATEST) != nullptr);

    layer_manager.Clear();
    EXPECT_TRUE(layer_manager.Empty());
}

TEST(test_layer_manager, reset) {
    LayerManager layer_manager;
    ::InitLayer(layer_manager);

    EXPECT_FALSE(layer_manager.Empty());

    layer_manager.Clear();
    EXPECT_TRUE(layer_manager.Empty());
}

TEST(test_layer_manager, find_single) {
    LayerManager layer_manager;
    ::InitLayer(layer_manager);

    EXPECT_TRUE(layer_manager.Find("VK_LAYER_LUNARG_test_03", Version::LATEST) != nullptr);

    const Layer* layer = layer_manager.Find("VK_LAYER_LUNARG_reference_1_1_0", Version::LATEST);
    EXPECT_TRUE(layer != nullptr);
    EXPECT_STREQ(layer->key.c_str(), "VK_LAYER_LUNARG_reference_1_1_0");
}

TEST(test_layer_manager, reload) {
    LayerManager layer_manager;
    ::InitLayer(layer_manager);

    EXPECT_TRUE(layer_manager.Size() > 1);

    const std::size_t initial_size = layer_manager.Size();

    LayerLoadStatus status1 =
        layer_manager.LoadLayers(":/layers/VK_LAYER_LUNARG_test_04.json", LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD);
    EXPECT_EQ(status1, LAYER_LOAD_UNMODIFIED);

    Layer* layer1 = layer_manager.FindFromManifest(":/layers/VK_LAYER_LUNARG_test_04.json", false);

    const std::size_t reloaded_size1 = layer_manager.Size();
    EXPECT_EQ(initial_size, reloaded_size1);

    LayerLoadStatus status2 =
        layer_manager.LoadLayers(":/layers/VK_LAYER_LUNARG_test_04.json", LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD);
    EXPECT_EQ(status2, LAYER_LOAD_UNMODIFIED);

    const std::size_t reloaded_size2 = layer_manager.Size();
    EXPECT_EQ(initial_size, reloaded_size2);
}

TEST(test_layer_manager, find_multiple) {
    LayerManager layer_manager;
    ::InitLayer(layer_manager);

    const Layer* layer135 = layer_manager.Find("VK_LAYER_LUNARG_version", Version(1, 1, 135));
    EXPECT_TRUE(layer135 != nullptr);
    EXPECT_STREQ(layer135->key.c_str(), "VK_LAYER_LUNARG_version");
    EXPECT_EQ(layer135->api_version, Version(1, 1, 135));

    const Layer* layer193 = layer_manager.Find("VK_LAYER_LUNARG_version", Version(1, 2, 193));
    EXPECT_TRUE(layer193 != nullptr);
    EXPECT_STREQ(layer193->key.c_str(), "VK_LAYER_LUNARG_version");
    EXPECT_EQ(layer193->api_version, Version(1, 2, 193));

    const Layer* layer204 = layer_manager.Find("VK_LAYER_LUNARG_version", Version(1, 3, 204));
    EXPECT_TRUE(layer204 != nullptr);
    EXPECT_STREQ(layer204->key.c_str(), "VK_LAYER_LUNARG_version");
    EXPECT_EQ(layer204->api_version, Version(1, 3, 204));

    const Layer* layer290 = layer_manager.Find("VK_LAYER_LUNARG_version", Version(1, 3, 290));
    EXPECT_TRUE(layer290 != nullptr);
    EXPECT_STREQ(layer290->key.c_str(), "VK_LAYER_LUNARG_version");
    EXPECT_EQ(layer290->api_version, Version(1, 3, 290));

    const Layer* layer_latest = layer_manager.Find("VK_LAYER_LUNARG_version", Version::LATEST);
    EXPECT_TRUE(layer_latest != nullptr);
    EXPECT_STREQ(layer_latest->key.c_str(), "VK_LAYER_LUNARG_version");
    EXPECT_EQ(layer_latest->api_version, Version(1, 3, 290));

    const Layer* layer_version_not_found = layer_manager.Find("VK_LAYER_LUNARG_version", Version(1, 3, 208));
    EXPECT_TRUE(layer_version_not_found != nullptr);
    EXPECT_TRUE(layer_version_not_found == layer_latest);

    const Layer* layer_not_found_key = layer_manager.Find("VK_LAYER_LUNARG_version_not_found", Version(1, 3, 290));
    EXPECT_TRUE(layer_not_found_key == nullptr);
}

TEST(test_layer_manager, FindLastModified) {
    LayerManager layer_manager;
    ::InitLayer(layer_manager);

    const std::size_t initial_count = layer_manager.Size();

    Layer* layer204_modified = layer_manager.FindFromManifest(":/layers/VK_LAYER_LUNARG_version_204.json", false);
    layer204_modified->descriptor.last_modified = "1";
    Path modified_path = layer204_modified->manifest_path;
    layer204_modified->manifest_path = ":/layers/VK_LAYER_LUNARG_version_204_copy.json";

    ::InitLayer(layer_manager);
    const std::size_t reloaded_count = layer_manager.Size();
    EXPECT_EQ(initial_count + 1, reloaded_count);

    Layer* layer204 = layer_manager.FindFromManifest(":/layers/VK_LAYER_LUNARG_version_204.json", false);
    layer204->descriptor.last_modified = "0";

    Layer* layer204_first = layer_manager.FindFromManifest(":/layers/VK_LAYER_LUNARG_version_204_copy.json", false);
    Layer* layer204_copy = layer_manager.FindFromManifest(":/layers/VK_LAYER_LUNARG_version_204.json", false);

    const Layer* last0 = layer_manager.FindLastModified("VK_LAYER_LUNARG_version", Version(1, 3, 204));
    EXPECT_EQ(layer204_first, last0);

    layer204_copy->descriptor.last_modified = "2";
    const Layer* last1 = layer_manager.FindLastModified("VK_LAYER_LUNARG_version", Version(1, 3, 204));
    EXPECT_EQ(layer204_copy, last1);
}

TEST(test_layer_manager, FindFromManifest) {
    LayerManager layer_manager;
    ::InitLayer(layer_manager);

    const std::size_t initial_count = layer_manager.Size();

    Layer* layer204 = layer_manager.FindFromManifest(":/layers/VK_LAYER_LUNARG_version_204.json", false);
    EXPECT_TRUE(layer204 != nullptr);
    EXPECT_STREQ(layer204->key.c_str(), "VK_LAYER_LUNARG_version");
    EXPECT_EQ(layer204->api_version, Version(1, 3, 204));

    Layer* layer208 = layer_manager.FindFromManifest(":/layers/VK_LAYER_LUNARG_version_208.json", false);
    EXPECT_TRUE(layer208 == nullptr);

    layer204->descriptor.enabled = false;

    Layer* layer204_disabledA = layer_manager.FindFromManifest(":/layers/VK_LAYER_LUNARG_version_204.json", false);
    EXPECT_TRUE(layer204_disabledA == nullptr);
    Layer* layer204_disabledB =
        layer_manager.FindFromManifest(":/layers/VK_LAYER_LUNARG_version_204.json", true);  // find disabled layers anyway
    EXPECT_TRUE(layer204_disabledB != nullptr);

    Layer* layer204_disabledC = layer_manager.FindFromManifest(":/layers/VK_LAYER_LUNARG_version_204.json", true);
    EXPECT_TRUE(layer204_disabledC != nullptr);

    ::InitLayer(layer_manager);
    const std::size_t enabled_count = layer_manager.Size();
    EXPECT_EQ(initial_count, enabled_count);

    ::InitLayer(layer_manager);
    const std::size_t disabled_count = layer_manager.Size();
    EXPECT_EQ(initial_count, disabled_count);
}

TEST(test_layer_manager, GatherManifests) {
    LayerManager layer_manager;
    ::InitLayer(layer_manager);

    const std::vector<Path>& versions_notfound = layer_manager.GatherManifests("VK_LAYER_LUNARG_version_not_found");
    EXPECT_TRUE(versions_notfound.empty());

    const std::vector<Path>& versions_found = layer_manager.GatherManifests("VK_LAYER_LUNARG_version");
    EXPECT_FALSE(versions_found.empty());
    EXPECT_EQ(versions_found.size(), 4);

    const Layer* layer0 = layer_manager.FindFromManifest(versions_found[0]);
    EXPECT_EQ(layer0->api_version, Version(1, 3, 290));
    const Layer* layer1 = layer_manager.FindFromManifest(versions_found[1]);
    EXPECT_EQ(layer1->api_version, Version(1, 3, 204));
    Layer* layer2 = layer_manager.FindFromManifest(versions_found[2]);
    EXPECT_EQ(layer2->api_version, Version(1, 2, 193));
    const Layer* layer3 = layer_manager.FindFromManifest(versions_found[3]);
    EXPECT_EQ(layer3->api_version, Version(1, 1, 135));

    layer2->descriptor.enabled = false;

    const Layer* layer193 = layer_manager.Find("VK_LAYER_LUNARG_version", Version(1, 2, 193));
    EXPECT_TRUE(layer193 != nullptr);

    Layer* layer_edit = layer_manager.FindFromManifest(layer193->manifest_path);

    const std::vector<Path>& versions_found_b = layer_manager.GatherManifests("VK_LAYER_LUNARG_version");
    EXPECT_FALSE(versions_found_b.empty());
    EXPECT_EQ(versions_found_b.size(), 3);
    const Layer* layerB0 = layer_manager.FindFromManifest(versions_found_b[0]);
    EXPECT_EQ(layerB0->api_version, Version(1, 3, 290));
    const Layer* layerB1 = layer_manager.FindFromManifest(versions_found_b[1]);
    EXPECT_EQ(layerB1->api_version, Version(1, 3, 204));
    const Layer* layerB2 = layer_manager.FindFromManifest(versions_found_b[2]);
    EXPECT_EQ(layerB2->api_version, Version(1, 1, 135));
}

TEST(test_layer_manager, GatherVersions) {
    LayerManager layer_manager;
    ::InitLayer(layer_manager);

    const std::vector<Version>& versions_notfound = layer_manager.GatherVersions("VK_LAYER_LUNARG_version_not_found");
    EXPECT_TRUE(versions_notfound.empty());

    const std::vector<Version>& versions_found = layer_manager.GatherVersions("VK_LAYER_LUNARG_version");
    EXPECT_FALSE(versions_found.empty());
    EXPECT_EQ(versions_found.size(), 4);
    EXPECT_EQ(versions_found[0], Version(1, 3, 290));
    EXPECT_EQ(versions_found[1], Version(1, 3, 204));
    EXPECT_EQ(versions_found[2], Version(1, 2, 193));
    EXPECT_EQ(versions_found[3], Version(1, 1, 135));

    LayerId layer_id{Path(":/layers/VK_LAYER_LUNARG_version_193.json"), "VK_LAYER_LUNARG_version", Version(1, 2, 193)};

    Layer* layer193 = layer_manager.Find(layer_id);
    EXPECT_TRUE(layer193 != nullptr);

    layer193->descriptor.enabled = false;

    const std::vector<Version>& versions_found_b = layer_manager.GatherVersions("VK_LAYER_LUNARG_version");
    EXPECT_FALSE(versions_found_b.empty());
    EXPECT_EQ(versions_found_b.size(), 3);
    EXPECT_EQ(versions_found_b[0], Version(1, 3, 290));
    EXPECT_EQ(versions_found_b[1], Version(1, 3, 204));
    EXPECT_EQ(versions_found_b[2], Version(1, 1, 135));
}

TEST(test_layer_manager, BuildLayerNameList) {
    LayerManager layer_manager;
    ::InitLayer(layer_manager);

    EXPECT_EQ(layer_manager.GatherLayerNames().size(), 14);
}

TEST(test_layer_manager, avoid_duplicate) {
    qunsetenv("VULKAN_SDK");

    LayerManager layer_manager;
    EXPECT_TRUE(layer_manager.Empty());

    ::InitLayer(layer_manager);
    std::size_t first_load_count = layer_manager.Size();

    ::InitLayer(layer_manager);
    std::size_t second_load_count = layer_manager.Size();

    EXPECT_EQ(first_load_count, second_load_count);
}

TEST(test_layer_manager, load_all_installed_same_path_twice) {
    qunsetenv("VULKAN_SDK");
    qunsetenv("VK_LAYER_PATH");
    qunsetenv("VK_ADD_LAYER_PATH");

    QTemporaryDir layers_dir;
    ASSERT_TRUE(layers_dir.isValid());
    const QString manifest_path = layers_dir.filePath("VK_LAYER_LUNARG_reference_1_1_0.json");
    ASSERT_TRUE(QFile::copy(":/layers/VK_LAYER_LUNARG_reference_1_1_0.json", manifest_path));

    // The layers directory is found through a single search path
    qputenv("VK_LAYER_PATH", layers_dir.path().toUtf8());

    LayerManager layer_manager_once;
    layer_manager_once.LoadAllInstalledLayers(CONFIGURATOR_MODE_CMD);
    const std::size_t count_once = layer_manager_once.Size();

    // The same layers directory is found through two search paths
    qputenv("VK_ADD_LAYER_PATH", layers_dir.path().toUtf8());

    LayerManager layer_manager_twice;
    layer_manager_twice.LoadAllInstalledLayers(CONFIGURATOR_MODE_CMD);
    const std::size_t count_twice = layer_manager_twice.Size();

    qunsetenv("VK_LAYER_PATH");
    qunsetenv("VK_ADD_LAYER_PATH");

    EXPECT_EQ(count_once, count_twice);

    const Layer* layer = layer_manager_twice.Find("VK_LAYER_LUNARG_reference_1_1_0", Version::LATEST);
    ASSERT_TRUE(layer != nullptr);
    EXPECT_EQ(Path(manifest_path.toStdString()), layer->manifest_path);
    EXPECT_EQ(LAYER_TYPE_EXPLICIT, layer->type);
}

TEST(test_layer_manager, gather_installed_layer_manifests) {
    qunsetenv("VULKAN_SDK");
    qunsetenv("VK_LAYER_PATH");
    qunsetenv("VK_ADD_LAYER_PATH");

    QTemporaryDir layers_dir;
    ASSERT_TRUE(layers_dir.isValid());
    const QString manifest_path = layers_dir.filePath("VK_LAYER_LUNARG_reference_1_1_0.json");
    ASSERT_TRUE(QFile::copy(":/layers/VK_LAYER_LUNARG_reference_1_1_0.json", manifest_path));

    // The same layers directory is found through two search paths
    qputenv("VK_LAYER_PATH", layers_dir.path().toUtf8());
    qputenv("VK_ADD_LAYER_PATH", layers_dir.path().toUtf8());

    LayerManager layer_manager;
    const std::vector<InstalledLayerManifest>& manifests = layer_manager.GatherInstalledLayerManifests();

    qunsetenv("VK_LAYER_PATH");
    qunsetenv("VK_ADD_LAYER_PATH");

    std::size_t found_count = 0;
    for (std::size_t i = 0, n = manifests.size(); i < n; ++i) {
        if (manifests[i].path == Path(manifest_path.toStdString())) {
            ++found_count;
            EXPECT_EQ(LAYER_TYPE_EXPLICIT, manifests[i].type);
        }
    }
    EXPECT_EQ(1, found_count);
}

// Write a layer manifest, set its last modification time a number of seconds after 'base_time'
static void WriteReloadManifest(const QString& path, const char* description, bool valid, const QDateTime& base_time, int seconds) {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate));
    file.write(format("{\n"
                      "    \"file_format_version\": \"1.2.0\",\n"
                      "    \"layer\": {\n"
                      "        \"name\": \"VK_LAYER_LUNARG_reload_test\",\n"
                      "        \"type\": \"GLOBAL\",\n"
                      "        \"library_path\": \"VkLayer_reload_test.dll\",\n"
                      "        \"api_version\": \"1.4.300\",\n"
                      "        \"implementation_version\": \"1\",\n"
                      "        %s"
                      "        \"description\": \"%s\"\n"
                      "    }\n"
                      "}\n",
                      valid ? "" : "\"not_a_layer_property\": true,\n", description)
                   .c_str());
    file.close();

    ASSERT_TRUE(file.open(QIODevice::ReadWrite));
    ASSERT_TRUE(file.setFileTime(base_time.addSecs(seconds), QFileDevice::FileModificationTime));
}

TEST(test_layer_manager, reload_modified_manifest) {
    QTemporaryDir layers_dir;
    ASSERT_TRUE(layers_dir.isValid());
    const QString manifest_path = layers_dir.filePath("VK_LAYER_LUNARG_reload_test.json");
    const QDateTime base_time = QDateTime::currentDateTime().addDays(-1);

    LayerManager layer_manager;
    layer_manager.validate_manifests = false;

    WriteReloadManifest(manifest_path, "first", true, base_time, 0);
    EXPECT_EQ(LAYER_LOAD_ADDED, layer_manager.LoadLayers(manifest_path.toStdString(), LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD));
    EXPECT_EQ(LAYER_LOAD_UNMODIFIED,
              layer_manager.LoadLayers(manifest_path.toStdString(), LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD));

    // The modified manifest is reloaded once
    WriteReloadManifest(manifest_path, "second", true, base_time, 10);
    EXPECT_EQ(LAYER_LOAD_RELOADED,
              layer_manager.LoadLayers(manifest_path.toStdString(), LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD));
    EXPECT_EQ(LAYER_LOAD_UNMODIFIED,
              layer_manager.LoadLayers(manifest_path.toStdString(), LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD));

    const Layer* layer = layer_manager.FindFromManifest(manifest_path.toStdString(), true);
    ASSERT_TRUE(layer != nullptr);
    EXPECT_STREQ("second", layer->description.c_str());
    EXPECT_EQ(1, layer_manager.Size());
}

TEST(test_layer_manager, reload_validate_modified_manifest) {
    QTemporaryDir layers_dir;
    ASSERT_TRUE(layers_dir.isValid());
    const QString manifest_path = layers_dir.filePath("VK_LAYER_LUNARG_reload_test.json");
    const QDateTime base_time = QDateTime::currentDateTime().addDays(-1);

    LayerManager layer_manager;
    layer_manager.validate_manifests = true;

    WriteReloadManifest(manifest_path, "valid", true, base_time, 0);
    LayerValidated validated = LAYER_VALIDATE_NONE;
    EXPECT_EQ(LAYER_LOAD_ADDED,
              layer_manager.LoadLayers(manifest_path.toStdString(), LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD, &validated));
    EXPECT_EQ(LAYER_VALIDATE_PASS, validated);

    // The modified manifest is reloaded and validated again
    WriteReloadManifest(manifest_path, "invalid", false, base_time, 10);
    EXPECT_EQ(LAYER_LOAD_RELOADED,
              layer_manager.LoadLayers(manifest_path.toStdString(), LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD, &validated));
    EXPECT_EQ(LAYER_VALIDATE_FAIL, validated);

    const Layer* layer = layer_manager.FindFromManifest(manifest_path.toStdString(), true);
    ASSERT_TRUE(layer != nullptr);
    EXPECT_EQ(LAYER_VALIDATE_FAIL, layer->descriptor.validated);

    EXPECT_EQ(LAYER_LOAD_UNMODIFIED,
              layer_manager.LoadLayers(manifest_path.toStdString(), LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD, &validated));
    EXPECT_EQ(LAYER_VALIDATE_FAIL, validated);

    // A manifest modified while validation is disabled is validated once validation is enabled
    layer_manager.validate_manifests = false;
    WriteReloadManifest(manifest_path, "fixed", true, base_time, 20);
    EXPECT_EQ(LAYER_LOAD_RELOADED,
              layer_manager.LoadLayers(manifest_path.toStdString(), LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD, &validated));
    EXPECT_EQ(LAYER_VALIDATE_NONE, validated);

    layer_manager.validate_manifests = true;
    EXPECT_EQ(LAYER_LOAD_UNMODIFIED,
              layer_manager.LoadLayers(manifest_path.toStdString(), LAYER_TYPE_EXPLICIT, CONFIGURATOR_MODE_CMD, &validated));
    EXPECT_EQ(LAYER_VALIDATE_PASS, validated);
    EXPECT_EQ(LAYER_VALIDATE_PASS, layer->descriptor.validated);
}

TEST(test_layer_manager, LayerDisplay_same_version_different_paths) {
    LayerDisplay layer_a;
    layer_a.id.key = "VK_LAYER_LUNARG_test";
    layer_a.id.api_version = Version(1, 4, 363);
    layer_a.id.manifest_path = Path("/path_a/VkLayer_test.json");

    LayerDisplay layer_b = layer_a;
    layer_b.id.manifest_path = Path("/path_b/VkLayer_test.json");

    std::set<LayerDisplay> layers;
    layers.insert(layer_a);
    layers.insert(layer_b);
    layers.insert(layer_a);

    EXPECT_TRUE(layers.size() == 2);
}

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

#include "../setting_list.h"
#include "../layer.h"
#include "../type_platform.h"

#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>

#include <gtest/gtest.h>

inline SettingMetaList* InstantiateList(Layer& layer, const std::string& key) {
    return static_cast<SettingMetaList*>(layer.Instantiate(layer.settings, key, SETTING_LIST));
}

TEST(test_setting_type_list, init) { EXPECT_EQ(SETTING_LIST, SettingMetaList::TYPE); }

TEST(test_setting_type_list, meta_equal) {
    Layer layer;

    SettingMetaList* meta0 = InstantiateList(layer, "key");
    SettingMetaList* meta1 = InstantiateList(layer, "key");
    EXPECT_EQ(*meta0, *meta1);
}

TEST(test_setting_type_list, data_equal) {
    Layer layer;

    SettingMetaList* meta = InstantiateList(layer, "key");

    SettingDataList* data0 = Instantiate<SettingDataList>(meta);
    EXPECT_STREQ(meta->key.c_str(), data0->key.c_str());

    SettingDataList* data1 = Instantiate<SettingDataList>(meta);
    EXPECT_STREQ(meta->key.c_str(), data0->key.c_str());

    EXPECT_EQ(*data0, *data1);
}

TEST(test_setting_type_list, value) {
    EnabledNumberOrString A("A");
    EnabledNumberOrString B("B");
    B.enabled = true;
    EnabledNumberOrString C("C");
    C.enabled = false;

    EnabledNumberOrString D("D");
    EnabledNumberOrString E("E");
    E.enabled = true;
    EnabledNumberOrString F("F");
    F.enabled = false;

    Layer layer;

    SettingMetaList* meta = InstantiateList(layer, "key");
    meta->default_value.push_back(A);
    meta->default_value.push_back(B);
    meta->default_value.push_back(C);
    EXPECT_STREQ("A,B", meta->Export(EXPORT_MODE_DOC).c_str());
    EXPECT_STREQ("A,B", meta->Export(EXPORT_MODE_OVERRIDE).c_str());

    SettingDataList* dataA = Instantiate<SettingDataList>(meta);
    EXPECT_EQ(dataA->value, meta->default_value);

    EXPECT_STREQ("A,B", dataA->Export(EXPORT_MODE_DOC).c_str());
    EXPECT_STREQ("A,B", dataA->Export(EXPORT_MODE_OVERRIDE).c_str());

    meta->default_value.clear();
    meta->default_value.push_back(D);
    meta->default_value.push_back(E);
    meta->default_value.push_back(F);
    EXPECT_STREQ("D,E", meta->Export(EXPORT_MODE_DOC).c_str());
    EXPECT_STREQ("D,E", meta->Export(EXPORT_MODE_OVERRIDE).c_str());

    SettingDataList* dataC = Instantiate<SettingDataList>(meta);
    EXPECT_EQ(dataC->value, meta->default_value);

    EXPECT_STREQ("D,E", dataC->Export(EXPORT_MODE_DOC).c_str());
    EXPECT_STREQ("D,E", dataC->Export(EXPORT_MODE_OVERRIDE).c_str());
}

void LoadVUIDs(std::vector<NumberOrString>& value);

// Creates <sdk>/share/vulkan/registry/validusage.json listing the given VUIDs
static void CreateValidUsage(const QTemporaryDir& sdk_dir, const std::vector<std::string>& vuids) {
    QJsonArray json_vuids;
    for (std::size_t i = 0, n = vuids.size(); i < n; ++i) {
        QJsonObject json_vuid;
        json_vuid.insert("vuid", vuids[i].c_str());
        json_vuid.insert("text", "");
        json_vuids.append(json_vuid);
    }

    QJsonObject json_command;
    json_command.insert("core", json_vuids);

    QJsonObject json_validation;
    json_validation.insert("vkCreateInstance", json_command);

    QJsonObject json_root;
    json_root.insert("validation", json_validation);

    const QString registry_dir = sdk_dir.filePath("share/vulkan/registry");
    ASSERT_TRUE(QDir().mkpath(registry_dir));

    QFile file(registry_dir + "/validusage.json");
    ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write(QJsonDocument(json_root).toJson());
}

TEST(test_setting_type_list, validation_list) {
    QTemporaryDir sdk_dir;
    ASSERT_TRUE(sdk_dir.isValid());
    CreateValidUsage(sdk_dir, {"VUID-A", "VUID-B", "VUID-C"});
    qputenv("VULKAN_SDK", sdk_dir.path().toUtf8());

    std::vector<NumberOrString> list;
    LoadVUIDs(list);

    ASSERT_EQ(3, list.size());
    EXPECT_STREQ("VUID-A", list[0].key.c_str());
    EXPECT_STREQ("VUID-C", list[2].key.c_str());

    // Loaded again from the cache, appended to the existing values
    LoadVUIDs(list);
    EXPECT_EQ(6, list.size());

    qunsetenv("VULKAN_SDK");
}

TEST(test_setting_type_list, validation_list_other_sdk) {
    QTemporaryDir sdk_dir_a;
    ASSERT_TRUE(sdk_dir_a.isValid());
    CreateValidUsage(sdk_dir_a, {"VUID-A", "VUID-B"});

    QTemporaryDir sdk_dir_b;
    ASSERT_TRUE(sdk_dir_b.isValid());
    CreateValidUsage(sdk_dir_b, {"VUID-X"});

    qputenv("VULKAN_SDK", sdk_dir_a.path().toUtf8());
    std::vector<NumberOrString> list_a;
    LoadVUIDs(list_a);
    EXPECT_EQ(2, list_a.size());

    // The cache is not used when validusage.json is found at another location
    qputenv("VULKAN_SDK", sdk_dir_b.path().toUtf8());
    std::vector<NumberOrString> list_b;
    LoadVUIDs(list_b);
    ASSERT_EQ(1, list_b.size());
    EXPECT_STREQ("VUID-X", list_b[0].key.c_str());

    qunsetenv("VULKAN_SDK");
}

TEST(test_setting_type_list, validation_list_no_sdk) {
    qunsetenv("VULKAN_SDK");

    std::vector<NumberOrString> list;
    LoadVUIDs(list);

    // Without the Vulkan SDK, only a system-wide Vulkan-Headers registry provides validusage.json
    if (VKC_ENV == VKC_ENV_WIN32) {
        EXPECT_TRUE(list.empty());
    }
}

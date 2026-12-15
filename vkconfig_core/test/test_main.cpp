/*
 * Copyright (c) 2026 Valve Corporation
 * Copyright (c) 2026 LunarG, Inc.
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
 */

#include "../configurator.h"
#include "../path.h"

#include <gtest/gtest.h>

#include <QByteArray>
#include <QDir>
#include <QTemporaryDir>

#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>

#ifndef _WIN32
extern char** environ;
#endif

typedef std::map<std::string, std::string> EnvironmentVariables;

static EnvironmentVariables GetEnvironmentVariables() {
#ifdef _WIN32
    char** variables = _environ;
#else
    char** variables = environ;
#endif

    EnvironmentVariables result;
    for (char** variable = variables; variable != nullptr && *variable != nullptr; ++variable) {
        const std::string entry(*variable);

        // On Windows, hidden variables like "=C:" can't be set by the process
        if (entry.empty() || entry[0] == '=') {
            continue;
        }

        const std::size_t separator = entry.find('=');
        if (separator == std::string::npos) {
            continue;
        }

        result[entry.substr(0, separator)] = entry.substr(separator + 1);
    }

    return result;
}

static void RestoreEnvironmentVariables(const EnvironmentVariables& saved) {
    const EnvironmentVariables current = GetEnvironmentVariables();

    for (EnvironmentVariables::const_iterator it = current.begin(); it != current.end(); ++it) {
        if (saved.find(it->first) == saved.end()) {
            qunsetenv(it->first.c_str());
        }
    }

    for (EnvironmentVariables::const_iterator it = saved.begin(); it != saved.end(); ++it) {
        EnvironmentVariables::const_iterator found = current.find(it->first);
        if (found == current.end() || found->second != it->second) {
            qputenv(it->first.c_str(), QByteArray::fromStdString(it->second));
        }
    }
}

// Isolates each test from the user system and from the other tests, whether the test passes or fails:
// - Each test runs in a new sandbox directory, used as the current directory and as the home directory.
// - The environment variables, the current directory and the Configurator singleton are restored when the test ends.
// If a test aborts, nothing leaks to the next run: the environment dies with the process and the sandbox is a temporary
// directory that the next run doesn't reuse.
class TestIsolation : public testing::EmptyTestEventListener {
   public:
    TestIsolation() : home_path(Path(Path::DEFAULT_HOME).AbsolutePath()) {}

    void OnTestStart(const testing::TestInfo& test_info) override {
        (void)test_info;

        this->environment_variables = ::GetEnvironmentVariables();
        this->current_dir = QDir::currentPath();

        this->sandbox = std::make_unique<QTemporaryDir>(QDir::tempPath() + "/vkconfig_tests-XXXXXX");
        if (!this->sandbox->isValid()) {
            fprintf(stderr, "vkconfig_tests: [ERROR] Failed to create the test sandbox directory: %s\n",
                    this->sandbox->errorString().toStdString().c_str());
            std::abort();  // Running the test without a sandbox could modify the user system
        }

        const QByteArray sandbox_path = this->sandbox->path().toLocal8Bit();

#ifdef _WIN32
        qputenv("USERPROFILE", sandbox_path);
#else
        qputenv("HOME", sandbox_path);
        qunsetenv("XDG_CONFIG_HOME");
        qunsetenv("XDG_DATA_HOME");
        qunsetenv("XDG_CACHE_HOME");
#endif

        // The Vulkan home directory is initialized from the home directory when the process starts
        const std::string vulkan_home_path = QDir::homePath().toStdString() + "/VulkanSDK";
        ::SetHomePath(vulkan_home_path);
        ::SetDownloadPath(vulkan_home_path + "/Releases");

        QDir::setCurrent(this->sandbox->path());
    }

    void OnTestEnd(const testing::TestInfo& test_info) override {
        (void)test_info;

        // Release the Configurator while the sandbox is the home directory: the loader and layers settings files that its
        // destructor may remove are the sandbox ones
        Configurator::Release();

        QDir::setCurrent(this->current_dir);
        ::RestoreEnvironmentVariables(this->environment_variables);
        ::SetHomePath(this->home_path);
        ::SetDownloadPath(this->home_path + "/Releases");

        this->sandbox.reset();
    }

   private:
    const std::string home_path;
    EnvironmentVariables environment_variables;
    QString current_dir;
    std::unique_ptr<QTemporaryDir> sandbox;
};

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    testing::UnitTest::GetInstance()->listeners().Append(new TestIsolation);
    return RUN_ALL_TESTS();
}

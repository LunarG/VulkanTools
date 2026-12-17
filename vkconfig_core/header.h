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

#pragma once

#include "type_platform.h"
#include "type_status.h"
#include "type_view.h"
#include "json.h"
#include "path.h"

#include <string>

// Don't name this struct 'Header': Qt defines a global 'struct Header' in qhttpheaders.cpp. With a static Qt,
// the linker merges the two implicit move constructors (ODR violation) and Qt's network code crashes.
struct MetaHeader {
    MetaHeader() {}

    std::string label;
    std::string description;
    std::string detailed;
    Path url;
    StatusType status = STATUS_STABLE;
    std::string deprecated_by_key;
    SettingView view = SETTING_VIEW_STANDARD;
    int platform_flags = PLATFORM_DESKTOP_BIT;
    bool expanded = true;
};

void LoadMetaHeader(MetaHeader& header, const QJsonObject& json_object);

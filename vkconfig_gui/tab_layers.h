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

#include "tab.h"

#include "../vkconfig_core/layer_manager.h"

class TabLayers : public Tab {
    Q_OBJECT

   public:
    TabLayers(MainWindow& window, std::shared_ptr<Ui::MainWindow> ui);
    virtual ~TabLayers();

    virtual void UpdateUI(UpdateUIMode mode) override;
    virtual void CleanUI() override;
    virtual bool EventFilter(QObject* target, QEvent* event) override;

    void UpdateUI_LayersPaths(UpdateUIMode ui_update_mode);

   public Q_SLOTS:
    void on_paths_changed();
    void on_paths_toggled();
    void on_layers_append_pressed();
    void on_layers_browse_pressed();
    void on_layers_reload_pressed();

    void on_focus_search();
    void on_search_textEdited(const QString& text);
    void on_search_clear_pressed();

   private:
    void LoadLayersManifest(const QString& selected_path);
    void LoadLayers(const std::vector<InstalledLayerManifest>& manifests, const Path& folder);

    std::string layer_filter;
};

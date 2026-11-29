// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include <algorithm>
#include <utility>

#include "brave/browser/extensions/updater/features.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "extensions/browser/extension_registry.h"

#define CheckNow CheckNow_ChromiumImpl
#include <chrome/browser/extensions/updater/extension_updater.cc>
#undef CheckNow

namespace extensions {

void ExtensionUpdater::CheckNow(CheckParams params) {
  PrefService* prefs = profile_ ? profile_->GetPrefs() : nullptr;
  if (prefs) {
    if (params.ids.empty()) {
      // When ids is empty, Chromium checks all installed extensions.
      // If any extension is pinned, expand ids explicitly to non-pinned ones.
      const base::ListValue& pinned_list =
          prefs->GetList(features::kBravePinnedExtensionsList);
      if (!pinned_list.empty()) {
        if (ExtensionRegistry* registry = ExtensionRegistry::Get(profile_)) {
          const ExtensionSet installed =
              registry->GenerateInstalledExtensionsSet();
          for (const auto& ext : installed) {
            if (!features::IsExtensionPinned(prefs, ext->id())) {
              params.ids.push_back(ext->id());
            }
          }
          if (params.ids.empty()) {
            if (params.callback) {
              std::move(params.callback).Run();
            }
            return;
          }
        }
      }
    } else {
      std::erase_if(params.ids, [prefs](const std::string& id) {
        return features::IsExtensionPinned(prefs, id);
      });
      if (params.ids.empty()) {
        if (params.callback) {
          std::move(params.callback).Run();
        }
        return;
      }
    }
  }

  CheckNow_ChromiumImpl(std::move(params));
}

}  // namespace extensions

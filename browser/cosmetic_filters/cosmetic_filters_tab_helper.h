// Copyright (c) 2024 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_COSMETIC_FILTERS_COSMETIC_FILTERS_TAB_HELPER_H_
#define BRAVE_BROWSER_COSMETIC_FILTERS_COSMETIC_FILTERS_TAB_HELPER_H_

#include <list>
#include <memory>
#include <optional>
#include <string>

#include "base/containers/flat_map.h"
#include "base/memory/weak_ptr.h"
#include "brave/components/cosmetic_filters/common/cosmetic_filters.mojom.h"
#include "content/public/browser/render_frame_host_receiver_set.h"
#include "content/public/browser/web_contents_user_data.h"

namespace network {
class SimpleURLLoader;
}  // namespace network

namespace cosmetic_filters {

inline constexpr char kBraveShieldsScriptletStorage[] =
    "brave.shields.scriptlet_storage";
// A tab helper to communicate with instances of CosmeticFiltersJSHandler.
// Currently it's created on demand and used for Content Picker feature.
class CosmeticFiltersTabHelper
    : public content::WebContentsUserData<CosmeticFiltersTabHelper>,
      public mojom::CosmeticFiltersHandler {
 public:
  CosmeticFiltersTabHelper(const CosmeticFiltersTabHelper&) = delete;
  CosmeticFiltersTabHelper& operator=(const CosmeticFiltersTabHelper&) = delete;
  ~CosmeticFiltersTabHelper() override;

  static void LaunchContentPicker(content::WebContents* web_contents);

  static void BindCosmeticFiltersHandler(
      content::RenderFrameHost* rfh,
      mojo::PendingAssociatedReceiver<mojom::CosmeticFiltersHandler> receiver);

 private:
  void AddSiteCosmeticFilter(const std::string& filter) override;
  void ManageCustomFilters() override;
  void GetElementPickerThemeInfo(
      GetElementPickerThemeInfoCallback callback) override;
  void GetElementPickerLocalizedTexts(
      GetElementPickerLocalizedTextsCallback callback) override;
  void PerformScriptletRequest(
      const std::string& url,
      const std::string& method,
      const base::flat_map<std::string, std::string>& headers,
      const std::string& body,
      int32_t timeout_ms,
      PerformScriptletRequestCallback callback) override;
  void GetScriptletStorageValues(
      GetScriptletStorageValuesCallback callback) override;
  void SetScriptletStorageValue(const std::string& key,
                                const std::string& value) override;
  void DeleteScriptletStorageValue(const std::string& key) override;
  void OpenScriptletTab(const std::string& url, bool active) override;

  using LoaderList = std::list<std::unique_ptr<network::SimpleURLLoader>>;
  void OnScriptletRequestComplete(LoaderList::iterator loader_it,
                                  PerformScriptletRequestCallback callback,
                                  std::optional<std::string> response_body);

  friend class content::WebContentsUserData<CosmeticFiltersTabHelper>;

  explicit CosmeticFiltersTabHelper(content::WebContents* web_contents);

  content::RenderFrameHostReceiverSet<mojom::CosmeticFiltersHandler> receivers_;
  LoaderList active_scriptlet_loaders_;
  base::WeakPtrFactory<CosmeticFiltersTabHelper> weak_ptr_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};
}  // namespace cosmetic_filters
#endif  // BRAVE_BROWSER_COSMETIC_FILTERS_COSMETIC_FILTERS_TAB_HELPER_H_

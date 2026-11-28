/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_BRAVE_SHIELDS_CONTENT_BROWSER_SHIELDS_SYNC_BRIDGE_H_
#define BRAVE_COMPONENTS_BRAVE_SHIELDS_CONTENT_BROWSER_SHIELDS_SYNC_BRIDGE_H_

#include <string>
#include <string_view>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "components/prefs/pref_change_registrar.h"

class PrefRegistrySimple;
class PrefService;

namespace user_prefs {
class PrefRegistrySyncable;
}

namespace brave_shields {

// Sync bridge that synchronizes Brave Shields custom filters, filter list
// subscriptions, and per-site settings across devices over the Brave Sync
// profile sync channel, while keeping adblock state unified in local_state.
class ShieldsSyncBridge {
 public:
  ShieldsSyncBridge(PrefService* profile_prefs,
                    PrefService* local_state,
                    base::RepeatingClosure on_filters_updated = {});
  ~ShieldsSyncBridge();

  ShieldsSyncBridge(const ShieldsSyncBridge&) = delete;
  ShieldsSyncBridge& operator=(const ShieldsSyncBridge&) = delete;

  static void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);
  static void RegisterLocalStatePrefs(PrefRegistrySimple* registry);

  // Deterministically merges remote rules into local rules using an ordered union.
  static std::string MergeRules(std::string_view local_rules,
                                std::string_view remote_rules);

  // Last-Write-Wins merge for filter_subscriptions keyed by "url".
  static base::ListValue MergeSubscriptions(const base::ListValue& local_subs,
                                            const base::ListValue& remote_subs);

  // Last-Write-Wins merge for site_settings keyed by "host".
  static base::ListValue MergeSiteSettings(const base::ListValue& local_sites,
                                           const base::ListValue& remote_sites);

  // Updates or inserts a site setting entry and triggers sync.
  void SetSiteSetting(std::string_view host,
                      bool shields_enabled,
                      std::string_view fingerprinting_mode,
                      bool script_blocking);

  void OnRemotePayloadChanged();
  void OnLocalStateChanged();

 private:
  std::string GetOrCreateDeviceId();
  base::ListValue BuildSubscriptionsPayload() const;
  void ApplySubscriptionsToLocalState(const base::ListValue& merged_subs);

  const raw_ptr<PrefService> profile_prefs_;
  const raw_ptr<PrefService> local_state_;
  base::RepeatingClosure on_filters_updated_;

  PrefChangeRegistrar profile_pref_change_registrar_;
  PrefChangeRegistrar local_pref_change_registrar_;

  bool is_syncing_ = false;
  std::string cached_device_id_;

  base::WeakPtrFactory<ShieldsSyncBridge> weak_factory_{this};
};

}  // namespace brave_shields

#endif  // BRAVE_COMPONENTS_BRAVE_SHIELDS_CONTENT_BROWSER_SHIELDS_SYNC_BRIDGE_H_

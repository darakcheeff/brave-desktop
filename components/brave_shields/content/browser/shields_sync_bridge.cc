/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/brave_shields/content/browser/shields_sync_bridge.h"

#include <map>
#include <set>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "base/values.h"
#include "brave/components/brave_shields/core/common/pref_names.h"
#include "brave/components/query_filter/browser/utils.h"
#include "components/content_settings/core/common/content_settings.h"
#include "components/content_settings/core/common/content_settings_pattern.h"
#include "components/content_settings/core/common/content_settings_types.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "url/gurl.h"

namespace brave_shields {

namespace {

double NowMs() {
  return static_cast<double>(base::Time::Now().InMillisecondsSinceUnixEpoch());
}

double GetUpdatedAt(const base::DictValue& dict) {
  return dict.FindDouble("updated_at").value_or(0.0);
}

base::ListValue MergeListByKeyLWW(const base::ListValue& local_list,
                                  const base::ListValue& remote_list,
                                  std::string_view key_name) {
  std::map<std::string, base::DictValue> merged_by_key;
  std::vector<std::string> key_order;

  auto absorb = [&](const base::ListValue& list) {
    for (const auto& item : list) {
      const base::DictValue* dict = item.GetIfDict();
      if (!dict) {
        continue;
      }
      const std::string* key = dict->FindString(key_name);
      if (!key || key->empty()) {
        continue;
      }
      auto it = merged_by_key.find(*key);
      if (it == merged_by_key.end()) {
        key_order.push_back(*key);
        merged_by_key.emplace(*key, dict->Clone());
      } else if (GetUpdatedAt(*dict) > GetUpdatedAt(it->second)) {
        it->second = dict->Clone();
      }
    }
  };

  absorb(local_list);
  absorb(remote_list);

  base::ListValue result;
  for (const auto& key : key_order) {
    result.Append(std::move(merged_by_key.at(key)));
  }
  return result;
}

}  // namespace

ShieldsSyncBridge::ShieldsSyncBridge(
    PrefService* profile_prefs,
    PrefService* local_state,
    base::RepeatingClosure on_filters_updated,
    HostContentSettingsMap* host_content_settings_map)
    : profile_prefs_(profile_prefs),
      local_state_(local_state),
      on_filters_updated_(std::move(on_filters_updated)),
      host_content_settings_map_(host_content_settings_map) {
  if (!profile_prefs_ || !local_state_) {
    return;
  }

  if (host_content_settings_map_) {
    content_settings_observation_.Observe(host_content_settings_map_);
  }

  profile_pref_change_registrar_.Init(profile_prefs_);
  profile_pref_change_registrar_.Add(
      prefs::kShieldsSyncPayload,
      base::BindRepeating(&ShieldsSyncBridge::OnRemotePayloadChanged,
                          weak_factory_.GetWeakPtr()));
  profile_pref_change_registrar_.Add(
      prefs::kShieldsSyncEnabled,
      base::BindRepeating(&ShieldsSyncBridge::OnRemotePayloadChanged,
                          weak_factory_.GetWeakPtr()));

  local_pref_change_registrar_.Init(local_state_);
  if (local_state_->FindPreference(prefs::kAdBlockCustomFilters)) {
    local_pref_change_registrar_.Add(
        prefs::kAdBlockCustomFilters,
        base::BindRepeating(&ShieldsSyncBridge::OnLocalStateChanged,
                            weak_factory_.GetWeakPtr()));
  }
  if (local_state_->FindPreference(prefs::kAdBlockListSubscriptions)) {
    local_pref_change_registrar_.Add(
        prefs::kAdBlockListSubscriptions,
        base::BindRepeating(&ShieldsSyncBridge::OnLocalStateChanged,
                            weak_factory_.GetWeakPtr()));
  }
  if (local_state_->FindPreference(prefs::kShieldsCustomQueryParams)) {
    query_filter::SetCustomQueryFilterParams(
        local_state_->GetString(prefs::kShieldsCustomQueryParams));
    local_pref_change_registrar_.Add(
        prefs::kShieldsCustomQueryParams,
        base::BindRepeating(&ShieldsSyncBridge::OnLocalStateChanged,
                            weak_factory_.GetWeakPtr()));
  }
  if (local_state_->FindPreference(prefs::kShieldsSyncCustomScriptlets)) {
    local_pref_change_registrar_.Add(
        prefs::kShieldsSyncCustomScriptlets,
        base::BindRepeating(&ShieldsSyncBridge::OnLocalStateChanged,
                            weak_factory_.GetWeakPtr()));
  }
  if (profile_prefs_->FindPreference(prefs::kShieldsScriptletStorage)) {
    profile_pref_change_registrar_.Add(
        prefs::kShieldsScriptletStorage,
        base::BindRepeating(&ShieldsSyncBridge::OnLocalStateChanged,
                            weak_factory_.GetWeakPtr()));
  }

  // Perform initial reconciliation if sync is enabled.
  if (profile_prefs_->GetBoolean(prefs::kShieldsSyncEnabled)) {
    const std::string& remote_payload =
        profile_prefs_->GetString(prefs::kShieldsSyncPayload);
    if (!remote_payload.empty()) {
      OnRemotePayloadChanged();
    } else {
      OnLocalStateChanged();
    }
  }
}

ShieldsSyncBridge::~ShieldsSyncBridge() = default;

// static
void ShieldsSyncBridge::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterStringPref(
      prefs::kShieldsSyncPayload, std::string(),
      user_prefs::PrefRegistrySyncable::SYNCABLE_PREF);
  registry->RegisterBooleanPref(
      prefs::kShieldsSyncEnabled, true,
      user_prefs::PrefRegistrySyncable::SYNCABLE_PREF);
  registry->RegisterDictionaryPref(prefs::kShieldsSyncSubscriptionsMeta);
  registry->RegisterListPref(prefs::kShieldsSyncSiteSettings);
}

// static
void ShieldsSyncBridge::RegisterLocalStatePrefs(PrefRegistrySimple* registry) {
  registry->RegisterStringPref(prefs::kShieldsSyncDeviceId, std::string());
  registry->RegisterStringPref(prefs::kShieldsCustomQueryParams, std::string());
  registry->RegisterStringPref(prefs::kShieldsSyncCustomScriptlets,
                               std::string());
}

// static
std::string ShieldsSyncBridge::MergeRules(std::string_view local_rules,
                                          std::string_view remote_rules) {
  std::vector<std::string> local_lines = base::SplitString(
      local_rules, "\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  std::vector<std::string> remote_lines = base::SplitString(
      remote_rules, "\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);

  std::set<std::string> seen_rules;
  std::vector<std::string> merged_lines;

  auto process_line = [&](const std::string& line) {
    std::string trimmed =
        std::string(base::TrimWhitespaceASCII(line, base::TRIM_ALL));
    if (trimmed.empty()) {
      return;
    }
    if (seen_rules.insert(trimmed).second) {
      merged_lines.push_back(trimmed);
    }
  };

  for (const auto& line : local_lines) {
    process_line(line);
  }

  for (const auto& line : remote_lines) {
    process_line(line);
  }

  return base::JoinString(merged_lines, "\n");
}

// static
base::ListValue ShieldsSyncBridge::MergeSubscriptions(
    const base::ListValue& local_subs,
    const base::ListValue& remote_subs) {
  return MergeListByKeyLWW(local_subs, remote_subs, "url");
}

// static
base::ListValue ShieldsSyncBridge::MergeSiteSettings(
    const base::ListValue& local_sites,
    const base::ListValue& remote_sites) {
  return MergeListByKeyLWW(local_sites, remote_sites, "host");
}

std::string ShieldsSyncBridge::GetOrCreateDeviceId() {
  if (!cached_device_id_.empty()) {
    return cached_device_id_;
  }
  if (local_state_ && local_state_->FindPreference(prefs::kShieldsSyncDeviceId)) {
    std::string stored = local_state_->GetString(prefs::kShieldsSyncDeviceId);
    if (!stored.empty()) {
      cached_device_id_ = std::move(stored);
      return cached_device_id_;
    }
    cached_device_id_ = base::Uuid::GenerateRandomV4().AsLowercaseString();
    local_state_->SetString(prefs::kShieldsSyncDeviceId, cached_device_id_);
    return cached_device_id_;
  }
  cached_device_id_ = base::Uuid::GenerateRandomV4().AsLowercaseString();
  return cached_device_id_;
}

base::ListValue ShieldsSyncBridge::BuildSubscriptionsPayload() const {
  base::ListValue subs_list;
  if (!local_state_ ||
      !local_state_->FindPreference(prefs::kAdBlockListSubscriptions)) {
    return subs_list;
  }

  const base::DictValue& subs_dict =
      local_state_->GetDict(prefs::kAdBlockListSubscriptions);
  const base::DictValue* meta_dict =
      profile_prefs_->FindPreference(prefs::kShieldsSyncSubscriptionsMeta)
          ? &profile_prefs_->GetDict(prefs::kShieldsSyncSubscriptionsMeta)
          : nullptr;

  const double fallback_ts = NowMs();
  for (const auto [url, val] : subs_dict) {
    const base::DictValue* sub = val.GetIfDict();
    if (!sub) {
      continue;
    }
    base::DictValue entry;
    entry.Set("url", url);
    entry.Set("enabled", sub->FindBool("enabled").value_or(true));
    if (const std::string* title = sub->FindString("title")) {
      entry.Set("title", *title);
    }
    double updated_at = fallback_ts;
    if (meta_dict) {
      if (std::optional<double> stored_ts = meta_dict->FindDouble(url)) {
        updated_at = *stored_ts;
      }
    }
    entry.Set("updated_at", updated_at);
    subs_list.Append(std::move(entry));
  }
  return subs_list;
}

void ShieldsSyncBridge::ApplySubscriptionsToLocalState(
    const base::ListValue& merged_subs) {
  if (!local_state_ ||
      !local_state_->FindPreference(prefs::kAdBlockListSubscriptions)) {
    return;
  }

  ScopedDictPrefUpdate subs_update(local_state_,
                                   prefs::kAdBlockListSubscriptions);
  base::DictValue& local_subs = subs_update.Get();

  ScopedDictPrefUpdate meta_update(profile_prefs_,
                                   prefs::kShieldsSyncSubscriptionsMeta);
  base::DictValue& meta_dict = meta_update.Get();

  for (const auto& item : merged_subs) {
    const base::DictValue* entry = item.GetIfDict();
    if (!entry) {
      continue;
    }
    const std::string* url = entry->FindString("url");
    if (!url || url->empty()) {
      continue;
    }
    bool enabled = entry->FindBool("enabled").value_or(true);
    const std::string* title = entry->FindString("title");
    double updated_at = GetUpdatedAt(*entry);

    base::DictValue* existing = local_subs.FindDict(*url);
    if (existing) {
      existing->Set("enabled", enabled);
      if (title) {
        existing->Set("title", *title);
      }
    } else {
      base::DictValue created;
      created.Set("enabled", enabled);
      if (title) {
        created.Set("title", *title);
      }
      local_subs.Set(*url, std::move(created));
    }
    meta_dict.Set(*url, updated_at);
  }
}

void ShieldsSyncBridge::SetSiteSetting(std::string_view host,
                                       bool shields_enabled,
                                       std::string_view fingerprinting_mode,
                                       bool script_blocking) {
  if (!profile_prefs_ || host.empty()) {
    return;
  }
  base::DictValue entry;
  entry.Set("host", host);
  entry.Set("shields_enabled", shields_enabled);
  entry.Set("fingerprinting_mode", fingerprinting_mode);
  entry.Set("script_blocking", script_blocking);
  entry.Set("updated_at", NowMs());

  base::ListValue single;
  single.Append(std::move(entry));

  const base::ListValue& current =
      profile_prefs_->GetList(prefs::kShieldsSyncSiteSettings);
  base::ListValue merged = MergeSiteSettings(current, single);
  profile_prefs_->SetList(prefs::kShieldsSyncSiteSettings, std::move(merged));

  OnLocalStateChanged();
}

void ShieldsSyncBridge::OnLocalStateChanged() {
  if (is_syncing_ || !profile_prefs_ || !local_state_) {
    return;
  }

  if (!profile_prefs_->GetBoolean(prefs::kShieldsSyncEnabled)) {
    return;
  }

  const double now = NowMs();
  std::string current_rules =
      local_state_->FindPreference(prefs::kAdBlockCustomFilters)
          ? local_state_->GetString(prefs::kAdBlockCustomFilters)
          : std::string();

  base::DictValue root;
  root.Set("version", 1);
  root.Set("timestamp", now);
  root.Set("device_id", GetOrCreateDeviceId());

  base::DictValue custom_filters;
  custom_filters.Set("rules", current_rules);
  custom_filters.Set("updated_at", now);
  root.Set("custom_filters", std::move(custom_filters));

  root.Set("filter_subscriptions", BuildSubscriptionsPayload());

  if (profile_prefs_->FindPreference(prefs::kShieldsSyncSiteSettings)) {
    root.Set("site_settings",
             profile_prefs_->GetList(prefs::kShieldsSyncSiteSettings).Clone());
  } else {
    root.Set("site_settings", base::ListValue());
  }

  if (local_state_->FindPreference(prefs::kShieldsCustomQueryParams)) {
    const std::string qparams =
        local_state_->GetString(prefs::kShieldsCustomQueryParams);
    query_filter::SetCustomQueryFilterParams(qparams);
    root.Set("custom_query_params", qparams);
  }
  if (local_state_->FindPreference(prefs::kShieldsSyncCustomScriptlets)) {
    root.Set("custom_scriptlets",
             local_state_->GetString(prefs::kShieldsSyncCustomScriptlets));
  }
  if (profile_prefs_->FindPreference(prefs::kShieldsScriptletStorage)) {
    root.Set("scriptlet_storage",
             profile_prefs_->GetDict(prefs::kShieldsScriptletStorage).Clone());
  }

  std::string json_str;
  if (!base::JSONWriter::Write(root, &json_str)) {
    return;
  }

  is_syncing_ = true;
  profile_prefs_->SetString(prefs::kShieldsSyncPayload, json_str);
  is_syncing_ = false;
}

void ShieldsSyncBridge::OnRemotePayloadChanged() {
  if (is_syncing_ || !profile_prefs_ || !local_state_) {
    return;
  }

  if (!profile_prefs_->GetBoolean(prefs::kShieldsSyncEnabled)) {
    return;
  }

  const std::string& remote_payload =
      profile_prefs_->GetString(prefs::kShieldsSyncPayload);
  if (remote_payload.empty()) {
    return;
  }

  std::optional<base::DictValue> parsed =
      base::JSONReader::ReadDict(remote_payload, base::JSON_PARSE_RFC);
  if (!parsed) {
    return;
  }

  // Ignore echo from the same device.
  if (const std::string* remote_device = parsed->FindString("device_id")) {
    if (!remote_device->empty() && *remote_device == GetOrCreateDeviceId()) {
      return;
    }
  }

  is_syncing_ = true;
  bool filters_updated = false;

  if (const base::DictValue* custom_filters =
          parsed->FindDict("custom_filters")) {
    if (const std::string* remote_rules = custom_filters->FindString("rules")) {
      if (local_state_->FindPreference(prefs::kAdBlockCustomFilters)) {
        std::string local_rules =
            local_state_->GetString(prefs::kAdBlockCustomFilters);
        std::string merged = MergeRules(local_rules, *remote_rules);
        if (merged != local_rules) {
          local_state_->SetString(prefs::kAdBlockCustomFilters, merged);
          filters_updated = true;
        }
      }
    }
  }

  if (const base::ListValue* remote_subs =
          parsed->FindList("filter_subscriptions")) {
    base::ListValue local_subs = BuildSubscriptionsPayload();
    base::ListValue merged_subs = MergeSubscriptions(local_subs, *remote_subs);
    ApplySubscriptionsToLocalState(merged_subs);
    filters_updated = true;
  }

  if (const base::ListValue* remote_sites = parsed->FindList("site_settings")) {
    if (profile_prefs_->FindPreference(prefs::kShieldsSyncSiteSettings)) {
      const base::ListValue& local_sites =
          profile_prefs_->GetList(prefs::kShieldsSyncSiteSettings);
      base::ListValue merged_sites =
          MergeSiteSettings(local_sites, *remote_sites);
      ApplySiteSettingsToContentSettings(merged_sites);
      profile_prefs_->SetList(prefs::kShieldsSyncSiteSettings,
                              std::move(merged_sites));
    }
  }

  if (const std::string* remote_qparams =
          parsed->FindString("custom_query_params")) {
    if (local_state_->FindPreference(prefs::kShieldsCustomQueryParams)) {
      std::string local_q =
          local_state_->GetString(prefs::kShieldsCustomQueryParams);
      std::string merged_q = MergeRules(local_q, *remote_qparams);
      if (merged_q != local_q) {
        local_state_->SetString(prefs::kShieldsCustomQueryParams, merged_q);
      }
      query_filter::SetCustomQueryFilterParams(merged_q);
    }
  }

  if (const std::string* remote_scriptlets =
          parsed->FindString("custom_scriptlets")) {
    if (!remote_scriptlets->empty() &&
        local_state_->FindPreference(prefs::kShieldsSyncCustomScriptlets)) {
      local_state_->SetString(prefs::kShieldsSyncCustomScriptlets,
                              *remote_scriptlets);
    }
  }

  if (const base::DictValue* remote_gm = parsed->FindDict("scriptlet_storage")) {
    if (profile_prefs_->FindPreference(prefs::kShieldsScriptletStorage)) {
      ScopedDictPrefUpdate update(profile_prefs_,
                                  prefs::kShieldsScriptletStorage);
      for (const auto [k, v] : *remote_gm) {
        if (v.is_string() && !update->contains(k)) {
          update->Set(k, v.GetString());
        }
      }
    }
  }

  is_syncing_ = false;

  if (filters_updated && on_filters_updated_) {
    on_filters_updated_.Run();
  }
}

void ShieldsSyncBridge::OnContentSettingChanged(
    const ContentSettingsPattern& primary_pattern,
    const ContentSettingsPattern& secondary_pattern,
    ContentSettingsTypeSet content_type_set) {
  if (is_syncing_ || !host_content_settings_map_ || !profile_prefs_) {
    return;
  }
  if (!profile_prefs_->GetBoolean(prefs::kShieldsSyncEnabled)) {
    return;
  }
  if (!content_type_set.ContainsAllTypes() &&
      !content_type_set.Contains(ContentSettingsType::BRAVE_SHIELDS) &&
      !content_type_set.Contains(ContentSettingsType::BRAVE_FINGERPRINTING_V2) &&
      !content_type_set.Contains(ContentSettingsType::JAVASCRIPT)) {
    return;
  }
  if (!primary_pattern.IsValid()) {
    return;
  }
  const std::string host = primary_pattern.GetHost();
  if (host.empty()) {
    return;
  }
  const GURL url("https://" + host);
  if (!url.is_valid()) {
    return;
  }

  const bool shields_enabled =
      host_content_settings_map_->GetContentSetting(
          url, GURL(), ContentSettingsType::BRAVE_SHIELDS) !=
      CONTENT_SETTING_BLOCK;
  const ContentSetting fp = host_content_settings_map_->GetContentSetting(
      url, GURL(), ContentSettingsType::BRAVE_FINGERPRINTING_V2);
  std::string fp_mode = "standard";
  if (fp == CONTENT_SETTING_ALLOW) {
    fp_mode = "allow";
  } else if (fp == CONTENT_SETTING_BLOCK) {
    fp_mode = "strict";
  }
  const bool script_blocking =
      host_content_settings_map_->GetContentSetting(
          url, GURL(), ContentSettingsType::JAVASCRIPT) ==
      CONTENT_SETTING_BLOCK;

  SetSiteSetting(host, shields_enabled, fp_mode, script_blocking);
}

void ShieldsSyncBridge::ApplySiteSettingsToContentSettings(
    const base::ListValue& merged_sites) {
  if (!host_content_settings_map_) {
    return;
  }
  for (const auto& item : merged_sites) {
    const base::DictValue* dict = item.GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* host = dict->FindString("host");
    if (!host || host->empty()) {
      continue;
    }
    const GURL url("https://" + *host);
    if (!url.is_valid()) {
      continue;
    }
    const ContentSettingsPattern pattern =
        ContentSettingsPattern::FromURLNoWildcard(url);
    if (!pattern.IsValid()) {
      continue;
    }

    const bool shields_enabled =
        dict->FindBool("shields_enabled").value_or(true);
    host_content_settings_map_->SetContentSettingCustomScope(
        pattern, ContentSettingsPattern::Wildcard(),
        ContentSettingsType::BRAVE_SHIELDS,
        shields_enabled ? CONTENT_SETTING_ALLOW : CONTENT_SETTING_BLOCK);

    const std::string* fp = dict->FindString("fingerprinting_mode");
    ContentSetting fp_setting = CONTENT_SETTING_DEFAULT;
    if (fp && *fp == "allow") {
      fp_setting = CONTENT_SETTING_ALLOW;
    } else if (fp && *fp == "strict") {
      fp_setting = CONTENT_SETTING_BLOCK;
    }
    host_content_settings_map_->SetContentSettingCustomScope(
        pattern, ContentSettingsPattern::Wildcard(),
        ContentSettingsType::BRAVE_FINGERPRINTING_V2, fp_setting);

    const bool script_blocking =
        dict->FindBool("script_blocking").value_or(false);
    host_content_settings_map_->SetContentSettingCustomScope(
        pattern, ContentSettingsPattern::Wildcard(),
        ContentSettingsType::JAVASCRIPT,
        script_blocking ? CONTENT_SETTING_BLOCK : CONTENT_SETTING_DEFAULT);
  }
}

}  // namespace brave_shields

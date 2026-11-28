/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/brave_shields/content/browser/shields_sync_bridge.h"

#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/values.h"
#include "brave/components/brave_shields/core/common/pref_names.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/testing_pref_service.h"
#include "components/sync_preferences/testing_pref_service_syncable.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace brave_shields {

class ShieldsSyncBridgeTest : public testing::Test {
 public:
  void SetUp() override {
    ShieldsSyncBridge::RegisterProfilePrefs(profile_prefs_.registry());
    ShieldsSyncBridge::RegisterLocalStatePrefs(local_state_.registry());
    local_state_.registry()->RegisterStringPref(prefs::kAdBlockCustomFilters,
                                                std::string());
    local_state_.registry()->RegisterDictionaryPref(
        prefs::kAdBlockListSubscriptions);
  }

 protected:
  sync_preferences::TestingPrefServiceSyncable profile_prefs_;
  TestingPrefServiceSimple local_state_;
};

TEST_F(ShieldsSyncBridgeTest, MergeRulesDeterministicUnion) {
  std::string merged = ShieldsSyncBridge::MergeRules(
      "||a.com^\n! comment\n  ||b.com^  \n",
      "||b.com^\n||c.com^\n! comment\n\n");
  EXPECT_EQ(merged, "||a.com^\n! comment\n||b.com^\n||c.com^");
}

TEST_F(ShieldsSyncBridgeTest, MergeSubscriptionsLastWriteWins) {
  base::ListValue local;
  {
    base::DictValue d;
    d.Set("url", "https://example.com/list1.txt");
    d.Set("enabled", true);
    d.Set("title", "List 1");
    d.Set("updated_at", 100.0);
    local.Append(std::move(d));
  }
  base::ListValue remote;
  {
    base::DictValue d;
    d.Set("url", "https://example.com/list1.txt");
    d.Set("enabled", false);
    d.Set("title", "List 1");
    d.Set("updated_at", 200.0);
    remote.Append(std::move(d));
  }
  {
    base::DictValue d;
    d.Set("url", "https://example.com/list2.txt");
    d.Set("enabled", true);
    d.Set("title", "List 2");
    d.Set("updated_at", 150.0);
    remote.Append(std::move(d));
  }

  base::ListValue merged = ShieldsSyncBridge::MergeSubscriptions(local, remote);
  ASSERT_EQ(merged.size(), 2u);
  EXPECT_EQ(merged[0].GetDict().FindBool("enabled"), std::optional<bool>(false));
  EXPECT_EQ(*merged[1].GetDict().FindString("url"),
            "https://example.com/list2.txt");
}

TEST_F(ShieldsSyncBridgeTest, MergeSiteSettingsLastWriteWins) {
  base::ListValue local;
  {
    base::DictValue d;
    d.Set("host", "example.com");
    d.Set("shields_enabled", true);
    d.Set("updated_at", 300.0);
    local.Append(std::move(d));
  }
  base::ListValue remote;
  {
    base::DictValue d;
    d.Set("host", "example.com");
    d.Set("shields_enabled", false);
    d.Set("updated_at", 200.0);
    remote.Append(std::move(d));
  }

  base::ListValue merged = ShieldsSyncBridge::MergeSiteSettings(local, remote);
  ASSERT_EQ(merged.size(), 1u);
  EXPECT_EQ(merged[0].GetDict().FindBool("shields_enabled"),
            std::optional<bool>(true));
}

TEST_F(ShieldsSyncBridgeTest, SyncsLocalToRemoteAndRemoteToLocal) {
  int callback_count = 0;
  ShieldsSyncBridge bridge(
      &profile_prefs_, &local_state_,
      base::BindRepeating([](int* count) { (*count)++; }, &callback_count));

  local_state_.SetString(prefs::kAdBlockCustomFilters, "||local.example^");
  const std::string& payload = profile_prefs_.GetString(prefs::kShieldsSyncPayload);
  ASSERT_FALSE(payload.empty());

  auto parsed = base::JSONReader::ReadDict(payload, base::JSON_PARSE_RFC);
  ASSERT_TRUE(parsed.has_value());
  EXPECT_EQ(parsed->FindInt("version"), std::optional<int>(1));
  ASSERT_TRUE(parsed->FindString("device_id"));

  // Simulate remote payload from a different device_id.
  base::DictValue remote_root;
  remote_root.Set("version", 1);
  remote_root.Set("timestamp", 1730000000000.0);
  remote_root.Set("device_id", "remote-device-uuid");
  base::DictValue cf;
  cf.Set("rules", "||remote.example^");
  cf.Set("updated_at", 1730000000000.0);
  remote_root.Set("custom_filters", std::move(cf));

  base::ListValue subs;
  base::DictValue sub;
  sub.Set("url", "https://easylist-downloads.adblockplus.org/ruadlist.txt");
  sub.Set("enabled", true);
  sub.Set("title", "RU AdList");
  sub.Set("updated_at", 1730000000000.0);
  subs.Append(std::move(sub));
  remote_root.Set("filter_subscriptions", std::move(subs));

  std::string remote_json;
  ASSERT_TRUE(base::JSONWriter::Write(remote_root, &remote_json));
  profile_prefs_.SetString(prefs::kShieldsSyncPayload, remote_json);

  EXPECT_EQ(local_state_.GetString(prefs::kAdBlockCustomFilters),
            "||local.example^\n||remote.example^");
  EXPECT_TRUE(local_state_.GetDict(prefs::kAdBlockListSubscriptions)
                  .FindDict("https://easylist-downloads.adblockplus.org/ruadlist.txt"));
  EXPECT_EQ(callback_count, 1);
}

TEST_F(ShieldsSyncBridgeTest, IgnoresInvalidJsonAndDisabledSync) {
  ShieldsSyncBridge bridge(&profile_prefs_, &local_state_);
  profile_prefs_.SetString(prefs::kShieldsSyncPayload, "{invalid_json");
  EXPECT_TRUE(local_state_.GetString(prefs::kAdBlockCustomFilters).empty());

  profile_prefs_.SetBoolean(prefs::kShieldsSyncEnabled, false);
  local_state_.SetString(prefs::kAdBlockCustomFilters, "||ignored.example^");
  EXPECT_EQ(profile_prefs_.GetString(prefs::kShieldsSyncPayload), "{invalid_json");
}

}  // namespace brave_shields

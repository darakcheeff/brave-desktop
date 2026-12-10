/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/brave_shields/content/browser/shields_block_logger.h"

#include "base/no_destructor.h"
#include "base/time/time.h"

namespace brave_shields {

// static
ShieldsBlockLogger* ShieldsBlockLogger::GetInstance() {
  static base::NoDestructor<ShieldsBlockLogger> instance;
  return instance.get();
}

ShieldsBlockLogger::ShieldsBlockLogger() = default;
ShieldsBlockLogger::~ShieldsBlockLogger() = default;

void ShieldsBlockLogger::AddEntry(const std::string& tab_origin,
                                  const std::string& blocked_url,
                                  const std::string& resource_type,
                                  const std::string& filter) {
  ShieldsBlockLogEntry entry;
  entry.timestamp_ms =
      static_cast<double>(base::Time::Now().InMillisecondsSinceUnixEpoch());
  entry.tab_origin = tab_origin;
  entry.blocked_url = blocked_url;
  entry.resource_type = resource_type;
  entry.filter = filter;

  base::AutoLock auto_lock(lock_);
  entries_.push_front(std::move(entry));
  while (entries_.size() > kMaxEntries) {
    entries_.pop_back();
  }
}

base::ListValue ShieldsBlockLogger::GetEntriesAsList() {
  base::AutoLock auto_lock(lock_);
  base::ListValue list;
  for (const auto& e : entries_) {
    base::DictValue d;
    d.Set("timestamp", e.timestamp_ms);
    d.Set("tabOrigin", e.tab_origin);
    d.Set("blockedUrl", e.blocked_url);
    d.Set("resourceType", e.resource_type);
    d.Set("filter", e.filter);
    list.Append(std::move(d));
  }
  return list;
}

void ShieldsBlockLogger::Clear() {
  base::AutoLock auto_lock(lock_);
  entries_.clear();
}

}  // namespace brave_shields

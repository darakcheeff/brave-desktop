/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_BRAVE_SHIELDS_CONTENT_BROWSER_SHIELDS_BLOCK_LOGGER_H_
#define BRAVE_COMPONENTS_BRAVE_SHIELDS_CONTENT_BROWSER_SHIELDS_BLOCK_LOGGER_H_

#include <deque>
#include <string>

#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "base/values.h"

namespace brave_shields {

struct ShieldsBlockLogEntry {
  double timestamp_ms = 0.0;
  std::string tab_origin;
  std::string blocked_url;
  std::string resource_type;
  std::string filter;
};

class ShieldsBlockLogger {
 public:
  static ShieldsBlockLogger* GetInstance();

  void AddEntry(const std::string& tab_origin,
                const std::string& blocked_url,
                const std::string& resource_type,
                const std::string& filter);

  base::ListValue GetEntriesAsList();
  void Clear();

 private:
  friend class base::NoDestructor<ShieldsBlockLogger>;

  ShieldsBlockLogger();
  ~ShieldsBlockLogger();

  static constexpr size_t kMaxEntries = 200;

  base::Lock lock_;
  std::deque<ShieldsBlockLogEntry> entries_;
};

}  // namespace brave_shields

#endif  // BRAVE_COMPONENTS_BRAVE_SHIELDS_CONTENT_BROWSER_SHIELDS_BLOCK_LOGGER_H_

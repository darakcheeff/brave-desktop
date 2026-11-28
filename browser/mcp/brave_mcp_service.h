/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_MCP_BRAVE_MCP_SERVICE_H_
#define BRAVE_BROWSER_MCP_BRAVE_MCP_SERVICE_H_

#include <memory>

#include "base/memory/raw_ptr.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/prefs/pref_change_registrar.h"

class Profile;

namespace brave_mcp {

class BraveMcpServer;
class BraveMcpToolHandler;

// Profile-keyed service managing the lifecycle of BraveMcpServer based on
// brave.ai_automation.mcp_enabled, mcp_port, and mcp_token preferences.
class BraveMcpService : public KeyedService {
 public:
  explicit BraveMcpService(Profile* profile);
  ~BraveMcpService() override;

  BraveMcpService(const BraveMcpService&) = delete;
  BraveMcpService& operator=(const BraveMcpService&) = delete;

  void Shutdown() override;

 private:
  void ReconcileServerState();

  raw_ptr<Profile> profile_;
  PrefChangeRegistrar pref_change_registrar_;
  std::unique_ptr<BraveMcpToolHandler> tool_handler_;
  std::unique_ptr<BraveMcpServer> server_;
};

}  // namespace brave_mcp

#endif  // BRAVE_BROWSER_MCP_BRAVE_MCP_SERVICE_H_

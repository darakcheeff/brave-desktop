/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/mcp/brave_mcp_service.h"

#include <algorithm>
#include <string>

#include "base/functional/bind.h"
#include "base/uuid.h"
#include "brave/browser/mcp/brave_mcp_server.h"
#include "brave/browser/mcp/brave_mcp_tool_handler.h"
#include "brave/browser/mcp/pref_names.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"

namespace brave_mcp {

BraveMcpService::BraveMcpService(Profile* profile) : profile_(profile) {
  if (!profile_ || !profile_->GetPrefs()) {
    return;
  }
  PrefService* prefs = profile_->GetPrefs();
  if (prefs->GetString(prefs::kMcpToken).empty()) {
    prefs->SetString(prefs::kMcpToken,
                     base::Uuid::GenerateRandomV4().AsLowercaseString());
  }

  pref_change_registrar_.Init(prefs);
  auto cb = base::BindRepeating(&BraveMcpService::ReconcileServerState,
                                base::Unretained(this));
  pref_change_registrar_.Add(prefs::kMcpEnabled, cb);
  pref_change_registrar_.Add(prefs::kMcpPort, cb);
  pref_change_registrar_.Add(prefs::kMcpToken, cb);

  ReconcileServerState();
}

BraveMcpService::~BraveMcpService() = default;

void BraveMcpService::Shutdown() {
  pref_change_registrar_.RemoveAll();
  server_.reset();
  tool_handler_.reset();
}

void BraveMcpService::ReconcileServerState() {
  if (!profile_ || !profile_->GetPrefs()) {
    return;
  }
  PrefService* prefs = profile_->GetPrefs();
  const bool enabled = prefs->GetBoolean(prefs::kMcpEnabled);

  server_.reset();
  if (!enabled) {
    tool_handler_.reset();
    return;
  }

  std::string token = prefs->GetString(prefs::kMcpToken);
  if (token.empty()) {
    token = base::Uuid::GenerateRandomV4().AsLowercaseString();
    prefs->SetString(prefs::kMcpToken, token);
  }

  int port = std::clamp(prefs->GetInteger(prefs::kMcpPort), 1024, 65535);
  tool_handler_ = std::make_unique<BraveMcpToolHandler>(profile_);
  server_ = std::make_unique<BraveMcpServer>(
      static_cast<uint16_t>(port), std::move(token),
      base::BindRepeating(&BraveMcpToolHandler::ExecuteTool,
                          base::Unretained(tool_handler_.get())),
      base::BindRepeating(&BraveMcpToolHandler::GetStatus,
                          base::Unretained(tool_handler_.get())));
  server_->Start();
}

}  // namespace brave_mcp

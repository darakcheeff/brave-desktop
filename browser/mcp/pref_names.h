/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_MCP_PREF_NAMES_H_
#define BRAVE_BROWSER_MCP_PREF_NAMES_H_

namespace brave_mcp::prefs {

inline constexpr char kMcpEnabled[] = "brave.ai_automation.mcp_enabled";
inline constexpr char kMcpPort[] = "brave.ai_automation.mcp_port";
inline constexpr char kMcpToken[] = "brave.ai_automation.mcp_token";
inline constexpr char kStealthCdpEnabled[] =
    "brave.ai_automation.stealth_cdp_enabled";
inline constexpr char kDevToolsIgnorePageDebugger[] =
    "brave.devtools.ignore_page_debugger";

}  // namespace brave_mcp::prefs

#endif  // BRAVE_BROWSER_MCP_PREF_NAMES_H_

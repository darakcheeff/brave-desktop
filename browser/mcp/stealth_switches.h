/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_MCP_STEALTH_SWITCHES_H_
#define BRAVE_BROWSER_MCP_STEALTH_SWITCHES_H_

namespace brave_mcp::switches {

inline constexpr char kBraveStealthCdp[] = "brave-stealth-cdp";
inline constexpr char kBraveDisableStealthCdp[] = "disable-brave-stealth-cdp";
inline constexpr char kBraveDevToolsAllowPageDebugger[] =
    "brave-devtools-allow-page-debugger";

}  // namespace brave_mcp::switches

#endif  // BRAVE_BROWSER_MCP_STEALTH_SWITCHES_H_

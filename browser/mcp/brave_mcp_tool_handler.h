/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_MCP_BRAVE_MCP_TOOL_HANDLER_H_
#define BRAVE_BROWSER_MCP_BRAVE_MCP_TOOL_HANDLER_H_

#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "brave/browser/mcp/brave_mcp_server.h"

class BrowserWindowInterface;
class Profile;

namespace content {
class WebContents;
}

namespace brave_mcp {

// Executes the 7 MCP browser tools on the UI thread against active Profile
// browsers and WebContents using V8 IsolatedWorld and native input events.
class BraveMcpToolHandler {
 public:
  explicit BraveMcpToolHandler(Profile* profile);
  ~BraveMcpToolHandler();

  BraveMcpToolHandler(const BraveMcpToolHandler&) = delete;
  BraveMcpToolHandler& operator=(const BraveMcpToolHandler&) = delete;

  void ExecuteTool(const std::string& tool_name,
                   base::DictValue arguments,
                   BraveMcpServer::ToolResultCallback callback);

  base::DictValue GetStatus() const;

 private:
  BrowserWindowInterface* FindTargetBrowser() const;
  content::WebContents* GetActiveWebContents() const;

  void HandleNavigate(base::DictValue args,
                      BraveMcpServer::ToolResultCallback callback);
  void HandleGetDom(base::DictValue args,
                    BraveMcpServer::ToolResultCallback callback);
  void HandleClick(base::DictValue args,
                   BraveMcpServer::ToolResultCallback callback);
  void HandleType(base::DictValue args,
                  BraveMcpServer::ToolResultCallback callback);
  void HandleScreenshot(base::DictValue args,
                        BraveMcpServer::ToolResultCallback callback);
  void HandleTabManagement(base::DictValue args,
                           BraveMcpServer::ToolResultCallback callback);
  void HandleEvaluateScript(base::DictValue args,
                            BraveMcpServer::ToolResultCallback callback);

  void DispatchMouseClick(content::WebContents* web_contents,
                          float x,
                          float y,
                          BraveMcpServer::ToolResultCallback callback);
  void TypeNextChar(base::WeakPtr<content::WebContents> web_contents,
                    std::string text,
                    size_t index,
                    int delay_ms,
                    BraveMcpServer::ToolResultCallback callback);

  raw_ptr<Profile> profile_;
  base::WeakPtrFactory<BraveMcpToolHandler> weak_factory_{this};
};

}  // namespace brave_mcp

#endif  // BRAVE_BROWSER_MCP_BRAVE_MCP_TOOL_HANDLER_H_

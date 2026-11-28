/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_MCP_BRAVE_MCP_SERVER_H_
#define BRAVE_BROWSER_MCP_BRAVE_MCP_SERVER_H_

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/threading/thread.h"
#include "base/values.h"
#include "net/server/http_server.h"

namespace base {
class SingleThreadTaskRunner;
}

namespace brave_mcp {

// Native in-browser Model Context Protocol (MCP) HTTP/JSON-RPC 2.0 server.
// Binds strictly to 127.0.0.1 and validates Host + Bearer token on requests.
class BraveMcpServer {
 public:
  using ToolResultCallback =
      base::OnceCallback<void(bool success, base::Value result_or_error)>;
  using ToolCallHandler = base::RepeatingCallback<void(
      const std::string& tool_name,
      base::DictValue arguments,
      ToolResultCallback callback)>;
  using StatusProvider = base::RepeatingCallback<base::DictValue()>;

  BraveMcpServer(uint16_t port,
                 std::string auth_token,
                 ToolCallHandler tool_handler,
                 StatusProvider status_provider = {});
  ~BraveMcpServer();

  BraveMcpServer(const BraveMcpServer&) = delete;
  BraveMcpServer& operator=(const BraveMcpServer&) = delete;

  // Starts listening on 127.0.0.1:|port_| (or ephemeral if |port_| == 0).
  // Blocks briefly until the IO thread finishes binding so |bound_port()| is
  // immediately available.
  bool Start();
  void Stop();

  bool is_running() const { return bound_port_ != 0; }
  uint16_t bound_port() const { return bound_port_; }
  const std::string& auth_token() const { return auth_token_; }

  // Returns the 7 MCP tool definitions synchronized with the Android spec.
  static base::ListValue GetToolDefinitions();

 private:
  class HttpDelegate;

  void StartOnIoThread(uint16_t requested_port,
                       bool* out_ok,
                       uint16_t* out_port,
                       base::WaitableEvent* done);
  void StopOnIoThread(base::WaitableEvent* done);

  void HandleHttpRequest(int connection_id,
                         const net::HttpServerRequestInfo& info);
  void SendJsonResponse(int connection_id,
                        int status_code,
                        const base::Value& body);
  void SendJsonRpcResult(int connection_id,
                         const base::Value* id,
                         base::Value result);
  void SendJsonRpcError(int connection_id,
                        const base::Value* id,
                        int code,
                        std::string_view message);
  bool IsValidHostHeader(const net::HttpServerRequestInfo& info) const;
  bool IsAuthorized(const net::HttpServerRequestInfo& info) const;

  const uint16_t requested_port_;
  uint16_t bound_port_ = 0;
  const std::string auth_token_;
  ToolCallHandler tool_handler_;
  StatusProvider status_provider_;
  scoped_refptr<base::SingleThreadTaskRunner> caller_task_runner_;

  std::unique_ptr<base::Thread> io_thread_;
  std::unique_ptr<HttpDelegate> delegate_;
  std::unique_ptr<net::HttpServer> http_server_;

  base::WeakPtrFactory<BraveMcpServer> weak_factory_{this};
};

}  // namespace brave_mcp

#endif  // BRAVE_BROWSER_MCP_BRAVE_MCP_SERVER_H_

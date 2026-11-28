/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/mcp/brave_mcp_server.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/synchronization/waitable_event.h"
#include "base/task/single_thread_task_runner.h"
#include "net/base/ip_address.h"
#include "net/base/ip_endpoint.h"
#include "net/base/net_errors.h"
#include "net/http/http_status_code.h"
#include "net/log/net_log_source.h"
#include "net/server/http_server_request_info.h"
#include "net/server/http_server_response_info.h"
#include "net/socket/tcp_server_socket.h"
#include "net/traffic_annotation/network_traffic_annotation.h"

namespace brave_mcp {

namespace {

constexpr char kMcpProtocolVersion[] = "2024-11-05";

constexpr net::NetworkTrafficAnnotationTag kMcpTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("brave_mcp_server", R"(
      semantics {
        sender: "Brave Native MCP Server"
        description:
          "Local loopback HTTP/JSON-RPC server allowing user-authorized AI "
          "agents on 127.0.0.1 to inspect and control browser tabs."
        trigger: "User enables Native MCP Server in brave://settings/aiAutomation."
        data: "Localhost JSON-RPC requests and responses."
        destination: LOCAL
      }
      policy {
        cookies_allowed: NO
        setting: "Controlled by brave.ai_automation.mcp_enabled."
      })");

base::DictValue MakeTool(std::string_view name,
                         std::string_view description,
                         base::DictValue properties,
                         base::ListValue required = {}) {
  base::DictValue schema;
  schema.Set("type", "object");
  schema.Set("properties", std::move(properties));
  if (!required.empty()) {
    schema.Set("required", std::move(required));
  }

  base::DictValue tool;
  tool.Set("name", name);
  tool.Set("description", description);
  tool.Set("inputSchema", std::move(schema));
  return tool;
}

base::DictValue MakeProp(std::string_view type,
                         std::optional<base::Value> default_val = std::nullopt,
                         base::ListValue enum_vals = {}) {
  base::DictValue prop;
  prop.Set("type", type);
  if (default_val.has_value()) {
    prop.Set("default", std::move(*default_val));
  }
  if (!enum_vals.empty()) {
    prop.Set("enum", std::move(enum_vals));
  }
  return prop;
}

}  // namespace

class BraveMcpServer::HttpDelegate : public net::HttpServer::Delegate {
 public:
  HttpDelegate(scoped_refptr<base::SingleThreadTaskRunner> caller_runner,
               base::WeakPtr<BraveMcpServer> server)
      : caller_runner_(std::move(caller_runner)), server_(std::move(server)) {}
  ~HttpDelegate() override = default;

  void OnConnect(int connection_id) override {}

  void OnHttpRequest(int connection_id,
                     const net::HttpServerRequestInfo& info) override {
    caller_runner_->PostTask(
        FROM_HERE, base::BindOnce(&BraveMcpServer::HandleHttpRequest, server_,
                                  connection_id, info));
  }

  void OnWebSocketRequest(int connection_id,
                          const net::HttpServerRequestInfo& info) override {}
  void OnWebSocketMessage(int connection_id, std::string data) override {}
  void OnClose(int connection_id) override {}

 private:
  scoped_refptr<base::SingleThreadTaskRunner> caller_runner_;
  base::WeakPtr<BraveMcpServer> server_;
};

BraveMcpServer::BraveMcpServer(uint16_t port,
                               std::string auth_token,
                               ToolCallHandler tool_handler,
                               StatusProvider status_provider)
    : requested_port_(port),
      auth_token_(std::move(auth_token)),
      tool_handler_(std::move(tool_handler)),
      status_provider_(std::move(status_provider)),
      caller_task_runner_(base::SingleThreadTaskRunner::GetCurrentDefault()) {}

BraveMcpServer::~BraveMcpServer() {
  Stop();
}

// static
base::ListValue BraveMcpServer::GetToolDefinitions() {
  base::ListValue tools;

  // 1. browser_navigate
  {
    base::DictValue props;
    props.Set("url", MakeProp("string"));
    props.Set("new_tab", MakeProp("boolean", base::Value(false)));
    base::ListValue req;
    req.Append("url");
    tools.Append(MakeTool("browser_navigate",
                          "Navigate to a URL in the active or a new tab",
                          std::move(props), std::move(req)));
  }

  // 2. browser_get_dom
  {
    base::DictValue props;
    base::ListValue modes;
    modes.Append("markdown");
    modes.Append("text");
    modes.Append("dom");
    props.Set("mode", MakeProp("string", base::Value("markdown"),
                               std::move(modes)));
    props.Set("selector", MakeProp("string"));
    tools.Append(MakeTool("browser_get_dom",
                          "Extract page content as markdown, text, or DOM",
                          std::move(props)));
  }

  // 3. browser_click
  {
    base::DictValue props;
    props.Set("selector", MakeProp("string"));
    props.Set("x", MakeProp("number"));
    props.Set("y", MakeProp("number"));
    tools.Append(MakeTool("browser_click",
                          "Click an element by CSS selector or coordinates",
                          std::move(props)));
  }

  // 4. browser_type
  {
    base::DictValue props;
    props.Set("selector", MakeProp("string"));
    props.Set("text", MakeProp("string"));
    props.Set("delay_ms", MakeProp("number", base::Value(50)));
    base::ListValue req;
    req.Append("text");
    tools.Append(MakeTool("browser_type",
                          "Type text using synthetic native keyboard events",
                          std::move(props), std::move(req)));
  }

  // 5. browser_screenshot
  {
    base::DictValue props;
    props.Set("quality", MakeProp("number", base::Value(80)));
    props.Set("full_page", MakeProp("boolean", base::Value(false)));
    tools.Append(MakeTool("browser_screenshot",
                          "Capture active page screenshot as Base64 JPEG",
                          std::move(props)));
  }

  // 6. browser_tab_management
  {
    base::DictValue props;
    base::ListValue actions;
    actions.Append("list");
    actions.Append("switch");
    actions.Append("close");
    actions.Append("new");
    props.Set("action",
              MakeProp("string", std::nullopt, std::move(actions)));
    props.Set("tab_id", MakeProp("number"));
    props.Set("url", MakeProp("string"));
    base::ListValue req;
    req.Append("action");
    tools.Append(MakeTool("browser_tab_management",
                          "Manage open browser tabs", std::move(props),
                          std::move(req)));
  }

  // 7. browser_evaluate_script
  {
    base::DictValue props;
    props.Set("script", MakeProp("string"));
    base::ListValue req;
    req.Append("script");
    tools.Append(MakeTool("browser_evaluate_script",
                          "Execute JavaScript in IsolatedWorld",
                          std::move(props), std::move(req)));
  }

  return tools;
}

bool BraveMcpServer::Start() {
  if (is_running()) {
    return true;
  }

  io_thread_ = std::make_unique<base::Thread>("BraveMcpServerIO");
  base::Thread::Options options(base::MessagePumpType::IO, 0);
  if (!io_thread_->StartWithOptions(std::move(options))) {
    io_thread_.reset();
    return false;
  }

  bool ok = false;
  uint16_t port = 0;
  base::WaitableEvent done;
  io_thread_->task_runner()->PostTask(
      FROM_HERE, base::BindOnce(&BraveMcpServer::StartOnIoThread,
                                base::Unretained(this), requested_port_, &ok,
                                &port, &done));
  done.Wait();

  if (!ok) {
    Stop();
    return false;
  }
  bound_port_ = port;
  return true;
}

void BraveMcpServer::Stop() {
  if (!io_thread_) {
    bound_port_ = 0;
    return;
  }
  base::WaitableEvent done;
  io_thread_->task_runner()->PostTask(
      FROM_HERE, base::BindOnce(&BraveMcpServer::StopOnIoThread,
                                base::Unretained(this), &done));
  done.Wait();
  io_thread_->Stop();
  io_thread_.reset();
  bound_port_ = 0;
}

void BraveMcpServer::StartOnIoThread(uint16_t requested_port,
                                     bool* out_ok,
                                     uint16_t* out_port,
                                     base::WaitableEvent* done) {
  auto socket =
      std::make_unique<net::TCPServerSocket>(nullptr, net::NetLogSource());
  int rv = socket->Listen(
      net::IPEndPoint(net::IPAddress::IPv4Localhost(), requested_port), 16,
      /*ipv6_only=*/std::nullopt);
  if (rv != net::OK) {
    *out_ok = false;
    done->Signal();
    return;
  }

  net::IPEndPoint local_addr;
  if (socket->GetLocalAddress(&local_addr) != net::OK) {
    *out_ok = false;
    done->Signal();
    return;
  }

  delegate_ = std::make_unique<HttpDelegate>(caller_task_runner_,
                                             weak_factory_.GetWeakPtr());
  http_server_ =
      std::make_unique<net::HttpServer>(std::move(socket), delegate_.get());
  *out_port = local_addr.port();
  *out_ok = true;
  done->Signal();
}

void BraveMcpServer::StopOnIoThread(base::WaitableEvent* done) {
  http_server_.reset();
  delegate_.reset();
  done->Signal();
}

bool BraveMcpServer::IsValidHostHeader(
    const net::HttpServerRequestInfo& info) const {
  std::string host = info.GetHeaderValue("host");
  if (host.empty()) {
    return true;
  }
  std::string lower = base::ToLowerASCII(host);
  const std::string port_str = base::NumberToString(bound_port_);
  return lower == base::StrCat({"127.0.0.1:", port_str}) ||
         lower == base::StrCat({"localhost:", port_str}) ||
         lower == "127.0.0.1" || lower == "localhost";
}

bool BraveMcpServer::IsAuthorized(
    const net::HttpServerRequestInfo& info) const {
  if (auth_token_.empty()) {
    return false;
  }
  std::string auth = info.GetHeaderValue("authorization");
  const std::string expected = base::StrCat({"Bearer ", auth_token_});
  return auth == expected;
}

void BraveMcpServer::HandleHttpRequest(
    int connection_id,
    const net::HttpServerRequestInfo& info) {
  if (!IsValidHostHeader(info)) {
    base::DictValue err;
    err.Set("error", "Invalid Host header");
    SendJsonResponse(connection_id, net::HTTP_FORBIDDEN,
                     base::Value(std::move(err)));
    return;
  }

  if (info.method == "GET" && info.path == "/health") {
    base::DictValue ok;
    ok.Set("status", "ok");
    SendJsonResponse(connection_id, net::HTTP_OK, base::Value(std::move(ok)));
    return;
  }

  if (!IsAuthorized(info)) {
    base::DictValue err;
    err.Set("error", "Unauthorized");
    SendJsonResponse(connection_id, net::HTTP_UNAUTHORIZED,
                     base::Value(std::move(err)));
    return;
  }

  if (info.method == "GET" && info.path == "/status") {
    base::DictValue status =
        status_provider_ ? status_provider_.Run() : base::DictValue();
    status.Set("running", true);
    status.Set("port", static_cast<int>(bound_port_));
    SendJsonResponse(connection_id, net::HTTP_OK,
                     base::Value(std::move(status)));
    return;
  }

  if (info.method != "POST" || info.path != "/mcp") {
    base::DictValue err;
    err.Set("error", "Not Found");
    SendJsonResponse(connection_id, net::HTTP_NOT_FOUND,
                     base::Value(std::move(err)));
    return;
  }

  std::optional<base::DictValue> rpc =
      base::JSONReader::ReadDict(info.data, base::JSON_PARSE_RFC);
  if (!rpc) {
    SendJsonRpcError(connection_id, nullptr, -32700, "Parse error");
    return;
  }

  const base::Value* id = rpc->Find("id");
  const std::string* method = rpc->FindString("method");
  if (!method) {
    SendJsonRpcError(connection_id, id, -32600, "Invalid Request");
    return;
  }

  if (*method == "initialize") {
    base::DictValue server_info;
    server_info.Set("name", "brave-desktop-mcp");
    server_info.Set("version", "1.0.0");

    base::DictValue caps;
    caps.Set("tools", base::DictValue());

    base::DictValue result;
    result.Set("protocolVersion", kMcpProtocolVersion);
    result.Set("capabilities", std::move(caps));
    result.Set("serverInfo", std::move(server_info));
    SendJsonRpcResult(connection_id, id, base::Value(std::move(result)));
    return;
  }

  if (*method == "notifications/initialized") {
    SendJsonResponse(connection_id, net::HTTP_NO_CONTENT, base::Value());
    return;
  }

  if (*method == "tools/list") {
    base::DictValue result;
    result.Set("tools", GetToolDefinitions());
    SendJsonRpcResult(connection_id, id, base::Value(std::move(result)));
    return;
  }

  if (*method == "tools/call") {
    const base::DictValue* params = rpc->FindDict("params");
    const std::string* tool_name = params ? params->FindString("name") : nullptr;
    if (!tool_name || tool_name->empty()) {
      SendJsonRpcError(connection_id, id, -32602, "Missing tool name");
      return;
    }

    base::DictValue args;
    if (const base::DictValue* raw_args = params->FindDict("arguments")) {
      args = raw_args->Clone();
    }

    if (!tool_handler_) {
      SendJsonRpcError(connection_id, id, -32603, "Tool handler unavailable");
      return;
    }

    std::optional<base::Value> id_copy;
    if (id) {
      id_copy = id->Clone();
    }

    tool_handler_.Run(
        *tool_name, std::move(args),
        base::BindOnce(
            [](base::WeakPtr<BraveMcpServer> server, int conn_id,
               std::optional<base::Value> req_id, bool success,
               base::Value result_or_error) {
              if (!server) {
                return;
              }
              const base::Value* id_ptr = req_id ? &*req_id : nullptr;
              if (success) {
                server->SendJsonRpcResult(conn_id, id_ptr,
                                          std::move(result_or_error));
              } else {
                const std::string* msg = result_or_error.GetIfString();
                server->SendJsonRpcError(conn_id, id_ptr, -32602,
                                         msg ? *msg : "Tool execution failed");
              }
            },
            weak_factory_.GetWeakPtr(), connection_id, std::move(id_copy)));
    return;
  }

  SendJsonRpcError(connection_id, id, -32601, "Method not found");
}

void BraveMcpServer::SendJsonResponse(int connection_id,
                                      int status_code,
                                      const base::Value& body) {
  if (!io_thread_ || !http_server_) {
    return;
  }
  std::string json;
  if (!body.is_none()) {
    base::JSONWriter::Write(body, &json);
  }
  io_thread_->task_runner()->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](net::HttpServer* server, int conn_id, int code, std::string data) {
            if (!server) {
              return;
            }
            if (code == net::HTTP_NO_CONTENT) {
              server->SendRaw(conn_id,
                              "HTTP/1.1 204 No Content\r\nContent-Length: 0\r\n\r\n",
                              kMcpTrafficAnnotation);
              return;
            }
            server->Send(conn_id, static_cast<net::HttpStatusCode>(code),
                         std::move(data), "application/json",
                         kMcpTrafficAnnotation);
          },
          http_server_.get(), connection_id, status_code, std::move(json)));
}

void BraveMcpServer::SendJsonRpcResult(int connection_id,
                                       const base::Value* id,
                                       base::Value result) {
  base::DictValue resp;
  resp.Set("jsonrpc", "2.0");
  resp.Set("id", id ? id->Clone() : base::Value());
  resp.Set("result", std::move(result));
  SendJsonResponse(connection_id, net::HTTP_OK, base::Value(std::move(resp)));
}

void BraveMcpServer::SendJsonRpcError(int connection_id,
                                      const base::Value* id,
                                      int code,
                                      std::string_view message) {
  base::DictValue err;
  err.Set("code", code);
  err.Set("message", message);

  base::DictValue resp;
  resp.Set("jsonrpc", "2.0");
  resp.Set("id", id ? id->Clone() : base::Value());
  resp.Set("error", std::move(err));
  SendJsonResponse(connection_id, net::HTTP_OK, base::Value(std::move(resp)));
}

}  // namespace brave_mcp

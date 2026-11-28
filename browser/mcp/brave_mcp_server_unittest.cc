/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/mcp/brave_mcp_server.h"

#include <memory>
#include <string>
#include <utility>

#include "base/json/json_reader.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/test/bind.h"
#include "base/test/task_environment.h"
#include "net/base/address_list.h"
#include "net/base/io_buffer.h"
#include "net/base/ip_address.h"
#include "net/base/ip_endpoint.h"
#include "net/base/net_errors.h"
#include "net/base/test_completion_callback.h"
#include "net/log/net_log_source.h"
#include "net/socket/tcp_client_socket.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace brave_mcp {

namespace {

std::string SendRawHttpRequest(uint16_t port, const std::string& raw_request) {
  net::AddressList addr_list(
      net::IPEndPoint(net::IPAddress::IPv4Localhost(), port));
  net::TCPClientSocket socket(addr_list, nullptr, nullptr, nullptr,
                              net::NetLogSource());
  net::TestCompletionCallback connect_cb;
  int rv = socket.Connect(connect_cb.callback());
  if (rv == net::ERR_IO_PENDING) {
    rv = connect_cb.WaitForResult();
  }
  EXPECT_EQ(rv, net::OK);

  auto write_buf = base::MakeRefCounted<net::StringIOBuffer>(raw_request);
  net::TestCompletionCallback write_cb;
  int written =
      socket.Write(write_buf.get(), write_buf->size(), write_cb.callback(), {});
  if (written == net::ERR_IO_PENDING) {
    written = write_cb.WaitForResult();
  }
  EXPECT_GT(written, 0);

  std::string response;
  auto read_buf = base::MakeRefCounted<net::IOBufferWithSize>(8192);
  while (true) {
    net::TestCompletionCallback read_cb;
    int bytes =
        socket.Read(read_buf.get(), read_buf->size(), read_cb.callback());
    if (bytes == net::ERR_IO_PENDING) {
      bytes = read_cb.WaitForResult();
    }
    if (bytes <= 0) {
      break;
    }
    response.append(read_buf->data(), static_cast<size_t>(bytes));
    if (response.find("\r\n\r\n") != std::string::npos) {
      // Wait briefly if body is still arriving or Content-Length satisfied.
      break;
    }
  }
  return response;
}

std::string ExtractHttpBody(const std::string& raw_response) {
  size_t pos = raw_response.find("\r\n\r\n");
  if (pos == std::string::npos) {
    return std::string();
  }
  return raw_response.substr(pos + 4);
}

}  // namespace

class BraveMcpServerTest : public testing::Test {
 protected:
  base::test::TaskEnvironment task_environment_{
      base::test::TaskEnvironment::MainThreadType::IO};
};

TEST_F(BraveMcpServerTest, ToolDefinitionsContainAllSevenTools) {
  base::ListValue tools = BraveMcpServer::GetToolDefinitions();
  ASSERT_EQ(tools.size(), 7u);
  EXPECT_EQ(*tools[0].GetDict().FindString("name"), "browser_navigate");
  EXPECT_EQ(*tools[1].GetDict().FindString("name"), "browser_get_dom");
  EXPECT_EQ(*tools[2].GetDict().FindString("name"), "browser_click");
  EXPECT_EQ(*tools[3].GetDict().FindString("name"), "browser_type");
  EXPECT_EQ(*tools[4].GetDict().FindString("name"), "browser_screenshot");
  EXPECT_EQ(*tools[5].GetDict().FindString("name"), "browser_tab_management");
  EXPECT_EQ(*tools[6].GetDict().FindString("name"), "browser_evaluate_script");
}

TEST_F(BraveMcpServerTest, AuthAndJsonRpcDispatch) {
  const std::string token = "test-secret-token";
  BraveMcpServer server(
      /*port=*/0, token,
      base::BindLambdaForTesting(
          [](const std::string& tool_name, base::DictValue args,
             BraveMcpServer::ToolResultCallback cb) {
            base::DictValue res;
            res.Set("tool", tool_name);
            std::move(cb).Run(true, base::Value(std::move(res)));
          }));

  ASSERT_TRUE(server.Start());
  ASSERT_GT(server.bound_port(), 0);
  const std::string port_str = base::NumberToString(server.bound_port());

  // 1. /health succeeds without auth.
  {
    std::string req = base::StrCat(
        {"GET /health HTTP/1.1\r\nHost: 127.0.0.1:", port_str,
         "\r\nConnection: close\r\n\r\n"});
    std::string resp = SendRawHttpRequest(server.bound_port(), req);
    EXPECT_NE(resp.find("200 OK"), std::string::npos);
    EXPECT_NE(resp.find("\"ok\""), std::string::npos);
  }

  // 2. /status without token returns 401.
  {
    std::string req = base::StrCat(
        {"GET /status HTTP/1.1\r\nHost: 127.0.0.1:", port_str,
         "\r\nConnection: close\r\n\r\n"});
    std::string resp = SendRawHttpRequest(server.bound_port(), req);
    EXPECT_NE(resp.find("401 Unauthorized"), std::string::npos);
  }

  // 3. POST /mcp tools/list with Bearer token returns 7 tools.
  {
    const std::string body =
        R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})";
    std::string req = base::StrCat(
        {"POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:", port_str,
         "\r\nAuthorization: Bearer ", token,
         "\r\nContent-Type: application/json\r\nContent-Length: ",
         base::NumberToString(body.size()), "\r\nConnection: close\r\n\r\n",
         body});
    std::string resp = SendRawHttpRequest(server.bound_port(), req);
    EXPECT_NE(resp.find("200 OK"), std::string::npos);
    auto parsed = base::JSONReader::ReadDict(ExtractHttpBody(resp),
                                             base::JSON_PARSE_RFC);
    ASSERT_TRUE(parsed.has_value());
    const base::DictValue* result = parsed->FindDict("result");
    ASSERT_TRUE(result);
    const base::ListValue* tools = result->FindList("tools");
    ASSERT_TRUE(tools);
    EXPECT_EQ(tools->size(), 7u);
  }

  // 4. POST /mcp tools/call dispatches to handler.
  {
    const std::string body =
        R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"browser_navigate","arguments":{"url":"https://example.com"}}})";
    std::string req = base::StrCat(
        {"POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:", port_str,
         "\r\nAuthorization: Bearer ", token,
         "\r\nContent-Type: application/json\r\nContent-Length: ",
         base::NumberToString(body.size()), "\r\nConnection: close\r\n\r\n",
         body});
    std::string resp = SendRawHttpRequest(server.bound_port(), req);
    EXPECT_NE(resp.find("200 OK"), std::string::npos);
    EXPECT_NE(resp.find("browser_navigate"), std::string::npos);
  }

  server.Stop();
}

}  // namespace brave_mcp

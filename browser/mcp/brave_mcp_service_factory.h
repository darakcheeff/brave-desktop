/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_MCP_BRAVE_MCP_SERVICE_FACTORY_H_
#define BRAVE_BROWSER_MCP_BRAVE_MCP_SERVICE_FACTORY_H_

#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"

namespace brave_mcp {

class BraveMcpService;

class BraveMcpServiceFactory : public ProfileKeyedServiceFactory {
 public:
  static BraveMcpService* GetForProfile(content::BrowserContext* context);
  static BraveMcpServiceFactory* GetInstance();

  BraveMcpServiceFactory(const BraveMcpServiceFactory&) = delete;
  BraveMcpServiceFactory& operator=(const BraveMcpServiceFactory&) = delete;

 private:
  friend base::NoDestructor<BraveMcpServiceFactory>;

  BraveMcpServiceFactory();
  ~BraveMcpServiceFactory() override;

  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  bool ServiceIsCreatedWithBrowserContext() const override;
};

}  // namespace brave_mcp

#endif  // BRAVE_BROWSER_MCP_BRAVE_MCP_SERVICE_FACTORY_H_

/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/mcp/brave_mcp_service_factory.h"

#include "brave/browser/mcp/brave_mcp_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_selections.h"

namespace brave_mcp {

// static
BraveMcpService* BraveMcpServiceFactory::GetForProfile(
    content::BrowserContext* context) {
  return static_cast<BraveMcpService*>(
      GetInstance()->GetServiceForBrowserContext(context, true));
}

// static
BraveMcpServiceFactory* BraveMcpServiceFactory::GetInstance() {
  static base::NoDestructor<BraveMcpServiceFactory> instance;
  return instance.get();
}

BraveMcpServiceFactory::BraveMcpServiceFactory()
    : ProfileKeyedServiceFactory(
          "BraveMcpService",
          ProfileSelections::BuildForRegularProfile()) {}

BraveMcpServiceFactory::~BraveMcpServiceFactory() = default;

std::unique_ptr<KeyedService>
BraveMcpServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return std::make_unique<BraveMcpService>(
      Profile::FromBrowserContext(context));
}

bool BraveMcpServiceFactory::ServiceIsCreatedWithBrowserContext() const {
  return true;
}

}  // namespace brave_mcp

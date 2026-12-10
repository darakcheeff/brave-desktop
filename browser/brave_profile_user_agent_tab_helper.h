/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_BRAVE_PROFILE_USER_AGENT_TAB_HELPER_H_
#define BRAVE_BROWSER_BRAVE_PROFILE_USER_AGENT_TAB_HELPER_H_

#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

namespace content {
class NavigationHandle;
class WebContents;
}  // namespace content

namespace brave {

inline constexpr char kBraveProfileUserAgentPreset[] =
    "brave.profile.user_agent_preset";
inline constexpr char kBraveProfileUserAgentCustom[] =
    "brave.profile.user_agent_custom";

class BraveProfileUserAgentTabHelper
    : public content::WebContentsObserver,
      public content::WebContentsUserData<BraveProfileUserAgentTabHelper> {
 public:
  ~BraveProfileUserAgentTabHelper() override;

  BraveProfileUserAgentTabHelper(const BraveProfileUserAgentTabHelper&) =
      delete;
  BraveProfileUserAgentTabHelper& operator=(
      const BraveProfileUserAgentTabHelper&) = delete;

 private:
  friend class content::WebContentsUserData<BraveProfileUserAgentTabHelper>;

  explicit BraveProfileUserAgentTabHelper(content::WebContents* web_contents);

  // content::WebContentsObserver:
  void DidStartNavigation(
      content::NavigationHandle* navigation_handle) override;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace brave

#endif  // BRAVE_BROWSER_BRAVE_PROFILE_USER_AGENT_TAB_HELPER_H_

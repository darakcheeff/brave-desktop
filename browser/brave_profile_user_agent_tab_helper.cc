/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/brave_profile_user_agent_tab_helper.h"

#include <optional>
#include <string>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "components/version_info/version_info.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/common/user_agent/user_agent_metadata.h"
#include "url/gurl.h"

namespace brave {

namespace {

blink::UserAgentMetadata MakeChromiumMetadata(
    const std::string& major,
    const std::string& brand,
    const std::string& brand_major,
    const std::string& brand_full,
    const std::string& platform,
    const std::string& platform_version,
    const std::string& arch,
    const std::string& bitness,
    bool mobile) {
  blink::UserAgentMetadata meta;
  const std::string chrome_full = base::StrCat({major, ".0.0.0"});
  meta.brand_version_list = {
      {"Chromium", major},
      {brand, brand_major},
      {"Not_A Brand", "24"},
  };
  meta.brand_full_version_list = {
      {"Chromium", chrome_full},
      {brand, brand_full},
      {"Not_A Brand", "24.0.0.0"},
  };
  meta.full_version = chrome_full;
  meta.platform = platform;
  meta.platform_version = platform_version;
  meta.architecture = arch;
  meta.bitness = bitness;
  meta.mobile = mobile;
  meta.model = "";
  return meta;
}

std::optional<blink::UserAgentOverride> BuildUserAgentOverride(
    const std::string& preset,
    const std::string& custom_ua) {
  if (preset.empty() || preset == "default") {
    return std::nullopt;
  }

  const std::string major = version_info::GetMajorVersionNumber();
  const std::string chrome_full = base::StrCat({major, ".0.0.0"});
  blink::UserAgentOverride out;

  if (preset == "chrome_windows") {
    out.ua_string_override = base::StrCat(
        {"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
         "(KHTML, like Gecko) Chrome/",
         chrome_full, " Safari/537.36"});
    out.ua_metadata_override = MakeChromiumMetadata(
        major, "Google Chrome", major, chrome_full, "Windows", "15.0.0", "x86",
        "64", false);
    return out;
  }
  if (preset == "chrome_macos") {
    out.ua_string_override = base::StrCat(
        {"Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 "
         "(KHTML, like Gecko) Chrome/",
         chrome_full, " Safari/537.36"});
    out.ua_metadata_override = MakeChromiumMetadata(
        major, "Google Chrome", major, chrome_full, "macOS", "15.0.0", "arm",
        "64", false);
    return out;
  }
  if (preset == "chrome_linux") {
    out.ua_string_override = base::StrCat(
        {"Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
         "(KHTML, like Gecko) Chrome/",
         chrome_full, " Safari/537.36"});
    out.ua_metadata_override = MakeChromiumMetadata(
        major, "Google Chrome", major, chrome_full, "Linux", "6.8.0", "x86",
        "64", false);
    return out;
  }
  if (preset == "chrome_android") {
    out.ua_string_override = base::StrCat(
        {"Mozilla/5.0 (Linux; Android 10; K) AppleWebKit/537.36 "
         "(KHTML, like Gecko) Chrome/",
         chrome_full, " Mobile Safari/537.36"});
    out.ua_metadata_override = MakeChromiumMetadata(
        major, "Google Chrome", major, chrome_full, "Android", "14.0.0", "", "",
        true);
    return out;
  }
  if (preset == "edge_windows") {
    out.ua_string_override = base::StrCat(
        {"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
         "(KHTML, like Gecko) Chrome/",
         chrome_full, " Safari/537.36 Edg/", chrome_full});
    out.ua_metadata_override = MakeChromiumMetadata(
        major, "Microsoft Edge", major, chrome_full, "Windows", "15.0.0", "x86",
        "64", false);
    return out;
  }
  if (preset == "yandex_windows") {
    out.ua_string_override = base::StrCat(
        {"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
         "(KHTML, like Gecko) Chrome/",
         chrome_full, " YaBrowser/26.3.0.0 Safari/537.36"});
    out.ua_metadata_override = MakeChromiumMetadata(
        major, "YaBrowser", "26", "26.3.0.0", "Windows", "15.0.0", "x86", "64",
        false);
    return out;
  }
  if (preset == "yandex_android") {
    out.ua_string_override = base::StrCat(
        {"Mozilla/5.0 (Linux; Android 10; K) AppleWebKit/537.36 "
         "(KHTML, like Gecko) Chrome/",
         chrome_full, " YaBrowser/26.3.0.0 Mobile Safari/537.36"});
    out.ua_metadata_override = MakeChromiumMetadata(
        major, "YaBrowser", "26", "26.3.0.0", "Android", "14.0.0", "", "",
        true);
    return out;
  }
  if (preset == "samsung_android") {
    out.ua_string_override = base::StrCat(
        {"Mozilla/5.0 (Linux; Android 10; K) AppleWebKit/537.36 "
         "(KHTML, like Gecko) SamsungBrowser/28.0 Chrome/",
         chrome_full, " Mobile Safari/537.36"});
    out.ua_metadata_override = MakeChromiumMetadata(
        major, "Samsung Internet", "28", "28.0.0.0", "Android", "14.0.0", "",
        "", true);
    return out;
  }
  if (preset == "firefox_windows") {
    out.ua_string_override =
        "Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:148.0) "
        "Gecko/20100101 Firefox/148.0";
    out.ua_metadata_override = blink::UserAgentMetadata();
    return out;
  }
  if (preset == "safari_macos") {
    out.ua_string_override =
        "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) "
        "AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.3 Safari/605.1.15";
    out.ua_metadata_override = blink::UserAgentMetadata();
    return out;
  }
  if (preset == "safari_ios") {
    out.ua_string_override =
        "Mozilla/5.0 (iPhone; CPU iPhone OS 18_3 like Mac OS X) "
        "AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.3 "
        "Mobile/15E148 Safari/604.1";
    out.ua_metadata_override = blink::UserAgentMetadata();
    return out;
  }
  if (preset == "custom") {
    std::string trimmed;
    base::TrimWhitespaceASCII(custom_ua, base::TRIM_ALL, &trimmed);
    if (trimmed.empty()) {
      return std::nullopt;
    }
    out.ua_string_override = std::move(trimmed);
    out.ua_metadata_override = blink::UserAgentMetadata();
    return out;
  }

  return std::nullopt;
}

}  // namespace

BraveProfileUserAgentTabHelper::BraveProfileUserAgentTabHelper(
    content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<BraveProfileUserAgentTabHelper>(
          *web_contents) {}

BraveProfileUserAgentTabHelper::~BraveProfileUserAgentTabHelper() = default;

void BraveProfileUserAgentTabHelper::DidStartNavigation(
    content::NavigationHandle* navigation_handle) {
  if (!navigation_handle->IsInPrimaryMainFrame()) {
    return;
  }

  const GURL& url = navigation_handle->GetURL();
  if (!url.SchemeIsHTTPOrHTTPS()) {
    return;
  }

#if BUILDFLAG(IS_ANDROID)
  // Preserve automatic desktop UA override on Chrome Web Store for extensions.
  if (url.DomainIs("chromewebstore.google.com") ||
      url.DomainIs("chrome.google.com")) {
    return;
  }
#endif

  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  if (!profile || !profile->GetPrefs()) {
    return;
  }

  const std::string preset =
      profile->GetPrefs()->GetString(kBraveProfileUserAgentPreset);
  const std::string custom_ua =
      profile->GetPrefs()->GetString(kBraveProfileUserAgentCustom);

  auto ua_override = BuildUserAgentOverride(preset, custom_ua);
  if (!ua_override) {
    return;
  }

  web_contents()->SetUserAgentOverride(*ua_override,
                                       /*override_in_new_tabs=*/false);
  navigation_handle->SetIsOverridingUserAgent(true);
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(BraveProfileUserAgentTabHelper);

}  // namespace brave

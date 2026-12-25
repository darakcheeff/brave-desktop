// Copyright (c) 2024 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/cosmetic_filters/cosmetic_filters_tab_helper.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "brave/browser/brave_browser_process.h"
#include "brave/components/brave_shields/content/browser/ad_block_service.h"
#include "brave/grit/brave_generated_resources.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_util.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"

#if !BUILDFLAG(IS_ANDROID)
#include "base/feature_list.h"
#include "brave/browser/brave_shields/brave_shields_tab_helper.h"
#include "brave/browser/ui/brave_pages.h"
#include "brave/browser/ui/browser_commands.h"
#include "brave/components/brave_shields/core/common/features.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"  // nogncheck
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/color/color_provider.h"
#else
#include "brave/browser/android/cosmetic_filters/cosmetic_filters_utils.h"
#include "chrome/browser/flags/android/chrome_session_state.h"
#endif  // !BUILDFLAG(IS_ANDROID)

namespace cosmetic_filters {

namespace {

bool IsValidFilterText(std::string_view selector) {
  if (!base::IsStringUTF8(selector)) {
    return false;
  }

  // The rules are parsed by adblock-rust via lines() method.
  // The method checks a newline byte (the 0xA byte) or CRLF (0xD, 0xA bytes).
  // https://doc.rust-lang.org/stable/std/io/trait.BufRead.html#method.lines
  if (selector.contains('\n')) {
    return false;
  }

  // Custom filters are loaded with full scriptlet permissions, so the picker
  // must never be able to save a scriptlet rule.
  if (base::TrimWhitespaceASCII(selector, base::TRIM_LEADING)
          .starts_with("+js(")) {
    return false;
  }

  return true;
}
}  // namespace

// static
void CosmeticFiltersTabHelper::LaunchContentPicker(
    content::WebContents* web_contents) {
  CosmeticFiltersTabHelper::CreateForWebContents(web_contents);
  if (auto* main_rfh = web_contents->GetPrimaryMainFrame()) {
    mojo::AssociatedRemote<mojom::CosmeticFiltersAgent> cosmetic_filter_agent;
    main_rfh->GetRemoteAssociatedInterfaces()->GetInterface(
        &cosmetic_filter_agent);
    cosmetic_filter_agent->LaunchContentPicker();
  }
}

// static
void CosmeticFiltersTabHelper::BindCosmeticFiltersHandler(
    content::RenderFrameHost* rfh,
    mojo::PendingAssociatedReceiver<mojom::CosmeticFiltersHandler> receiver) {
  auto* web_contents = content::WebContents::FromRenderFrameHost(rfh);
  if (!web_contents) {
    return;
  }
  CosmeticFiltersTabHelper::CreateForWebContents(web_contents);
  if (auto* tab_helper =
          CosmeticFiltersTabHelper::FromWebContents(web_contents)) {
    tab_helper->receivers_.Bind(rfh, std::move(receiver));
  }
}

void CosmeticFiltersTabHelper::AddSiteCosmeticFilter(
    const std::string& filter) {
  // `filter` doesn't have a host, because we don't trust a renderer process.
  // Instead, we calculate and add the host explicitly here.
  const auto& sender_rfh = receivers_.CurrentTargetFrame();
  if (IsValidFilterText(filter)) {
    const auto host = sender_rfh.GetLastCommittedOrigin().host();
    g_brave_browser_process->ad_block_service()->AddUserCosmeticFilter(
        host + "##" + filter);
  }
}

void CosmeticFiltersTabHelper::ManageCustomFilters() {
#if !BUILDFLAG(IS_ANDROID)
  auto* tab_interface =
      tabs::TabInterface::MaybeGetFromContents(&GetWebContents());
  if (!tab_interface) {
    return;
  }
  auto* browser_window_interface = tab_interface->GetBrowserWindowInterface();
  if (!browser_window_interface) {
    return;
  }
  brave::ShowBraveAdblock(browser_window_interface);
#else   // !BUILDFLAG(IS_ANDROID)
  ShowCustomFilterSettings();
#endif  // !BUILDFLAG(IS_ANDROID)
}

void CosmeticFiltersTabHelper::GetElementPickerThemeInfo(
    GetElementPickerThemeInfoCallback callback) {
#if !BUILDFLAG(IS_ANDROID)
  auto& color_provider = GetWebContents().GetColorProvider();
  std::move(callback).Run(
      GetWebContents().GetColorMode() == ui::ColorProviderKey::ColorMode::kDark,
      color_provider.GetColor(kColorSidePanelBadgeBackground));
#else   // !BUILDFLAG(IS_ANDROID)
  const auto dark_mode_state = chrome::android::GetDarkModeState();
  std::move(callback).Run(
      dark_mode_state == chrome::android::DarkModeState::kDarkModeSystem ||
          dark_mode_state == chrome::android::DarkModeState::kDarkModeApp,
      GetThemeBackgroundColor());
#endif  // !BUILDFLAG(IS_ANDROID)
}

void CosmeticFiltersTabHelper::GetElementPickerLocalizedTexts(
    GetElementPickerLocalizedTextsCallback callback) {
  auto localization_data = mojom::ElementPickerLocalization::New(
      base::UTF16ToUTF8(l10n_util::GetStringUTF16(
          IDS_BRAVE_ELEMENT_PICKER_CREATE_BTN_ENABLED_LABEL)),
      base::UTF16ToUTF8(l10n_util::GetStringUTF16(
          IDS_BRAVE_ELEMENT_PICKER_CREATE_BTN_DISABLED_LABEL)),
      base::UTF16ToUTF8(
          l10n_util::GetStringUTF16(IDS_BRAVE_ELEMENT_PICKER_MANAGE_BTN_LABEL)),
      base::UTF16ToUTF8(l10n_util::GetStringUTF16(
          IDS_BRAVE_ELEMENT_PICKER_SHOW_RULES_BTN_LABEL)),
      base::UTF16ToUTF8(l10n_util::GetStringUTF16(
          IDS_BRAVE_ELEMENT_PICKER_HIDE_RULES_BTN_LABEL)),
      base::UTF16ToUTF8(
          l10n_util::GetStringUTF16(IDS_BRAVE_ELEMENT_PICKER_QUIT_BTN_LABEL)));
  std::move(callback).Run(std::move(localization_data));
}

void CosmeticFiltersTabHelper::PerformScriptletRequest(
    const std::string& url,
    const std::string& method,
    const base::flat_map<std::string, std::string>& headers,
    const std::string& body,
    int32_t timeout_ms,
    PerformScriptletRequestCallback callback) {
  GURL gurl(url);
  if (!gurl.is_valid() || !gurl.SchemeIsHTTPOrHTTPS()) {
    auto resp = mojom::ScriptletHttpResponse::New();
    resp->status = 0;
    resp->error = "Only http/https URLs are allowed";
    std::move(callback).Run(std::move(resp));
    return;
  }

  std::string upper_method = base::ToUpperASCII(method);
  if (upper_method != "GET" && upper_method != "POST" &&
      upper_method != "PUT" && upper_method != "PATCH" &&
      upper_method != "DELETE" && upper_method != "HEAD") {
    upper_method = "GET";
  }

  auto resource_request = std::make_unique<network::ResourceRequest>();
  resource_request->url = gurl;
  resource_request->method = upper_method;
  resource_request->credentials_mode = network::mojom::CredentialsMode::kInclude;
  std::string content_type = "text/plain;charset=UTF-8";
  for (const auto& [k, v] : headers) {
    if (base::EqualsCaseInsensitiveASCII(k, "content-type")) {
      content_type = v;
    } else if (net::HttpUtil::IsValidHeaderName(k) &&
               net::HttpUtil::IsValidHeaderValue(v)) {
      resource_request->headers.SetHeader(k, v);
    }
  }

  constexpr net::NetworkTrafficAnnotationTag kScriptletTrafficAnnotation =
      net::DefineNetworkTrafficAnnotation("brave_shields_scriptlet_gm_xhr", R"(
        semantics {
          sender: "Brave Shields Scriptlet GM_xmlhttpRequest"
          description: "Executes an HTTP request requested by a user Shields scriptlet."
          trigger: "User-configured Shields scriptlet calling GM_xmlhttpRequest."
          data: "Request URL, headers, and optional payload supplied by the scriptlet."
          destination: OTHER
        }
        policy {
          cookies_allowed: YES
          cookies_store: "user"
          setting: "Controlled by user Shields custom scriptlets."
          policy_exception_justification: "Not implemented."
        })");

  auto loader = network::SimpleURLLoader::Create(std::move(resource_request),
                                                 kScriptletTrafficAnnotation);
  loader->SetAllowHttpErrorResults(true);
  if (!body.empty() && upper_method != "GET" && upper_method != "HEAD") {
    loader->AttachStringForUpload(body, content_type);
  }
  const int clamped_timeout =
      timeout_ms > 0 ? std::clamp(timeout_ms, 1000, 60000) : 30000;
  loader->SetTimeoutDuration(base::Milliseconds(clamped_timeout));

  auto* url_loader_factory =
      GetWebContents()
          .GetBrowserContext()
          ->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get();

  active_scriptlet_loaders_.push_back(std::move(loader));
  auto loader_it = std::prev(active_scriptlet_loaders_.end());
  constexpr size_t kMaxResponseBytes = 10 * 1024 * 1024;
  (*loader_it)
      ->DownloadToString(
          url_loader_factory,
          base::BindOnce(&CosmeticFiltersTabHelper::OnScriptletRequestComplete,
                         weak_ptr_factory_.GetWeakPtr(), loader_it,
                         std::move(callback)),
          kMaxResponseBytes);
}

void CosmeticFiltersTabHelper::OnScriptletRequestComplete(
    LoaderList::iterator loader_it,
    PerformScriptletRequestCallback callback,
    std::optional<std::string> response_body) {
  std::unique_ptr<network::SimpleURLLoader> loader = std::move(*loader_it);
  active_scriptlet_loaders_.erase(loader_it);

  auto resp = mojom::ScriptletHttpResponse::New();
  resp->final_url = loader->GetFinalURL().spec();
  if (const auto* head = loader->ResponseInfo(); head && head->headers) {
    resp->status = head->headers->response_code();
    resp->status_text = head->headers->GetStatusText();
    size_t iter = 0;
    std::string name, value, raw_headers;
    while (head->headers->EnumerateHeaderLines(&iter, &name, &value)) {
      base::StrAppend(&raw_headers, {name, ": ", value, "\r\n"});
    }
    resp->response_headers = std::move(raw_headers);
  }
  if (response_body.has_value()) {
    resp->response_text = std::move(*response_body);
  } else if (loader->NetError() != net::OK) {
    resp->error = net::ErrorToShortString(loader->NetError());
  }
  std::move(callback).Run(std::move(resp));
}

void CosmeticFiltersTabHelper::GetScriptletStorageValues(
    GetScriptletStorageValuesCallback callback) {
  base::flat_map<std::string, std::string> result;
  if (auto* profile =
          Profile::FromBrowserContext(GetWebContents().GetBrowserContext());
      profile && profile->GetPrefs()) {
    const base::DictValue& dict =
        profile->GetPrefs()->GetDict(kBraveShieldsScriptletStorage);
    for (const auto [k, v] : dict) {
      if (v.is_string()) {
        result.emplace(k, v.GetString());
      }
    }
  }
  std::move(callback).Run(std::move(result));
}

void CosmeticFiltersTabHelper::SetScriptletStorageValue(
    const std::string& key,
    const std::string& value) {
  if (key.empty() || key.size() > 256 || value.size() > 1024 * 1024) {
    return;
  }
  if (auto* profile =
          Profile::FromBrowserContext(GetWebContents().GetBrowserContext());
      profile && profile->GetPrefs()) {
    ScopedDictPrefUpdate update(profile->GetPrefs(),
                                kBraveShieldsScriptletStorage);
    if (update->size() >= 512 && !update->contains(key)) {
      return;
    }
    update->Set(key, value);
  }
}

void CosmeticFiltersTabHelper::DeleteScriptletStorageValue(
    const std::string& key) {
  if (key.empty()) {
    return;
  }
  if (auto* profile =
          Profile::FromBrowserContext(GetWebContents().GetBrowserContext());
      profile && profile->GetPrefs()) {
    ScopedDictPrefUpdate update(profile->GetPrefs(),
                                kBraveShieldsScriptletStorage);
    update->Remove(key);
  }
}

void CosmeticFiltersTabHelper::OpenScriptletTab(const std::string& url,
                                                bool active) {
  GURL gurl(url);
  if (!gurl.is_valid() || !gurl.SchemeIsHTTPOrHTTPS()) {
    return;
  }
  GetWebContents().OpenURL(
      {gurl, content::Referrer(),
       active ? WindowOpenDisposition::kNewForegroundTab
              : WindowOpenDisposition::kNewBackgroundTab,
       ui::PAGE_TRANSITION_LINK, false},
      /*navigation_handle_callback=*/{});
}

CosmeticFiltersTabHelper::CosmeticFiltersTabHelper(
    content::WebContents* web_contents)
    : content::WebContentsUserData<CosmeticFiltersTabHelper>(*web_contents),
      receivers_(web_contents, this) {}

CosmeticFiltersTabHelper::~CosmeticFiltersTabHelper() = default;

WEB_CONTENTS_USER_DATA_KEY_IMPL(CosmeticFiltersTabHelper);
}  // namespace cosmetic_filters

#if !BUILDFLAG(IS_ANDROID)
namespace brave {

void LaunchContentPicker(BrowserWindowInterface* browser) {
  if (!browser) {
    return;
  }

  if (!base::FeatureList::IsEnabled(
          brave_shields::features::kBraveShieldsElementPicker)) {
    return;
  }

  auto* contents = browser->GetTabStripModel()->GetActiveWebContents();
  if (!contents) {
    return;
  }

  // The element picker only works on http(s) pages.
  if (!contents->GetLastCommittedURL().SchemeIsHTTPOrHTTPS()) {
    return;
  }

  // Element blocking requires Shields (and ad blocking) to be enabled.
  auto* shields = brave_shields::BraveShieldsTabHelper::From(
      tabs::TabInterface::MaybeGetFromContents(contents));
  if (!shields || !shields->IsBraveShieldsEnabled() ||
      shields->GetAdBlockMode() == brave_shields::mojom::AdBlockMode::ALLOW) {
    return;
  }

  // Respect the "allow element blocking in private windows" setting.
  if (browser->GetProfile()->IsOffTheRecord() &&
      !shields->GetAllowElementBlockerInPrivateModeEnabled()) {
    return;
  }

  cosmetic_filters::CosmeticFiltersTabHelper::LaunchContentPicker(contents);
}

}  // namespace brave
#endif  // !BUILDFLAG(IS_ANDROID)

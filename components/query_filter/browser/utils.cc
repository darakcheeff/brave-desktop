// Copyright (c) 2023 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/query_filter/browser/utils.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/no_destructor.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/synchronization/lock.h"

#include "base/containers/fixed_flat_map.h"
#include "base/containers/fixed_flat_set.h"
#include "base/containers/map_util.h"
#include "base/containers/span.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "brave/components/query_filter/browser/query_filter_data.h"
#include "brave/components/query_filter/common/features.h"
#include "brave/components/query_filter/common/internal/schema_utils.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "third_party/re2/src/re2/re2.h"

namespace {

// The "key" is the parameter to remove from the url. This would only get
// removed if the "value" was NOT found in the url.
static constexpr auto kConditionalQueryStringTrackers =
    base::MakeFixedFlatMap<std::string_view, std::string_view>({
        // https://github.com/brave/brave-browser/issues/44341
        {"ck_subscriber_id", "/unsubscribe"},
        // https://github.com/brave/brave-browser/issues/30731
        {"h_sid", "/email/"},
        {"h_slt", "/email/"},
        // https://github.com/brave/brave-browser/issues/9018
        {"mkt_tok", "([uU]nsubscribe|emailWebview)"},
    });

// URLs with these hostnames will not be modified by the query filter.
// These are exact match comparisons. Sub-domains are not
// automatically included.
static constexpr auto kExemptedHostnames =
    base::MakeFixedFlatSet<std::string_view>(
        base::sorted_unique,
        {
            // https://github.com/brave/brave-browser/issues/41134
            "urldefense.com",
        });

// Remove tracking query parameters from a GURL, leaving all
// other parts untouched.
std::optional<std::string> StripQueryParameter(std::string_view query,
                                               std::string_view spec) {
  // Set of all the params which are blocked for |spec| from our rules.
  const auto& rules = query_filter::QueryFilterData::GetInstance()->rules();
  const base::flat_set<std::string> blocked_params_set =
      query_filter::GetBlocklistedParamsForSpec(base::span(rules), spec);

  // We are using custom query string parsing code here. See
  // https://github.com/brave/brave-core/pull/13726#discussion_r897712350
  // for more information on why this approach was selected.
  //
  // Split query string by ampersands, remove tracking parameters,
  // then join the remaining query parameters, untouched, back into
  // a single query string.
  const std::vector<std::string_view> tokens =
      SplitStringPiece(query, "&", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  std::vector<std::string_view> output_tokens;
  bool did_strip = false;

  // Iterate over all tokens sequentially maintaining their order in the URL.
  for (const auto token : tokens) {
    // Try to parse the token as param=value.
    const auto param_value = base::SplitStringOnce(token, "=");

    // Not a param=value type string, so put it back as it is.
    if (!param_value.has_value()) {
      output_tokens.emplace_back(token);
      continue;
    }

    const auto [param, value] = param_value.value();
    // For cases like "https://example.com/?fbclid=&foo=1",
    // which would have the first |token| set as "fbclid=" which when split
    // around '=' would have an empty value string. Similarly for param and
    // value with a URL like "https://example.com/?=&foo=1".
    if (param.empty() || value.empty()) {
      output_tokens.emplace_back(token);
      continue;
    }

    if (blocked_params_set.contains(param)) {
      did_strip = true;
      continue;  // Not adding to output_tokens
    }

    // Check next for conditional query parameter stripping which is
    // completely independent of the |blocked_params_set|.
    if (const auto* pattern =
            base::FindOrNull(kConditionalQueryStringTrackers, param);
        pattern && !re2::RE2::PartialMatch(spec, pattern->data())) {
      did_strip = true;
      continue;  // Not adding to output_tokens
    }

    // param wasn't found in any of our lists
    output_tokens.emplace_back(token);
  }

  if (did_strip) {
    return base::JoinString(output_tokens, "&");
  }

  return std::nullopt;
}

}  // namespace

namespace {

struct CustomQueryParamsState {
  base::Lock lock;
  std::string raw_csv;
  std::vector<std::string> exact_params;
  std::vector<std::string> prefix_params;
};

CustomQueryParamsState& GetCustomParamsState() {
  static base::NoDestructor<CustomQueryParamsState> state;
  return *state;
}

bool MatchesCustomParam(std::string_view key,
                        const std::vector<std::string>& exact,
                        const std::vector<std::string>& prefixes) {
  for (const auto& e : exact) {
    if (base::EqualsCaseInsensitiveASCII(key, e)) {
      return true;
    }
  }
  for (const auto& p : prefixes) {
    if (key.size() >= p.size() &&
        base::EqualsCaseInsensitiveASCII(key.substr(0, p.size()), p)) {
      return true;
    }
  }
  return false;
}

std::optional<std::string> StripCustomQueryParams(std::string_view query) {
  std::vector<std::string> exact;
  std::vector<std::string> prefixes;
  {
    auto& state = GetCustomParamsState();
    base::AutoLock auto_lock(state.lock);
    if (state.exact_params.empty() && state.prefix_params.empty()) {
      return std::nullopt;
    }
    exact = state.exact_params;
    prefixes = state.prefix_params;
  }

  std::vector<std::string_view> kept;
  bool removed_any = false;
  for (std::string_view part :
       base::SplitStringPiece(query, "&", base::KEEP_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    std::string_view key = part;
    size_t eq = part.find('=');
    if (eq != std::string_view::npos) {
      key = part.substr(0, eq);
    }
    if (MatchesCustomParam(key, exact, prefixes)) {
      removed_any = true;
    } else {
      kept.push_back(part);
    }
  }
  if (!removed_any) {
    return std::nullopt;
  }
  return base::JoinString(kept, "&");
}

}  // namespace

namespace query_filter {

void SetCustomQueryFilterParams(const std::string& params_csv) {
  auto& state = GetCustomParamsState();
  base::AutoLock auto_lock(state.lock);
  state.raw_csv = params_csv;
  state.exact_params.clear();
  state.prefix_params.clear();
  for (std::string_view token : base::SplitStringPiece(
           params_csv, ",;\r\n ", base::TRIM_WHITESPACE,
           base::SPLIT_WANT_NONEMPTY)) {
    if (token.ends_with('*') && token.size() > 1) {
      state.prefix_params.emplace_back(token.substr(0, token.size() - 1));
    } else if (!token.empty() && token != "*") {
      state.exact_params.emplace_back(token);
    }
  }
}

std::string GetCustomQueryFilterParams() {
  auto& state = GetCustomParamsState();
  base::AutoLock auto_lock(state.lock);
  return state.raw_csv;
}

std::optional<GURL> ApplyQueryFilter(const GURL& original_url) {
  std::string_view query = original_url.query();
  const std::string& spec = original_url.spec();
  std::string current_query(query);
  bool changed = false;

  const auto clean_query_value = StripQueryParameter(query, spec);
  if (clean_query_value.has_value() &&
      clean_query_value->length() < query.length()) {
    current_query = *clean_query_value;
    changed = true;
  }

  if (const auto custom_clean = StripCustomQueryParams(current_query);
      custom_clean.has_value()) {
    current_query = *custom_clean;
    changed = true;
  }

  if (changed) {
    GURL::Replacements replacements;
    if (current_query.empty()) {
      replacements.ClearQuery();
    } else {
      replacements.SetQueryStr(current_query);
    }
    return original_url.ReplaceComponents(replacements);
  }
  return std::nullopt;
}

std::optional<GURL> MaybeApplyQueryStringFilter(
    const std::optional<url::Origin>& request_initiator,
    const GURL& redirect_source_url,
    const GURL& request_url,
    const std::string& request_method,
    const bool internal_redirect) {
  if (!request_url.has_query()) {
    // Optimization:
    // If there are no query params then we have nothing to strip.
    return std::nullopt;
  }
  if (request_method != "GET") {
    return std::nullopt;
  }

  if (request_url.has_host() &&
      kExemptedHostnames.count(request_url.host()) == 1) {
    return std::nullopt;
  }

  if (redirect_source_url.is_valid()) {
    if (internal_redirect) {
      // Ignore internal redirects since we trigger them.
      return std::nullopt;
    }

    if (net::registry_controlled_domains::SameDomainOrHost(
            redirect_source_url, request_url,
            net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES)) {
      // Same-site redirects are exempted.
      return std::nullopt;
    }
  } else if (request_initiator.has_value() &&
             net::registry_controlled_domains::SameDomainOrHost(
                 request_url, *request_initiator,
                 net::registry_controlled_domains::
                     INCLUDE_PRIVATE_REGISTRIES)) {
    // Same-site requests are exempted.
    return std::nullopt;
  }

  if (!base::FeatureList::IsEnabled(
          query_filter::features::kQueryFilterComponent)) {
    return std::nullopt;
  }

  return ApplyQueryFilter(request_url);
}
}  // namespace query_filter

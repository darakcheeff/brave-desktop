/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/mcp/brave_mcp_tool_handler.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/functional/bind.h"
#include "base/json/json_writer.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "components/sessions/content/session_tab_helper.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/input/native_web_keyboard_event.h"
#include "third_party/blink/public/common/input/web_input_event.h"
#include "third_party/blink/public/common/input/web_mouse_event.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/window_open_disposition.h"
#include "ui/gfx/codec/jpeg_codec.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "url/gurl.h"

namespace brave_mcp {

namespace {

base::Value MakeTextContentResult(std::string text) {
  base::DictValue item;
  item.Set("type", "text");
  item.Set("text", std::move(text));

  base::ListValue content;
  content.Append(std::move(item));

  base::DictValue res;
  res.Set("content", std::move(content));
  return base::Value(std::move(res));
}

base::Value MakeImageContentResult(std::string base64_jpeg) {
  base::DictValue item;
  item.Set("type", "image");
  item.Set("data", std::move(base64_jpeg));
  item.Set("mimeType", "image/jpeg");

  base::ListValue content;
  content.Append(std::move(item));

  base::DictValue res;
  res.Set("content", std::move(content));
  return base::Value(std::move(res));
}

std::string JsQuoted(std::string_view s) {
  std::string out;
  base::JSONWriter::Write(base::Value(s), &out);
  return out;
}

}  // namespace

BraveMcpToolHandler::BraveMcpToolHandler(Profile* profile)
    : profile_(profile) {}

BraveMcpToolHandler::~BraveMcpToolHandler() = default;

BrowserWindowInterface* BraveMcpToolHandler::FindTargetBrowser() const {
  if (!profile_) {
    return nullptr;
  }
  BrowserWindowInterface* fallback = nullptr;
  for (BrowserWindowInterface* browser : GetAllBrowserWindowInterfaces()) {
    if (!browser || browser->GetProfile() != profile_) {
      continue;
    }
    if (browser->IsActive()) {
      return browser;
    }
    if (!fallback) {
      fallback = browser;
    }
  }
  return fallback;
}

content::WebContents* BraveMcpToolHandler::GetActiveWebContents() const {
  BrowserWindowInterface* browser = FindTargetBrowser();
  if (!browser || !browser->GetTabStripModel()) {
    return nullptr;
  }
  return browser->GetTabStripModel()->GetActiveWebContents();
}

base::DictValue BraveMcpToolHandler::GetStatus() const {
  base::DictValue status;
  int tab_count = 0;
  if (BrowserWindowInterface* browser = FindTargetBrowser()) {
    if (browser->GetTabStripModel()) {
      tab_count = browser->GetTabStripModel()->count();
    }
  }
  status.Set("tabs", tab_count);
  status.Set("has_active_tab", GetActiveWebContents() != nullptr);
  return status;
}

void BraveMcpToolHandler::ExecuteTool(
    const std::string& tool_name,
    base::DictValue arguments,
    BraveMcpServer::ToolResultCallback callback) {
  if (tool_name == "browser_navigate") {
    HandleNavigate(std::move(arguments), std::move(callback));
  } else if (tool_name == "browser_get_dom") {
    HandleGetDom(std::move(arguments), std::move(callback));
  } else if (tool_name == "browser_click") {
    HandleClick(std::move(arguments), std::move(callback));
  } else if (tool_name == "browser_type") {
    HandleType(std::move(arguments), std::move(callback));
  } else if (tool_name == "browser_screenshot") {
    HandleScreenshot(std::move(arguments), std::move(callback));
  } else if (tool_name == "browser_tab_management") {
    HandleTabManagement(std::move(arguments), std::move(callback));
  } else if (tool_name == "browser_evaluate_script") {
    HandleEvaluateScript(std::move(arguments), std::move(callback));
  } else {
    std::move(callback).Run(false, base::Value("Unknown tool: " + tool_name));
  }
}

void BraveMcpToolHandler::HandleNavigate(
    base::DictValue args,
    BraveMcpServer::ToolResultCallback callback) {
  const std::string* url_str = args.FindString("url");
  if (!url_str || url_str->empty()) {
    std::move(callback).Run(false, base::Value("Missing url"));
    return;
  }
  GURL url(*url_str);
  if (!url.is_valid()) {
    std::move(callback).Run(false, base::Value("Invalid URL"));
    return;
  }

  BrowserWindowInterface* browser = FindTargetBrowser();
  if (!browser) {
    std::move(callback).Run(false, base::Value("No active browser window"));
    return;
  }

  bool new_tab = args.FindBool("new_tab").value_or(false);
  if (new_tab) {
    content::WebContents* wc =
        browser->OpenGURL(url, WindowOpenDisposition::NEW_FOREGROUND_TAB);
    if (!wc) {
      std::move(callback).Run(false, base::Value("Failed to open new tab"));
      return;
    }
    std::move(callback).Run(
        true, MakeTextContentResult("Opened new tab: " + url.spec()));
    return;
  }

  content::WebContents* wc = GetActiveWebContents();
  if (!wc) {
    std::move(callback).Run(false, base::Value("No active tab"));
    return;
  }

  content::NavigationController::LoadURLParams params(url);
  wc->GetController().LoadURLWithParams(params);
  std::move(callback).Run(true,
                          MakeTextContentResult("Navigated to: " + url.spec()));
}

void BraveMcpToolHandler::HandleGetDom(
    base::DictValue args,
    BraveMcpServer::ToolResultCallback callback) {
  content::WebContents* wc = GetActiveWebContents();
  if (!wc || !wc->GetPrimaryMainFrame()) {
    std::move(callback).Run(false, base::Value("No active tab"));
    return;
  }

  std::string mode = "markdown";
  if (const std::string* m = args.FindString("mode")) {
    mode = *m;
  }
  std::string selector;
  if (const std::string* s = args.FindString("selector")) {
    selector = *s;
  }

  std::string script = base::ReplaceStringPlaceholders(
      R"JS((function(mode, selector) {
        const root = selector ? document.querySelector(selector) : document.body;
        if (!root) return '';
        if (mode === 'dom') return root.outerHTML;
        if (mode === 'text') return root.innerText || '';
        const lines = [];
        const walk = (el) => {
          if (!el) return;
          if (el.nodeType === Node.TEXT_NODE) {
            const t = el.textContent.trim();
            if (t) lines.push(t);
            return;
          }
          if (el.nodeType !== Node.ELEMENT_NODE) return;
          const tag = el.tagName.toLowerCase();
          if (tag === 'script' || tag === 'style' || tag === 'noscript') return;
          if (/^h[1-6]$/.test(tag)) {
            lines.push('#'.repeat(Number(tag[1])) + ' ' + (el.innerText || '').trim());
            return;
          }
          if (tag === 'a' && el.href) {
            lines.push('[' + ((el.innerText || el.href).trim()) + '](' + el.href + ')');
            return;
          }
          for (const child of el.childNodes) walk(child);
        };
        walk(root);
        return lines.join('\n');
      })($1, $2))JS",
      {JsQuoted(mode), JsQuoted(selector)}, nullptr);

  content::RenderFrameHost* rfh = wc->GetPrimaryMainFrame();
  rfh->AllowJavaScriptExecutionForTesting();
  rfh->ExecuteJavaScriptInIsolatedWorld(
      base::UTF8ToUTF16(script),
      base::BindOnce(
          [](BraveMcpServer::ToolResultCallback cb, base::Value result) {
            std::string out;
            if (result.is_string()) {
              out = result.GetString();
            } else {
              base::JSONWriter::Write(result, &out);
            }
            std::move(cb).Run(true, MakeTextContentResult(std::move(out)));
          },
          std::move(callback)),
      ISOLATED_WORLD_ID_BRAVE_INTERNAL);
}

void BraveMcpToolHandler::HandleClick(
    base::DictValue args,
    BraveMcpServer::ToolResultCallback callback) {
  content::WebContents* wc = GetActiveWebContents();
  if (!wc || !wc->GetPrimaryMainFrame()) {
    std::move(callback).Run(false, base::Value("No active tab"));
    return;
  }

  std::optional<double> x = args.FindDouble("x");
  std::optional<double> y = args.FindDouble("y");
  if (x.has_value() && y.has_value()) {
    DispatchMouseClick(wc, static_cast<float>(*x), static_cast<float>(*y),
                       std::move(callback));
    return;
  }

  const std::string* selector = args.FindString("selector");
  if (!selector || selector->empty()) {
    std::move(callback).Run(false,
                            base::Value("Provide either selector or (x, y)"));
    return;
  }

  std::string script = base::ReplaceStringPlaceholders(
      R"JS((function(sel) {
        const el = document.querySelector(sel);
        if (!el) return null;
        el.scrollIntoView({block: 'center', inline: 'center'});
        const r = el.getBoundingClientRect();
        return {x: r.left + r.width / 2, y: r.top + r.height / 2};
      })($1))JS",
      {JsQuoted(*selector)}, nullptr);

  content::RenderFrameHost* rfh = wc->GetPrimaryMainFrame();
  rfh->AllowJavaScriptExecutionForTesting();
  rfh->ExecuteJavaScriptInIsolatedWorld(
      base::UTF8ToUTF16(script),
      base::BindOnce(
          [](base::WeakPtr<BraveMcpToolHandler> handler,
             base::WeakPtr<content::WebContents> weak_wc,
             BraveMcpServer::ToolResultCallback cb, base::Value result) {
            if (!handler || !weak_wc) {
              std::move(cb).Run(false, base::Value("Tab closed"));
              return;
            }
            const base::DictValue* pt = result.GetIfDict();
            std::optional<double> rx = pt ? pt->FindDouble("x") : std::nullopt;
            std::optional<double> ry = pt ? pt->FindDouble("y") : std::nullopt;
            if (!rx || !ry) {
              std::move(cb).Run(false, base::Value("Element not found"));
              return;
            }
            handler->DispatchMouseClick(weak_wc.get(), static_cast<float>(*rx),
                                        static_cast<float>(*ry), std::move(cb));
          },
          weak_factory_.GetWeakPtr(), wc->GetWeakPtr(), std::move(callback)),
      ISOLATED_WORLD_ID_BRAVE_INTERNAL);
}

void BraveMcpToolHandler::DispatchMouseClick(
    content::WebContents* web_contents,
    float x,
    float y,
    BraveMcpServer::ToolResultCallback callback) {
  content::RenderWidgetHostView* view = web_contents->GetRenderWidgetHostView();
  content::RenderWidgetHost* host = view ? view->GetRenderWidgetHost() : nullptr;
  if (!host) {
    std::move(callback).Run(false, base::Value("RenderWidgetHost unavailable"));
    return;
  }

  auto make_event = [&](blink::WebInputEvent::Type type, int click_count) {
    blink::WebMouseEvent event(type, blink::WebInputEvent::kNoModifiers,
                               base::TimeTicks::Now());
    event.SetPositionInWidget(x, y);
    event.SetPositionInScreen(x, y);
    event.button = blink::WebMouseEvent::Button::kLeft;
    event.click_count = click_count;
    return event;
  };

  host->ForwardMouseEvent(
      make_event(blink::WebInputEvent::Type::kMouseMove, 0));
  host->ForwardMouseEvent(
      make_event(blink::WebInputEvent::Type::kMouseDown, 1));
  host->ForwardMouseEvent(
      make_event(blink::WebInputEvent::Type::kMouseUp, 1));

  std::move(callback).Run(true, MakeTextContentResult("Clicked"));
}

void BraveMcpToolHandler::HandleType(
    base::DictValue args,
    BraveMcpServer::ToolResultCallback callback) {
  content::WebContents* wc = GetActiveWebContents();
  if (!wc || !wc->GetPrimaryMainFrame()) {
    std::move(callback).Run(false, base::Value("No active tab"));
    return;
  }

  const std::string* text = args.FindString("text");
  if (!text) {
    std::move(callback).Run(false, base::Value("Missing text"));
    return;
  }
  int delay_ms = args.FindInt("delay_ms").value_or(50);
  delay_ms = std::clamp(delay_ms, 0, 1000);

  if (const std::string* selector = args.FindString("selector")) {
    if (!selector->empty()) {
      std::string focus_script = base::ReplaceStringPlaceholders(
          R"JS((function(sel) {
            const el = document.querySelector(sel);
            if (!el) return false;
            el.focus();
            return true;
          })($1))JS",
          {JsQuoted(*selector)}, nullptr);
      content::RenderFrameHost* rfh = wc->GetPrimaryMainFrame();
      rfh->AllowJavaScriptExecutionForTesting();
      rfh->ExecuteJavaScriptInIsolatedWorld(
          base::UTF8ToUTF16(focus_script),
          base::BindOnce(
              [](base::WeakPtr<BraveMcpToolHandler> handler,
                 base::WeakPtr<content::WebContents> weak_wc, std::string txt,
                 int delay, BraveMcpServer::ToolResultCallback cb,
                 base::Value result) {
                if (!handler || !weak_wc) {
                  std::move(cb).Run(false, base::Value("Tab closed"));
                  return;
                }
                if (!result.GetIfBool().value_or(false)) {
                  std::move(cb).Run(false, base::Value("Selector not found"));
                  return;
                }
                handler->TypeNextChar(weak_wc, std::move(txt), 0, delay,
                                      std::move(cb));
              },
              weak_factory_.GetWeakPtr(), wc->GetWeakPtr(), *text, delay_ms,
              std::move(callback)),
          ISOLATED_WORLD_ID_BRAVE_INTERNAL);
      return;
    }
  }

  TypeNextChar(wc->GetWeakPtr(), *text, 0, delay_ms, std::move(callback));
}

void BraveMcpToolHandler::TypeNextChar(
    base::WeakPtr<content::WebContents> web_contents,
    std::string text,
    size_t index,
    int delay_ms,
    BraveMcpServer::ToolResultCallback callback) {
  if (!web_contents) {
    std::move(callback).Run(false, base::Value("Tab closed"));
    return;
  }
  std::u16string utf16 = base::UTF8ToUTF16(text);
  if (index >= utf16.size()) {
    std::move(callback).Run(true, MakeTextContentResult("Typed text"));
    return;
  }

  content::RenderWidgetHostView* view = web_contents->GetRenderWidgetHostView();
  content::RenderWidgetHost* host = view ? view->GetRenderWidgetHost() : nullptr;
  if (!host) {
    std::move(callback).Run(false, base::Value("RenderWidgetHost unavailable"));
    return;
  }

  char16_t ch = utf16[index];
  content::NativeWebKeyboardEvent char_event(
      blink::WebInputEvent::Type::kChar, blink::WebInputEvent::kNoModifiers,
      base::TimeTicks::Now());
  char_event.text[0] = ch;
  char_event.unmodified_text[0] = ch;
  host->ForwardKeyboardEvent(char_event);

  base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&BraveMcpToolHandler::TypeNextChar,
                     weak_factory_.GetWeakPtr(), web_contents, std::move(text),
                     index + 1, delay_ms, std::move(callback)),
      base::Milliseconds(delay_ms));
}

void BraveMcpToolHandler::HandleScreenshot(
    base::DictValue args,
    BraveMcpServer::ToolResultCallback callback) {
  content::WebContents* wc = GetActiveWebContents();
  content::RenderWidgetHostView* view =
      wc ? wc->GetRenderWidgetHostView() : nullptr;
  if (!view) {
    std::move(callback).Run(false, base::Value("No active view to capture"));
    return;
  }

  int quality = std::clamp(args.FindInt("quality").value_or(80), 10, 100);
  view->CopyFromSurface(
      gfx::Rect(), gfx::Size(),
      base::BindOnce(
          [](int q, BraveMcpServer::ToolResultCallback cb,
             const content::CopyFromSurfaceResult& result) {
            if (!result.has_value() || result->bitmap.drawsNothing()) {
              std::move(cb).Run(false, base::Value("Screenshot capture failed"));
              return;
            }
            std::optional<std::vector<uint8_t>> encoded =
                gfx::JPEGCodec::Encode(result->bitmap, q);
            if (!encoded) {
              std::move(cb).Run(false, base::Value("JPEG encoding failed"));
              return;
            }
            std::move(cb).Run(
                true, MakeImageContentResult(base::Base64Encode(*encoded)));
          },
          quality, std::move(callback)));
}

void BraveMcpToolHandler::HandleTabManagement(
    base::DictValue args,
    BraveMcpServer::ToolResultCallback callback) {
  const std::string* action = args.FindString("action");
  if (!action) {
    std::move(callback).Run(false, base::Value("Missing action"));
    return;
  }

  BrowserWindowInterface* browser = FindTargetBrowser();
  if (!browser || !browser->GetTabStripModel()) {
    std::move(callback).Run(false, base::Value("No active browser window"));
    return;
  }
  TabStripModel* model = browser->GetTabStripModel();

  if (*action == "list") {
    base::ListValue tabs;
    int active_index = model->active_index();
    for (int i = 0; i < model->count(); ++i) {
      content::WebContents* wc = model->GetWebContentsAt(i);
      base::DictValue entry;
      entry.Set("tab_id", sessions::SessionTabHelper::IdForTab(wc).id());
      entry.Set("index", i);
      entry.Set("active", i == active_index);
      entry.Set("url", wc->GetLastCommittedURL().spec());
      entry.Set("title", base::UTF16ToUTF8(wc->GetTitle()));
      tabs.Append(std::move(entry));
    }
    std::string json;
    base::JSONWriter::Write(tabs, &json);
    std::move(callback).Run(true, MakeTextContentResult(std::move(json)));
    return;
  }

  if (*action == "new") {
    GURL url("about:blank");
    if (const std::string* u = args.FindString("url")) {
      if (GURL(*u).is_valid()) {
        url = GURL(*u);
      }
    }
    content::WebContents* wc =
        browser->OpenGURL(url, WindowOpenDisposition::NEW_FOREGROUND_TAB);
    if (!wc) {
      std::move(callback).Run(false, base::Value("Failed to create tab"));
      return;
    }
    std::move(callback).Run(
        true, MakeTextContentResult(
                  "Created tab id=" +
                  base::NumberToString(
                      sessions::SessionTabHelper::IdForTab(wc).id())));
    return;
  }

  std::optional<int> tab_id = args.FindInt("tab_id");
  if (!tab_id.has_value()) {
    std::move(callback).Run(false, base::Value("Missing tab_id"));
    return;
  }

  int target_index = -1;
  for (int i = 0; i < model->count(); ++i) {
    content::WebContents* wc = model->GetWebContentsAt(i);
    if (sessions::SessionTabHelper::IdForTab(wc).id() == *tab_id) {
      target_index = i;
      break;
    }
  }
  if (target_index < 0) {
    std::move(callback).Run(false, base::Value("Tab not found"));
    return;
  }

  if (*action == "switch") {
    model->ActivateTabAt(target_index);
    std::move(callback).Run(true, MakeTextContentResult("Switched tab"));
  } else if (*action == "close") {
    model->CloseWebContentsAt(target_index, TabCloseTypes::CLOSE_NONE);
    std::move(callback).Run(true, MakeTextContentResult("Closed tab"));
  } else {
    std::move(callback).Run(false, base::Value("Unsupported tab action"));
  }
}

void BraveMcpToolHandler::HandleEvaluateScript(
    base::DictValue args,
    BraveMcpServer::ToolResultCallback callback) {
  content::WebContents* wc = GetActiveWebContents();
  if (!wc || !wc->GetPrimaryMainFrame()) {
    std::move(callback).Run(false, base::Value("No active tab"));
    return;
  }
  const std::string* script = args.FindString("script");
  if (!script) {
    std::move(callback).Run(false, base::Value("Missing script"));
    return;
  }

  content::RenderFrameHost* rfh = wc->GetPrimaryMainFrame();
  rfh->AllowJavaScriptExecutionForTesting();
  rfh->ExecuteJavaScriptInIsolatedWorld(
      base::UTF8ToUTF16(*script),
      base::BindOnce(
          [](BraveMcpServer::ToolResultCallback cb, base::Value result) {
            std::string out;
            if (result.is_string()) {
              out = result.GetString();
            } else {
              base::JSONWriter::Write(result, &out);
            }
            std::move(cb).Run(true, MakeTextContentResult(std::move(out)));
          },
          std::move(callback)),
      ISOLATED_WORLD_ID_BRAVE_INTERNAL);
}

}  // namespace brave_mcp

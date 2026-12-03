#!/usr/bin/env python3
"""Idempotent patches for Chromium/Blink/V8 Stealth CDP & Anti-Debugger DevTools."""

import os
import re
import sys


def patch_file(path, marker, transform):
    if not os.path.isfile(path):
        print(f"[stealth] skip missing: {path}")
        return False
    with open(path, "r", encoding="utf-8") as f:
        content = f.read()
    if marker in content:
        print(f"[stealth] already patched: {path}")
        return True
    updated = transform(content)
    if updated == content:
        print(f"[stealth] pattern not found in: {path}")
        return False
    with open(path, "w", encoding="utf-8") as f:
        f.write(updated)
    print(f"[stealth] patched: {path}")
    return True


def patch_navigator_webdriver(src_root):
    candidates = [
        "third_party/blink/renderer/core/frame/navigator_automation_information.cc",
        "third_party/blink/renderer/core/frame/navigator.cc",
    ]
    marker = "/* BRAVE_STEALTH_WEBDRIVER */"

    def transform(content):
        pat = r"(bool\s+Navigator(?:AutomationInformation)?::webdriver\s*\(\)\s*const\s*\{)"
        rep = (
            r"\1\n"
            f"  {marker}\n"
            '  if (!base::CommandLine::ForCurrentProcess()->HasSwitch("disable-brave-stealth-cdp")) {\n'
            "    return false;\n"
            "  }"
        )
        out = re.sub(pat, rep, content, count=1)
        if out != content and '#include "base/command_line.h"' not in out:
            out = '#include "base/command_line.h"\n' + out
        return out

    for rel in candidates:
        p = os.path.join(src_root, rel)
        if os.path.isfile(p) and patch_file(p, marker, transform):
            break


def patch_headless_ua(src_root):
    candidates = [
        "components/embedder_support/user_agent_utils.cc",
        "headless/lib/browser/headless_content_browser_client.cc",
    ]
    marker = "/* BRAVE_STEALTH_HEADLESS_UA */"

    def transform(content):
        if "HeadlessChrome" not in content:
            return content
        return content.replace(
            "HeadlessChrome",
            f"Chrome /* {marker} */",
        )

    for rel in candidates:
        p = os.path.join(src_root, rel)
        if os.path.isfile(p):
            patch_file(p, marker, transform)


def patch_v8_debugger_agent(src_root):
    p = os.path.join(src_root, "v8/src/inspector/v8-debugger.cc")
    marker = "/* BRAVE_ANTI_DEBUGGER_V2 */"

    def transform(content):
        pat = (
            r"(void\s+V8Debugger::handleProgramBreak\s*\("
            r"[^)]*std::vector<v8::debug::BreakpointId>&\s+(\w+)"
            r"[^)]*v8::debug::BreakReasons\s+(\w+)[^)]*\)\s*\{)"
        )
        rep = (
            r"\1\n"
            f"  {marker}\n"
            r'  if (\3.contains(v8::debug::BreakReason::kDebuggerStatement) &&' "\n"
            r"      \2.empty() &&" "\n"
            '      !std::getenv("BRAVE_DEVTOOLS_ALLOW_PAGE_DEBUGGER")) {\n'
            "    return;\n"
            "  }"
        )
        out = re.sub(pat, rep, content, count=1)
        if out != content and "#include <cstdlib>" not in out:
            out = "#include <cstdlib>\n" + out
        return out

    patch_file(p, marker, transform)


def patch_extension_updater(src_root):
    p = os.path.join(src_root, "chrome/browser/extensions/updater/extension_updater.cc")
    marker = "/* BRAVE_EXTENSION_PINNING */"

    def transform(content):
        pat = r"(void\s+ExtensionUpdater::CheckNow\s*\([^)]*\)\s*\{)"
        rep = (
            r"\1\n"
            f"  {marker}\n"
            "  if (PrefService* brave_prefs = profile_ ? profile_->GetPrefs() : nullptr) {\n"
            "    if (params.ids.empty()) {\n"
            "      const base::ListValue& pinned_list =\n"
            "          brave_prefs->GetList(extensions::features::kBravePinnedExtensionsList);\n"
            "      if (!pinned_list.empty()) {\n"
            "        if (ExtensionRegistry* reg = ExtensionRegistry::Get(profile_)) {\n"
            "          const ExtensionSet installed = reg->GenerateInstalledExtensionsSet();\n"
            "          for (const auto& ext : installed) {\n"
            "            if (!extensions::features::IsExtensionPinned(brave_prefs, ext->id())) {\n"
            "              params.ids.push_back(ext->id());\n"
            "            }\n"
            "          }\n"
            "          if (params.ids.empty()) {\n"
            "            if (params.callback) {\n"
            "              std::move(params.callback).Run();\n"
            "            }\n"
            "            return;\n"
            "          }\n"
            "        }\n"
            "      }\n"
            "    } else {\n"
            "      std::erase_if(params.ids, [brave_prefs](const std::string& id) {\n"
            "        return extensions::features::IsExtensionPinned(brave_prefs, id);\n"
            "      });\n"
            "      if (params.ids.empty()) {\n"
            "        if (params.callback) {\n"
            "          std::move(params.callback).Run();\n"
            "        }\n"
            "        return;\n"
            "      }\n"
            "    }\n"
            "  }"
        )
        return re.sub(pat, rep, content, count=1)

    patch_file(p, marker, transform)


def main():
    src_root = sys.argv[1] if len(sys.argv) > 1 else "."
    patch_navigator_webdriver(src_root)
    patch_headless_ua(src_root)
    patch_v8_debugger_agent(src_root)
    patch_extension_updater(src_root)


if __name__ == "__main__":
    main()

// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// you can obtain one at https://mozilla.org/MPL/2.0/.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_input/cr_input.js';
import '../controls/settings_toggle_button.js';
import '../settings_page/settings_section.js';
import '../settings_shared.css.js';

import {PolymerElement} from 'chrome://resources/polymer/v3_0/polymer/polymer_bundled.min.js';
import {I18nMixin} from 'chrome://resources/cr_elements/i18n_mixin.js';
import {getTemplate} from './brave_ai_automation_page.html.js';

const PREF_MCP_ENABLED = 'brave.ai_automation.mcp_enabled';
const PREF_MCP_PORT = 'brave.ai_automation.mcp_port';
const PREF_MCP_TOKEN = 'brave.ai_automation.mcp_token';
const PREF_STEALTH_CDP = 'brave.ai_automation.stealth_cdp_enabled';
const PREF_IGNORE_DEBUGGER = 'brave.devtools.ignore_page_debugger';

const SettingsBraveAiAutomationPageBase = I18nMixin(PolymerElement);

export class SettingsBraveAiAutomationPageElement extends
    SettingsBraveAiAutomationPageBase {
  static get is() {
    return 'settings-brave-ai-automation-page';
  }

  static get template() {
    return getTemplate();
  }

  static get properties() {
    return {
      mcpEnabled_: {type: Boolean, value: false},
      mcpPort_: {type: String, value: '8765'},
      mcpToken_: {type: String, value: ''},
      stealthCdpEnabled_: {type: Boolean, value: true},
      ignoreDebuggerEnabled_: {type: Boolean, value: true},
      copiedStatus_: {type: String, value: ''},
    };
  }

  private declare mcpEnabled_: boolean;
  private declare mcpPort_: string;
  private declare mcpToken_: string;
  private declare stealthCdpEnabled_: boolean;
  private declare ignoreDebuggerEnabled_: boolean;
  private declare copiedStatus_: string;

  override connectedCallback() {
    super.connectedCallback();
    this.loadPrefs_();
  }

  private async loadPrefs_() {
    if (!chrome?.settingsPrivate?.getPref) {
      return;
    }
    const [mcpEnabled, mcpPort, mcpToken, stealthCdp, ignoreDebugger] =
        await Promise.all([
          chrome.settingsPrivate.getPref(PREF_MCP_ENABLED),
          chrome.settingsPrivate.getPref(PREF_MCP_PORT),
          chrome.settingsPrivate.getPref(PREF_MCP_TOKEN),
          chrome.settingsPrivate.getPref(PREF_STEALTH_CDP),
          chrome.settingsPrivate.getPref(PREF_IGNORE_DEBUGGER),
        ]);
    if (mcpEnabled) this.mcpEnabled_ = Boolean(mcpEnabled.value);
    if (mcpPort) this.mcpPort_ = String(mcpPort.value);
    if (mcpToken) this.mcpToken_ = String(mcpToken.value || '');
    if (stealthCdp) this.stealthCdpEnabled_ = Boolean(stealthCdp.value);
    if (ignoreDebugger) {
      this.ignoreDebuggerEnabled_ = Boolean(ignoreDebugger.value);
    }
  }

  private onMcpEnabledChanged_(e: CustomEvent<boolean>) {
    const val = Boolean(e.detail);
    this.mcpEnabled_ = val;
    chrome.settingsPrivate?.setPref(PREF_MCP_ENABLED, val);
  }

  private onMcpPortChanged_() {
    const parsed = Math.min(65535, Math.max(1024, Number(this.mcpPort_) || 8765));
    this.mcpPort_ = String(parsed);
    chrome.settingsPrivate?.setPref(PREF_MCP_PORT, parsed);
  }

  private onRegenerateToken_() {
    const token = crypto.randomUUID();
    this.mcpToken_ = token;
    chrome.settingsPrivate?.setPref(PREF_MCP_TOKEN, token);
  }

  private async onCopyClaudeConfig_() {
    const port = Number(this.mcpPort_) || 8765;
    const config = {
      mcpServers: {
        'brave-desktop': {
          url: `http://127.0.0.1:${port}/mcp`,
          headers: {
            Authorization: `Bearer ${this.mcpToken_}`,
          },
        },
      },
    };
    try {
      await navigator.clipboard.writeText(JSON.stringify(config, null, 2));
      this.copiedStatus_ = this.i18n('braveAiAutomationCopied');
      setTimeout(() => {
        this.copiedStatus_ = '';
      }, 2500);
    } catch {
      this.copiedStatus_ = '';
    }
  }

  private onStealthCdpChanged_(e: CustomEvent<boolean>) {
    const val = Boolean(e.detail);
    this.stealthCdpEnabled_ = val;
    chrome.settingsPrivate?.setPref(PREF_STEALTH_CDP, val);
  }

  private onIgnoreDebuggerChanged_(e: CustomEvent<boolean>) {
    const val = Boolean(e.detail);
    this.ignoreDebuggerEnabled_ = val;
    chrome.settingsPrivate?.setPref(PREF_IGNORE_DEBUGGER, val);
  }
}

customElements.define(
    SettingsBraveAiAutomationPageElement.is,
    SettingsBraveAiAutomationPageElement);

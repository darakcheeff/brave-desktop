// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// you can obtain one at https://mozilla.org/MPL/2.0/.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_input/cr_input.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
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
const PREF_UA_PRESET = 'brave.profile.user_agent_preset';
const PREF_UA_CUSTOM = 'brave.profile.user_agent_custom';

const TOGGLE_PREF_MAP: Record<string, string> = {
  mcpEnabled_: PREF_MCP_ENABLED,
  stealthCdp_: PREF_STEALTH_CDP,
  ignoreDebugger_: PREF_IGNORE_DEBUGGER,
};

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
      stealthCdp_: {type: Boolean, value: true},
      ignoreDebugger_: {type: Boolean, value: false},
      uaPreset_: {type: String, value: 'default'},
      uaCustom_: {type: String, value: ''},
      copiedStatus_: {type: String, value: ''},
    };
  }

  private declare mcpEnabled_: boolean;
  private declare mcpPort_: string;
  private declare mcpToken_: string;
  private declare stealthCdp_: boolean;
  private declare ignoreDebugger_: boolean;
  private declare uaPreset_: string;
  private declare uaCustom_: string;
  private declare copiedStatus_: string;

  override connectedCallback() {
    super.connectedCallback();
    this.loadPrefs_();
  }

  private async loadPrefs_() {
    if (!chrome?.settingsPrivate?.getPref) {
      return;
    }
    const [
      mcpEnabled,
      mcpPort,
      mcpToken,
      stealthCdp,
      ignoreDebugger,
      uaPreset,
      uaCustom,
    ] = await Promise.all([
      chrome.settingsPrivate.getPref(PREF_MCP_ENABLED),
      chrome.settingsPrivate.getPref(PREF_MCP_PORT),
      chrome.settingsPrivate.getPref(PREF_MCP_TOKEN),
      chrome.settingsPrivate.getPref(PREF_STEALTH_CDP),
      chrome.settingsPrivate.getPref(PREF_IGNORE_DEBUGGER),
      chrome.settingsPrivate.getPref(PREF_UA_PRESET),
      chrome.settingsPrivate.getPref(PREF_UA_CUSTOM),
    ]);
    if (mcpEnabled) this.mcpEnabled_ = Boolean(mcpEnabled.value);
    if (mcpPort) this.mcpPort_ = String(mcpPort.value);
    if (mcpToken) this.mcpToken_ = String(mcpToken.value || '');
    if (stealthCdp) this.stealthCdp_ = Boolean(stealthCdp.value);
    if (ignoreDebugger) this.ignoreDebugger_ = Boolean(ignoreDebugger.value);
    if (uaPreset) this.uaPreset_ = String(uaPreset.value || 'default');
    if (uaCustom) this.uaCustom_ = String(uaCustom.value || '');
  }

  private isCustomUa_(preset: string): boolean {
    return preset === 'custom';
  }

  private onUaPresetChanged_(e: Event) {
    const select = e.currentTarget as HTMLSelectElement;
    this.uaPreset_ = select.value || 'default';
    chrome.settingsPrivate?.setPref(PREF_UA_PRESET, this.uaPreset_);
  }

  private onUaCustomChanged_() {
    chrome.settingsPrivate?.setPref(PREF_UA_CUSTOM, this.uaCustom_.trim());
  }

  private onToggleChanged_(e: Event) {
    const target = e.currentTarget as HTMLElement & {checked: boolean};
    const prop = target.dataset['prop'];
    const prefKey = prop ? TOGGLE_PREF_MAP[prop] : undefined;
    if (!prop || !prefKey) {
      return;
    }
    const checked = target.checked;
    (this as unknown as Record<string, boolean>)[prop] = checked;
    chrome.settingsPrivate?.setPref(prefKey, checked);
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
}

customElements.define(
    SettingsBraveAiAutomationPageElement.is,
    SettingsBraveAiAutomationPageElement);

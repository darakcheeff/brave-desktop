/* Copyright (c) 2022 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import './components/brave_adblock_editor.js'
import './components/brave_adblock_scriptlet_list.js'
import './components/brave_adblock_subscribe_dropdown.js'

import {PrefServiceObserverMixin} from '/shared/settings/prefs2/pref_service_observer_mixin.js'
import {I18nMixin} from 'chrome://resources/cr_elements/i18n_mixin.js'
import type {
  DomRepeatEvent
} from 'chrome://resources/polymer/v3_0/polymer/polymer_bundled.min.js'
import {
  PolymerElement
} from 'chrome://resources/polymer/v3_0/polymer/polymer_bundled.min.js'

import {BaseMixin} from '../base_mixin.js'

import {
  BlockLogEntry,
  BraveAdblockBrowserProxy,
  BraveAdblockBrowserProxyImpl,
  FilterList,
  Scriptlet,
  SubscriptionInfo
} from './brave_adblock_browser_proxy.js'

import {SettingsViewMixin} from '../settings_page/settings_view_mixin.js';

import {getTemplate} from './brave_adblock_subpage.html.js'

import {loadTimeData} from '../i18n_setup.js'

const AdBlockSubpageBase = SettingsViewMixin(
  PrefServiceObserverMixin(I18nMixin(BaseMixin(PolymerElement))))

class AdBlockSubpage extends AdBlockSubpageBase {
  static get is() {
    return 'adblock-subpage'
  }

  static get template() {
    return getTemplate()
  }

  static get properties() {
    return {
      filterList_: Array,
      subscriptionList_: Array,
      customFilters_: String,
      subscribeUrl_: String,
      listsUpdatingState_: String,
      hasListExpanded_: {
        type: Boolean,
        value: false
      },
      shouldShowCustomFilters_: Boolean,
      shouldShowCustomScriptlets_: Boolean,
      customScriptlets_: Array,
      developerModePref_: Object,
      customQueryParams_: {
        type: String,
        value: ''
      },
      queryParamsStatus_: {
        type: String,
        value: ''
      },
      userScriptStatus_: {
        type: String,
        value: ''
      },
      blockLog_: {
        type: Array,
        value: () => []
      },
      blockLogFilter_: {
        type: String,
        value: ''
      },
      showBlockLog_: {
        type: Boolean,
        value: false
      }
    }
  }

  static get observers() {
    return [
      'updateState_(developerModePref_.value, customFilters_, customScriptlets_)'
    ]
  }

  private declare filterList_: FilterList[]
  private declare subscriptionList_: SubscriptionInfo[]
  private declare customFilters_: string
  private declare subscribeUrl_: string
  private declare listsUpdatingState_: string
  private declare hasListExpanded_: boolean
  private declare shouldShowCustomFilters_: boolean
  private declare shouldShowCustomScriptlets_: boolean
  private declare customScriptlets_: Scriptlet[]
  private declare developerModePref_: chrome.settingsPrivate.PrefObject<boolean>
  private declare customQueryParams_: string
  private declare queryParamsStatus_: string
  private declare userScriptStatus_: string
  private declare blockLog_: BlockLogEntry[]
  private declare blockLogFilter_: string
  private declare showBlockLog_: boolean

  private browserProxy_: BraveAdblockBrowserProxy =
    BraveAdblockBrowserProxyImpl.getInstance()

  override connectedCallback() {
    super.connectedCallback()

    this.mirrorPref('brave.ad_block.developer_mode', 'developerModePref_')
  }

  override ready() {
    super.ready()

    this.listsUpdatingState_ = ''

    this.browserProxy_.getRegionalLists().then(value => {
      this.filterList_ = value
    })

    this.browserProxy_.getListSubscriptions().then(value => {
      this.subscriptionList_ = value
    })

    this.browserProxy_.getCustomFilters().then(value => {
      this.customFilters_ = value
    })

    this.browserProxy_.getCustomScriptlets().then((value: Scriptlet[]) => {
      this.customScriptlets_ = value
    })

    this.browserProxy_.getCustomQueryParams().then((value: string) => {
      this.customQueryParams_ = value || ''
    })

    this.browserProxy_.addWebUiListener(
      'brave_adblock.onGetListSubscriptions', (value: SubscriptionInfo[]) => {
        this.subscriptionList_ = value
    })
    this.browserProxy_.addWebUiListener(
      'brave_adblock.onCustomFiltersChanged',
      (value: string) => {
        this.customFilters_ = value
      }
    )
    this.browserProxy_.addWebUiListener(
      'brave_adblock.onCustomResourcesChanged',
      () => {
        this.browserProxy_.getCustomScriptlets().then((value: Scriptlet[]) => {
          this.customScriptlets_ = value
        })
      },
    )
  }

  private updateState_(
    devMode: boolean,
    customFilters: string,
    customScriptlets: Scriptlet[]
  ) {
    this.shouldShowCustomScriptlets_ =
      devMode !== undefined &&
      customScriptlets !== undefined &&
      (customScriptlets.length > 0 || devMode)

    this.shouldShowCustomFilters_ =
      devMode !== undefined &&
      customFilters !== undefined &&
      (customFilters.trim().length > 0 || devMode)
  }

  private handleShowList_() {
    if (!this.hasListExpanded_) {
      this.hasListExpanded_ = true
    }
  }

  private handleUpdateLists_() {
    if (this.listsUpdatingState_ === 'updating') {
      return
    }

    this.listsUpdatingState_ = 'updating'

    this.browserProxy_.updateFilterLists().then(() => {
      this.listsUpdatingState_ = 'updated'
    }, () => {
      this.listsUpdatingState_ = 'failed'
    })
  }

  private searchListBy_(title: string) {
    if (!title) {
      this.hasListExpanded_ = false
      return null
    }

    return (item: FilterList) => {
      this.hasListExpanded_ = true
      title = title.toLowerCase()
      return (item.title?.toLowerCase().includes(title) ||
              item.desc?.toLowerCase().includes(title))
    }
  }

  private handleFilterListItemToggle_(e: DomRepeatEvent<FilterList>) {
    const filterList = e.model.item
    this.browserProxy_.enableFilterList(filterList.uuid, filterList.enabled)
  }

  private handleSubscribeUrlItemItemToggle_(
    e: DomRepeatEvent<SubscriptionInfo>)
  {
    const subscriptionInfo = e.model.item
    this.browserProxy_.setSubscriptionEnabled(
      subscriptionInfo.subscription_url, subscriptionInfo.enabled)
  }

  private onKeyUp_(e: KeyboardEvent) {
    if (e.keyCode === 13) {
      this.handleSubmitUrl_()
    }
  }

  private handleSubmitUrl_() {
    const url = this.subscribeUrl_.trim()
    if (!url) return

    this.browserProxy_.addSubscription(url)
    this.subscribeUrl_ = ''
  }

  private handleSave_(e: CustomEvent) {
    const value = e.detail.value
    this.browserProxy_.updateCustomFilters(value)
  }

  private handleUpdateSubscription_(
    e: Event&{model: {item: SubscriptionInfo}})
  {
    this.browserProxy_.updateSubscription(e.model.item.subscription_url)
  }

  private handleDeleteSubscription_(
    e: Event&{model: {item: SubscriptionInfo}})
  {
    this.browserProxy_.deleteSubscription(e.model.item.subscription_url)
  }

  private handleViewSubscription_(
    e: Event&{model: {item: SubscriptionInfo}})
  {
    this.browserProxy_.viewSubscription(e.model.item.subscription_url)
  }

  private getStringHtml_(id: string, link: string) {
    return this.i18nAdvanced(id, { substitutions: [ link ]})
  }

  private isEqual_(lhs: unknown, rhs: unknown) {
    return lhs === rhs
  }

  private isFailedUpdate_(item: SubscriptionInfo) {
    return item.last_successful_update_attempt !== 0 &&
           item.last_successful_update_attempt !== item.last_update_attempt
  }

  private isLastAttemptFailed_(item: SubscriptionInfo) {
    return item.last_successful_update_attempt !== 0 &&
           item.last_successful_update_attempt === item.last_update_attempt
  }

  private handleSaveQueryParams_() {
    this.browserProxy_.setCustomQueryParams(this.customQueryParams_ || '')
    this.queryParamsStatus_ = 'Saved'
    setTimeout(() => {
      this.queryParamsStatus_ = ''
    }, 2500)
  }

  private handleImportUserScriptFile_(e: Event) {
    const input = e.target as HTMLInputElement
    const file = input.files && input.files[0]
    if (!file) {
      return
    }
    const reader = new FileReader()
    reader.onload = () => {
      const text = String(reader.result || '')
      const metaMatch = text.match(
        /\/\/\s*==UserScript==([\s\S]*?)\/\/\s*==\/UserScript==/i)
      let name = file.name.replace(/\.user\.js$/i, '').replace(/\.js$/i, '')
      const domains: string[] = []
      if (metaMatch) {
        const lines = metaMatch[1].split(/\r?\n/)
        for (const line of lines) {
          const nm = line.match(/^\s*\/\/\s*@name\s+(.+)$/i)
          if (nm && nm[1].trim()) {
            name = nm[1].trim()
          }
          const mm = line.match(/^\s*\/\/\s*@(?:match|include)\s+(.+)$/i)
          if (mm && mm[1].trim()) {
            const pattern = mm[1].trim()
            if (pattern === '*' || pattern === '*://*/*' ||
                pattern === 'http://*/*' || pattern === 'https://*/*') {
              domains.push('*')
            } else {
              const hostMatch = pattern.match(
                /^(?:https?|\*):\/\/(?:\*\.)?([^/:*]+)/i)
              if (hostMatch && hostMatch[1]) {
                domains.push(hostMatch[1].toLowerCase())
              }
            }
          }
        }
      }
      const slugBase = name.toLowerCase()
        .replace(/[^a-z0-9_-]+/g, '-')
        .replace(/^-+|-+$/g, '') || 'script'
      const scriptletToken = slugBase.startsWith('user-')
        ? slugBase
        : 'user-' + slugBase
      const uniqueDomains = Array.from(new Set(domains))
      const rules = uniqueDomains.length === 0 || uniqueDomains.includes('*')
        ? `*##+js(${scriptletToken})`
        : uniqueDomains.map(d => `${d}##+js(${scriptletToken})`).join('\n')
      const body = text.replace(
        /\/\/\s*==UserScript==[\s\S]*?\/\/\s*==\/UserScript==/i, '').trim()

      this.browserProxy_.importUserScript(scriptletToken, body, rules)
        .then((res) => {
          if (res && res.ok) {
            this.userScriptStatus_ =
              `Imported ${res.name} (${uniqueDomains.length || 1} rule(s))`
            this.browserProxy_.getCustomScriptlets().then((v: Scriptlet[]) => {
              this.customScriptlets_ = v
            })
            this.browserProxy_.getCustomFilters().then((v: string) => {
              this.customFilters_ = v
            })
          } else {
            this.userScriptStatus_ =
              `Import failed (code ${res ? res.code : '?'})`
          }
        })
    }
    reader.readAsText(file)
    input.value = ''
  }

  private handleToggleBlockLog_() {
    this.showBlockLog_ = !this.showBlockLog_
    if (this.showBlockLog_) {
      this.handleRefreshBlockLog_()
    }
  }

  private handleRefreshBlockLog_() {
    this.browserProxy_.getBlockLog().then((entries: BlockLogEntry[]) => {
      this.blockLog_ = (entries || []).slice().reverse()
    })
  }

  private handleClearBlockLog_() {
    this.browserProxy_.clearBlockLog()
    this.blockLog_ = []
  }

  private filterBlockLog_(query: string) {
    if (!query || !query.trim()) {
      return null
    }
    const q = query.trim().toLowerCase()
    return (entry: BlockLogEntry) => {
      return (entry.url || '').toLowerCase().includes(q) ||
             (entry.tab_host || '').toLowerCase().includes(q) ||
             (entry.rule || '').toLowerCase().includes(q) ||
             (entry.resource_type || '').toLowerCase().includes(q)
    }
  }

  private formatLogTime_(ts: number) {
    if (!ts) return ''
    try {
      return new Date(ts).toLocaleTimeString()
    } catch {
      return ''
    }
  }
}

customElements.define(AdBlockSubpage.is, AdBlockSubpage)

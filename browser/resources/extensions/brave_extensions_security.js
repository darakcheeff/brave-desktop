// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

const AUTO_UPDATE_PREF = 'brave.extensions.auto_update_enabled';
const PINNED_LIST_PREF = 'brave.extensions.pinned_list';

const state = {
  autoUpdateEnabled: false,
  pinnedSet: new Set(),
};

function getPref(key) {
  return new Promise((resolve) => {
    if (!chrome?.settingsPrivate?.getPref) {
      resolve(null);
      return;
    }
    chrome.settingsPrivate.getPref(key, (pref) => {
      resolve(pref ? pref.value : null);
    });
  });
}

function setPref(key, value) {
  return new Promise((resolve) => {
    if (!chrome?.settingsPrivate?.setPref) {
      resolve(false);
      return;
    }
    chrome.settingsPrivate.setPref(key, value, '', (ok) => resolve(ok));
  });
}

async function loadState() {
  const [autoUpdate, pinnedList] = await Promise.all([
    getPref(AUTO_UPDATE_PREF),
    getPref(PINNED_LIST_PREF),
  ]);
  state.autoUpdateEnabled = Boolean(autoUpdate);
  state.pinnedSet = new Set(Array.isArray(pinnedList) ? pinnedList : []);
  syncAllControls();
}

function injectAutoUpdateToggle() {
  const manager = document.querySelector('extensions-manager');
  const toolbar = manager?.shadowRoot?.querySelector('extensions-toolbar');
  const root = toolbar?.shadowRoot;
  if (!root || root.getElementById('braveAutoUpdateWrapper')) {
    return;
  }

  const devModeToggle = root.getElementById('devMode');
  const container = devModeToggle?.parentElement;
  if (!container) {
    return;
  }

  const wrapper = document.createElement('div');
  wrapper.id = 'braveAutoUpdateWrapper';
  wrapper.style.display = 'inline-flex';
  wrapper.style.alignItems = 'center';
  wrapper.style.gap = '8px';
  wrapper.style.marginInlineStart = '16px';

  const label = document.createElement('span');
  label.textContent = 'Автообновление расширений';
  label.style.fontSize = '13px';
  label.style.color = 'var(--cr-secondary-text-color, inherit)';

  const toggle = document.createElement('cr-toggle');
  toggle.id = 'braveAutoUpdateToggle';
  toggle.checked = state.autoUpdateEnabled;
  toggle.setAttribute('aria-label', 'Автообновление расширений');
  toggle.addEventListener('change', async (e) => {
    const enabled = Boolean(e.target.checked);
    state.autoUpdateEnabled = enabled;
    await setPref(AUTO_UPDATE_PREF, enabled);
  });

  wrapper.appendChild(label);
  wrapper.appendChild(toggle);
  container.appendChild(wrapper);
}

function injectItemPinToggle(itemEl) {
  const root = itemEl?.shadowRoot;
  if (!root || root.getElementById('braveVersionPinRow')) {
    return;
  }

  const extId = itemEl.data?.id || itemEl.getAttribute('id');
  if (!extId) {
    return;
  }

  const anchor =
      root.getElementById('enableToggle')?.closest('.layout, #button-strip') ||
      root.querySelector('#card');
  if (!anchor || !anchor.parentElement) {
    return;
  }

  const row = document.createElement('div');
  row.id = 'braveVersionPinRow';
  row.style.display = 'flex';
  row.style.alignItems = 'center';
  row.style.justifyContent = 'space-between';
  row.style.padding = '8px 16px';
  row.style.borderTop = '1px solid var(--cr-separator-color, rgba(128,128,128,0.2))';
  row.style.gap = '12px';

  const textBox = document.createElement('div');
  textBox.style.display = 'flex';
  textBox.style.flexDirection = 'column';

  const title = document.createElement('div');
  title.textContent = 'Заблокировать версию (Запрет обновления)';
  title.style.fontSize = '13px';
  title.style.fontWeight = '500';

  const desc = document.createElement('div');
  desc.textContent =
      'Защита от компрометации аккаунта разработчика и нежелательных изменений';
  desc.style.fontSize = '11px';
  desc.style.opacity = '0.75';

  textBox.appendChild(title);
  textBox.appendChild(desc);

  const toggle = document.createElement('cr-toggle');
  toggle.id = 'versionPinToggle';
  toggle.checked = state.pinnedSet.has(extId);
  toggle.setAttribute('aria-label', title.textContent);
  toggle.addEventListener('change', async (e) => {
    const pinned = Boolean(e.target.checked);
    if (pinned) {
      state.pinnedSet.add(extId);
    } else {
      state.pinnedSet.delete(extId);
    }
    await setPref(PINNED_LIST_PREF, Array.from(state.pinnedSet));
  });

  row.appendChild(textBox);
  row.appendChild(toggle);
  anchor.parentElement.insertBefore(row, anchor.nextSibling);
}

function scanAndInject() {
  injectAutoUpdateToggle();
  const manager = document.querySelector('extensions-manager');
  const itemList = manager?.shadowRoot?.querySelector('extensions-item-list');
  const items = itemList?.shadowRoot?.querySelectorAll('extensions-item') || [];
  items.forEach((item) => injectItemPinToggle(item));
}

function syncAllControls() {
  const manager = document.querySelector('extensions-manager');
  const toolbar = manager?.shadowRoot?.querySelector('extensions-toolbar');
  const autoToggle = toolbar?.shadowRoot?.getElementById('braveAutoUpdateToggle');
  if (autoToggle) {
    autoToggle.checked = state.autoUpdateEnabled;
  }

  const itemList = manager?.shadowRoot?.querySelector('extensions-item-list');
  const items = itemList?.shadowRoot?.querySelectorAll('extensions-item') || [];
  items.forEach((item) => {
    const extId = item.data?.id || item.getAttribute('id');
    const pinToggle = item.shadowRoot?.getElementById('versionPinToggle');
    if (pinToggle && extId) {
      pinToggle.checked = state.pinnedSet.has(extId);
    }
  });
}

function startObserver() {
  scanAndInject();
  const observer = new MutationObserver(() => scanAndInject());
  observer.observe(document.body, {childList: true, subtree: true});
  setInterval(scanAndInject, 1000);
}

if (chrome?.settingsPrivate?.onPrefsChanged) {
  chrome.settingsPrivate.onPrefsChanged.addListener((prefs) => {
    for (const pref of prefs) {
      if (pref.key === AUTO_UPDATE_PREF) {
        state.autoUpdateEnabled = Boolean(pref.value);
      } else if (pref.key === PINNED_LIST_PREF) {
        state.pinnedSet = new Set(Array.isArray(pref.value) ? pref.value : []);
      }
    }
    syncAllControls();
  });
}

if (document.readyState === 'loading') {
  document.addEventListener('DOMContentLoaded', () => {
    loadState();
    startObserver();
  });
} else {
  loadState();
  startObserver();
}

![Brave Browser](./docs/images/brave.svg)

# Brave Desktop Custom (`custom-desktop`)

Кастомная сборка **Brave для Desktop (Linux x64 / Windows x64)** на базе `brave-core` (`v1.100.59` / Chromium `158.0.8127.92`), унифицированная с [Brave Android Custom](https://github.com/darakcheeff/brave-core/tree/custom-android) и очищенная от телеметрии, навязчивого онбординга и лишних модулей (Wallet, Rewards, Ads, VPN, Brave Origin).

> **Визуальное отличие:** иконка приложения перекрашена из оранжевого в **изумрудно-зелёный** (`product_logo_*.png`), чтобы легко отличать кастомную сборку от официального Brave.

---

## Основные возможности

### 1. Brave Leo AI: без баннеров, с синхронизацией и массовым удалением
- Модель `Automatic` работает без предварительного принятия соглашений; удалены opt-in, предупреждения о хранении истории и премиум-баннеры (`BuildState()` унифицирован с Android).
- **Полная двусторонняя синхронизация (`AI_CHAT_CONVERSATION`)** через Brave Sync между Desktop ↔ Desktop и Desktop ↔ Android (`AIChatSyncBridge`, живое обновление истории в `chrome://leo-ai/` без перезапуска).
- **Массовое удаление диалогов** в боковой истории `chrome://leo-ai/` (кнопка **Select** → выбор нужных чатов / **All** → **Delete**).

### 2. Синхронизация Brave Shields и контейнеров вкладок
- **Brave Shields (`ShieldsSyncBridge`):** полная синхронизация между Desktop и Android через Brave Sync — пользовательские фильтры (`custom_filters`), подписки (`subscriptions`) и посайтовые настройки (`site_settings` ↔ `HostContentSettingsMap`) с детерминированным слиянием (`MergeRules`).
- **Containers Sync:** синхронизация контейнеров вкладок между десктопными профилями в цепочке Brave Sync.

### 3. AI Automation & Stealth MCP (`brave://settings/aiAutomation`)
- Встроенный локальный HTTP/JSON-RPC 2.0 MCP-сервер (`127.0.0.1:8765`) с авторизацией по Bearer-токену.
- Настройки в `brave://settings/aiAutomation`:
  - включение нативного MCP-сервера (`mcpEnabledToggle`);
  - Stealth CDP / анти-детект (`stealthCdpToggle`: `navigator.webdriver = false`, скрытие признаков автоматизации);
  - игнорирование отладчика (`ignoreDebuggerToggle`).

### 4. Расширения: контроль обновлений и закрепление версий
- Автообновление расширений отключено по умолчанию (`brave.extensions.auto_update_enabled = false`, переключатель в `brave://extensions`).
- Поддержка закрепления версий отдельных расширений (`pinned-toggle`).

### 5. Графика и стабильность Linux
- Запуск с поддержкой ANGLE/GL (`--use-gl=angle --use-angle=gl`) для стабильного аппаратного ускорения на Linux.

### 6. Чистые настройки по умолчанию
- Удалены телеметрия, Brave Wallet, Rewards, Ads, VPN и Brave Origin.

---

## Сборка (CI)

Сборка пакетов (`.deb` / `.rpm` для Linux x64 и установщика для Windows x64) выполняется через GitHub Actions ([`.github/workflows/build-desktop.yml`](.github/workflows/build-desktop.yml)) на ветке `custom-desktop` (запуск вручную через `workflow_dispatch`, с инкрементальными чекпоинтами).

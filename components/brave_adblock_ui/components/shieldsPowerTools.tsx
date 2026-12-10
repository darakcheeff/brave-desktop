/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'
import { sendWithPromise } from 'chrome://resources/js/cr.js'

interface BlockLogEntry {
  timestamp: number
  tabOrigin: string
  blockedUrl: string
  resourceType: string
  filter: string
}

interface Props {
  customFilters: string
  onUpdateCustomFilters: (rules: string) => void
}

const POPULAR_TRACKERS =
  'yclid, ymclid, etext, si, share_id, ref, from, fbclid, gclid, utm_*'

function parseUserScript(code: string): {
  name: string
  slug: string
  rules: string
} {
  let name = 'userscript'
  const matches: string[] = []
  const metaMatch = code.match(/\/\/\s*==UserScript==([\s\S]*?)\/\/\s*==\/UserScript==/)
  if (metaMatch) {
    for (const line of metaMatch[1].split('\n')) {
      const mName = line.match(/@name\s+(.+)/)
      if (mName) name = mName[1].trim()
      const mMatch = line.match(/@(?:match|include)\s+(.+)/)
      if (mMatch) {
        const pat = mMatch[1].trim()
        if (pat === '*' || pat === '*://*/*' || pat === 'http*://*/*') {
          matches.push('*')
        } else {
          const hostM = pat.match(/^https?:\/\/(?:\*\.)?([^/:*]+)/i)
          if (hostM) matches.push(hostM[1].toLowerCase())
        }
      }
    }
  }
  const cleanSlug =
    'user-' +
    (name
      .toLowerCase()
      .replace(/[^a-z0-9_-]+/g, '-')
      .replace(/^-+|-+$/g, '') || 'script')
  const uniqueHosts = Array.from(new Set(matches.length ? matches : ['*']))
  const rules = uniqueHosts
    .map((h) => `${h === '*' ? '' : h}##+js(${cleanSlug})`)
    .join('\n')
  return { name, slug: cleanSlug, rules }
}

export const ShieldsPowerTools: React.FC<Props> = ({
  customFilters,
  onUpdateCustomFilters,
}) => {
  const [userScriptText, setUserScriptText] = React.useState('')
  const [importStatus, setImportStatus] = React.useState('')
  const [queryParams, setQueryParams] = React.useState('')
  const [queryStatus, setQueryStatus] = React.useState('')
  const [blockLog, setBlockLog] = React.useState<BlockLogEntry[]>([])

  const loadQueryParams = React.useCallback(() => {
    sendWithPromise('brave_adblock.getCustomQueryParams')
      .then((res: string) => setQueryParams(res || ''))
      .catch(() => {})
  }, [])

  const loadBlockLog = React.useCallback(() => {
    sendWithPromise('brave_adblock.getBlockLog')
      .then((res: BlockLogEntry[]) => setBlockLog(Array.isArray(res) ? res : []))
      .catch(() => {})
  }, [])

  React.useEffect(() => {
    loadQueryParams()
    loadBlockLog()
  }, [loadQueryParams, loadBlockLog])

  const handleFileUpload = (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0]
    if (!file) return
    const reader = new FileReader()
    reader.onload = () => {
      setUserScriptText(String(reader.result || ''))
    }
    reader.readAsText(file)
  }

  const handleImportUserScript = () => {
    if (!userScriptText.trim()) return
    const parsed = parseUserScript(userScriptText)
    sendWithPromise(
      'brave_adblock.importUserScript',
      parsed.slug,
      userScriptText,
      parsed.rules,
    )
      .then((res: { ok: boolean; name: string }) => {
        if (res && res.ok) {
          setImportStatus(`Imported ${res.name} + rules: ${parsed.rules}`)
          const merged = [customFilters.trim(), parsed.rules]
            .filter(Boolean)
            .join('\n')
          onUpdateCustomFilters(merged)
        } else {
          setImportStatus('Failed to import scriptlet')
        }
      })
      .catch(() => setImportStatus('Error importing scriptlet'))
  }

  const addBuiltinRule = (scriptletName: string) => {
    const rule = `##+js(${scriptletName})`
    if (customFilters.includes(rule)) return
    const updated = [customFilters.trim(), rule].filter(Boolean).join('\n')
    onUpdateCustomFilters(updated)
  }

  const handleSaveQueryParams = () => {
    chrome.send('brave_adblock.setCustomQueryParams', [queryParams])
    setQueryStatus('Saved & synced')
    setTimeout(() => setQueryStatus(''), 2000)
  }

  const handleAllowUrl = (blockedUrl: string) => {
    try {
      const host = new URL(blockedUrl).hostname
      if (!host) return
      const rule = `@@||${host}^`
      if (customFilters.includes(rule)) return
      const updated = [customFilters.trim(), rule].filter(Boolean).join('\n')
      onUpdateCustomFilters(updated)
    } catch {
      // Ignore invalid URL
    }
  }

  const boxStyle: React.CSSProperties = {
    marginTop: 20,
    padding: 14,
    border: '1px solid #444',
    borderRadius: 8,
  }

  return (
    <div id="shieldsPowerTools">
      <div style={boxStyle}>
        <h3>Import .user.js (Tampermonkey / GreasyFork) &amp; Built-in Scriptlets</h3>
        <div style={{ marginBottom: 8, fontSize: 13 }}>
          Built-in (click to enable globally):{' '}
          <button onClick={() => addBuiltinRule('user-unlock-copy-paste')}>
            + unlock-copy-paste
          </button>{' '}
          <button onClick={() => addBuiltinRule('user-always-active')}>
            + always-active
          </button>{' '}
          <button onClick={() => addBuiltinRule('user-unblock-scroll')}>
            + unblock-scroll
          </button>
        </div>
        <div style={{ marginBottom: 8 }}>
          <input type="file" accept=".js,.user.js" onChange={handleFileUpload} />
        </div>
        <textarea
          rows={5}
          style={{ width: '100%', fontFamily: 'monospace' }}
          placeholder="Paste // ==UserScript== ... code (GM_xmlhttpRequest, GM_getValue, GM_addStyle supported)"
          value={userScriptText}
          onChange={(e) => setUserScriptText(e.target.value)}
        />
        <div style={{ marginTop: 6 }}>
          <button onClick={handleImportUserScript}>Import &amp; Activate</button>
          {importStatus && (
            <span style={{ marginLeft: 10, fontSize: 12 }}>{importStatus}</span>
          )}
        </div>
      </div>

      <div style={boxStyle}>
        <h3>Custom URL Tracker Query Parameters</h3>
        <input
          type="text"
          style={{ width: '100%', padding: 6 }}
          placeholder="yclid, ymclid, etext, si, utm_*, ref"
          value={queryParams}
          onChange={(e) => setQueryParams(e.target.value)}
        />
        <div style={{ marginTop: 8 }}>
          <button onClick={handleSaveQueryParams}>Save Parameters</button>{' '}
          <button onClick={() => setQueryParams(POPULAR_TRACKERS)}>
            Fill Popular Trackers
          </button>
          {queryStatus && (
            <span style={{ marginLeft: 10, fontSize: 12 }}>{queryStatus}</span>
          )}
        </div>
      </div>

      <div style={boxStyle}>
        <h3>Block Log (Recent Blocked Requests: {blockLog.length})</h3>
        <div style={{ marginBottom: 8 }}>
          <button onClick={loadBlockLog}>Refresh</button>{' '}
          <button
            onClick={() => {
              chrome.send('brave_adblock.clearBlockLog', [])
              setBlockLog([])
            }}
          >
            Clear
          </button>
        </div>
        <div style={{ maxHeight: 260, overflowY: 'auto', fontSize: 12 }}>
          <table style={{ width: '100%', borderCollapse: 'collapse' }}>
            <thead>
              <tr>
                <th style={{ textAlign: 'left' }}>Tab</th>
                <th style={{ textAlign: 'left' }}>Blocked URL</th>
                <th style={{ textAlign: 'left' }}>Rule</th>
                <th style={{ textAlign: 'left' }}>Action</th>
              </tr>
            </thead>
            <tbody>
              {blockLog.slice(0, 60).map((entry, idx) => (
                <tr key={idx} style={{ borderTop: '1px solid #333' }}>
                  <td style={{ padding: '4px 6px' }}>{entry.tabOrigin}</td>
                  <td
                    style={{
                      padding: '4px 6px',
                      maxWidth: 360,
                      overflow: 'hidden',
                      textOverflow: 'ellipsis',
                      whiteSpace: 'nowrap',
                    }}
                    title={entry.blockedUrl}
                  >
                    {entry.blockedUrl}
                  </td>
                  <td style={{ padding: '4px 6px', fontFamily: 'monospace' }}>
                    {entry.filter || 'matched'}
                  </td>
                  <td style={{ padding: '4px 6px' }}>
                    <button onClick={() => handleAllowUrl(entry.blockedUrl)}>
                      + Allow (@@)
                    </button>
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </div>
    </div>
  )
}

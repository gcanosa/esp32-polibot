// The moderation history: what the bot did, and the commands staff used
let historyShown = [];

async function loadHistory(older = false) {
  const query = document.getElementById('history-query').value.trim();
  const before = older && historyShown.length ? historyShown[historyShown.length - 1].id : 0;
  const res = await fetch('/api/action', { method: 'POST', headers: authJson(), body: JSON.stringify({ action: 'history', query, before }) });
  if (res.status === 401) return sessionExpired();
  const data = await res.json().catch(() => ({}));
  const note = document.getElementById('history-note');
  if (!res.ok) { note.innerText = data.message || 'Could not read the history.'; return; }
  historyShown = older ? [...historyShown, ...data.entries] : data.entries;
  note.innerText = data.enabled ? '' : 'Nothing new is being recorded: switch it on under Bot Behaviour > Moderation History.';
  document.getElementById('history-more').hidden = !data.more;
  document.getElementById('history-rows').innerHTML = historyShown.map(e => `<tr>
    <td data-label="When">${e.when ? esc(new Date(e.when * 1000).toLocaleString()) : 'Time unknown'}</td>
    <td data-label="Network">${esc(e.network)}</td>
    <td data-label="What"><span class="pill ${e.kind === 'raid' ? 'pill-orange' : 'pill-purple'}">${e.kind === 'raid' ? 'Raid' : 'Moderation'}</span> ${esc(e.text)}</td>
  </tr>`).join('') || `<tr><td colspan="3">${query ? 'Nothing matches.' : 'Nothing has happened yet.'}</td></tr>`;
}

async function clearHistory() {
  if (!confirm('Delete the whole moderation history?')) return;
  const res = await fetch('/api/action', { method: 'POST', headers: authJson(), body: JSON.stringify({ action: 'history_clear' }) });
  if (res.status === 401) return sessionExpired();
  const data = await res.json().catch(() => ({}));
  if (!res.ok) return alert(data.message || 'Could not delete the history.');
  showToast(data.message);
  loadHistory();
}

// The owner's own replies ("!rules") and announcements, saved as config.json's "replies" and "announcements"
const noticeValue = id => document.getElementById(id).value.trim();

// What each list shows, and what makes two entries the same one
const NOTICES = {
  replies: {
    rows: 'reply-rows', empty: 'No replies yet.',
    same: (a, b) => ['network', 'channel', 'name'].every(k => (a[k] || '').toLowerCase() === (b[k] || '').toLowerCase()),
    cells: r => `<td data-label="Command"><code>${esc((currentConfig.irc?.cmd_prefix || '!') + r.name)}</code></td>
      <td data-label="Where">${esc(r.network || 'all networks')} · ${esc(r.channel || 'all channels')}</td><td data-label="Reply">${esc(r.text)}</td>`,
    fill: r => ({ 'reply-network': r.network || '', 'reply-channel': r.channel || '', 'reply-name': r.name, 'reply-text': r.text })
  },
  announcements: {
    rows: 'announce-rows', empty: 'No announcements yet.',
    same: (a, b) => ['network', 'channel', 'text'].every(k => (a[k] || '').toLowerCase() === (b[k] || '').toLowerCase()),
    cells: a => `<td data-label="Where">${esc(a.network || 'all networks')} · ${esc(a.channel)}</td>
      <td data-label="Every">${a.minutes} min${a.only_if_active ? ', if somebody has spoken' : ''}</td><td data-label="Says">${esc(a.text)}</td>`,
    fill: a => ({ 'announce-network': a.network || '', 'announce-channel': a.channel, 'announce-text': a.text,
      'announce-minutes': a.minutes, 'announce-active': String(!!a.only_if_active) })
  }
};

function renderNotices() {
  for (const select of ['reply-network', 'announce-network'].map(id => document.getElementById(id))) {
    const chosen = select.value;
    select.innerHTML = '<option value="">All networks</option>' + networks().map(n => `<option value="${esc(n.name)}">${esc(n.name)}</option>`).join('');
    select.value = networks().some(n => n.name === chosen) ? chosen : '';
  }
  for (const [list, kind] of Object.entries(NOTICES)) {
    const entries = currentConfig[list] || [];
    const rows = document.getElementById(kind.rows);
    rows.innerHTML = entries.map((entry, i) => `<tr>${kind.cells(entry)}
      <td class="row-actions"><button type="button" class="btn btn-sm" data-edit="${i}">Edit</button>
      <button type="button" class="btn btn-red btn-sm" data-icon="trash" data-remove="${i}">Remove</button></td></tr>`).join('')
      || `<tr><td colspan="4">${kind.empty}</td></tr>`;
    rows.querySelectorAll('button[data-edit]').forEach(button => button.addEventListener('click', () => {
      Object.entries(kind.fill(entries[button.dataset.edit])).forEach(([id, value]) => document.getElementById(id).value = value);
    }));
    rows.querySelectorAll('button[data-remove]').forEach(button => button.addEventListener('click', () => {
      const gone = entries[button.dataset.remove];
      if (confirm('Remove this entry?')) changeNotices(list, all => all.filter(e => !kind.same(e, gone)));
    }));
  }
}

// Over a fresh copy of the list, so changes made elsewhere survive
async function changeNotices(list, change) {
  const res = await fetch('/api/config', { headers: getAuthHeader() });
  if (res.status === 401) return sessionExpired();
  if (!res.ok) return alert('Could not read the current configuration.');
  return postConfig({ [list]: change((await res.json())[list] || []) });
}

// An entry that is there already is replaced
async function saveNotice(list, entry) {
  return changeNotices(list, all => [...all.filter(e => !NOTICES[list].same(e, entry)), entry]);
}

async function addReply() {
  const prefix = currentConfig.irc?.cmd_prefix || '!';
  let name = noticeValue('reply-name').toLowerCase();
  if (name.startsWith(prefix)) name = name.slice(prefix.length);
  const channel = noticeValue('reply-channel');
  const entry = { network: noticeValue('reply-network'), channel: channel ? withHash(channel) : '', name, text: noticeValue('reply-text') };
  if (!name || !entry.text) return alert('Enter a command name and what it answers.');
  if (await saveNotice('replies', entry)) {
    ['reply-name', 'reply-text'].forEach(id => document.getElementById(id).value = '');
    showToast(`Saved ${prefix}${name}`);
  }
}

async function addAnnouncement() {
  const channel = noticeValue('announce-channel');
  const minutes = Number(noticeValue('announce-minutes'));
  const entry = { network: noticeValue('announce-network'), channel: channel ? withHash(channel) : '', text: noticeValue('announce-text'),
    minutes, only_if_active: noticeValue('announce-active') === 'true' };
  if (!channel || !entry.text) return alert('Enter a channel and what to say.');
  if (!Number.isInteger(minutes) || minutes < 5 || minutes > 10080) return alert('Enter a whole number of minutes, from 5 to 10080 (7 days).');
  if (await saveNotice('announcements', entry)) {
    document.getElementById('announce-text').value = '';
    showToast(`Saved the announcement for ${entry.channel}`);
  }
}

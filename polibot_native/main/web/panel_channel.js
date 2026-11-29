// One channel's window: members, bans and mutes, its lists (panel_access.js) and filters (panel_filters.js). Asked for only while open.
let openedChannel = null; // { network, channel }
let channelData = null;

// Highest first
const RANKS = [['q', 'Owner'], ['a', 'Admin'], ['o', 'Op'], ['h', 'Half-Op'], ['v', 'Voice']];

const channelDialog = () => document.getElementById('channel-dialog');

// The toast would be hidden behind the dialog, so results are shown inside it
const channelMessage = text => document.getElementById('channel-message').innerText = text;

function openChannel(network, channel) {
  openedChannel = { network, channel };
  channelData = null;
  document.getElementById('channel-title').innerText = channel;
  ['member-search', 'mask-text', 'mask-extra', 'access-who'].forEach(id => document.getElementById(id).value = '');
  channelMessage('');
  showChannelTab('members');
  renderChannel();
  renderFilters();
  channelDialog().showModal();
  loadChannel();
}

function showChannelTab(name) {
  document.querySelectorAll('#channel-tabs button').forEach(button => {
    const chosen = button.dataset.tab === name;
    button.classList.toggle('btn-primary', chosen);
    button.setAttribute('aria-pressed', chosen);
    document.getElementById(`channel-${button.dataset.tab}`).hidden = !chosen;
  });
}

// The answer, or null once what went wrong has been shown
async function channelRequest(body) {
  const res = await fetch('/api/action', { method: 'POST', headers: authJson(), body: JSON.stringify({ ...openedChannel, ...body }) });
  if (res.status === 401) { sessionExpired(); return null; }
  const data = await res.json().catch(() => ({}));
  if (!res.ok) { channelMessage(data.message || 'The request was refused.'); return null; }
  return data;
}

async function loadChannel() {
  const asked = openedChannel;
  const data = await channelRequest({ action: 'channel_view' });
  if (data && asked === openedChannel) {
    const first = !channelData;
    channelData = data;
    renderChannel();
    if (first) renderFilters();
  }
}

// Now, and again once the server has answered
function reloadChannel() {
  loadChannel();
  setTimeout(loadChannel, 1500);
}

// The same commands as on IRC, so the same permissions apply
async function channelCommand(line) {
  const data = await channelRequest({ action: 'send_irc', cmd: line });
  if (!data) return false;
  channelMessage(data.message || 'Sent.');
  reloadChannel();
  return true;
}

function renderChannel() {
  const d = channelData;
  document.getElementById('channel-info').innerText = !d ? 'Loading…'
    : !d.joined ? `The bot is not in this channel (${openedChannel.network}).`
    : `${openedChannel.network} · ${d.members.length} present · the bot is ${d.op === 1 ? 'an operator' : 'not an operator'}${d.topic ? ' · Topic: ' + d.topic : ''}`;
  // the lists and filters are for administrators
  document.querySelector('#channel-tabs [data-tab="lists"]').hidden = !d?.admin;
  document.querySelector('#channel-tabs [data-tab="filters"]').hidden = !d?.admin;
  document.getElementById('akick-section').hidden = !d?.admin;
  renderMaskKinds();
  renderBans();
  renderServerBans();
  renderMembers();
  renderAccess();
  renderChannelAkicks();
}

const timeLeft = s => s === 0 ? 'Until lifted' : s < 0 ? 'Timed'
  : s >= 86400 ? `${Math.floor(s / 86400)}d ${Math.floor(s % 86400 / 3600)}h`
  : s >= 3600 ? `${Math.floor(s / 3600)}h ${Math.floor(s % 3600 / 60)}m` : `${Math.ceil(s / 60)}m`;

function renderBans() {
  const rows = document.getElementById('ban-rows');
  const bans = channelData?.bans || [];
  rows.innerHTML = bans.map((b, i) => `<tr>
    <td><span class="pill ${b.mute ? 'pill-orange' : 'pill-red'}">${b.mute ? 'Mute' : 'Ban'}</span> <code>${esc(b.mode)}</code></td>
    <td data-label="Set against">${esc(b.nick) || '—'}</td>
    <td data-label="Time left">${timeLeft(b.left)}</td>
    <td class="row-actions"><button type="button" class="btn btn-sm" data-icon="unlock" data-ban="${i}">Lift</button></td>
  </tr>`).join('') || `<tr><td colspan="4">${channelData ? 'No bans or mutes on record.' : 'Loading…'}</td></tr>`;
  rows.querySelectorAll('button[data-ban]').forEach(button => button.addEventListener('click', () => liftBan(bans[button.dataset.ban])));
}

async function liftBan(ban) {
  if (!confirm(`Lift ${ban.mode}?`)) return;
  const data = await channelRequest({ action: 'ban_lift', mode: ban.mode });
  if (!data) return;
  channelMessage(data.message);
  loadChannel();
}

// The server's own list, fetched on request: it can be long, and asking for it costs a line or two
function renderServerBans() {
  const server = channelData?.server_bans;
  const entries = server?.loaded ? server.entries : [];
  document.getElementById('server-bans-info').innerText = !server ? ''
    : !server.loaded ? (server.waiting ? 'Waiting for the server…' : 'Not asked for yet.')
    : `${server.total} on the server${server.most ? ` (it holds ${server.most})` : ''}${server.total > entries.length ? `; the first ${entries.length} are shown` : ''}.`
      + (server.waiting ? ' Still waiting for the rest.' : '');
  const ours = new Set((channelData?.bans || []).map(b => b.mode));
  const rows = document.getElementById('server-ban-rows');
  rows.innerHTML = entries.map((b, i) => `<tr>
    <td><span class="pill ${b.mute ? 'pill-orange' : 'pill-red'}">${b.mute ? 'Mute' : 'Ban'}</span> <code>${esc(b.mode)}</code>
      ${ours.has(b.mode) ? '<span class="pill pill-green">Set by the bot</span>' : ''}</td>
    <td data-label="Set by">${esc(b.by) || '—'}</td>
    <td data-label="When">${b.when ? esc(new Date(b.when * 1000).toLocaleString()) : '—'}</td>
    <td class="row-actions"><button type="button" class="btn btn-sm" data-icon="unlock" data-server-ban="${i}">Lift</button></td>
  </tr>`).join('') || `<tr><td colspan="4">${server?.loaded ? 'The list is empty.' : '—'}</td></tr>`;
  rows.querySelectorAll('button[data-server-ban]').forEach(button => button.addEventListener('click', () => liftBan(entries[button.dataset.serverBan])));
}

async function loadServerBans() {
  const data = await channelRequest({ action: 'ban_list' });
  if (!data) return;
  channelMessage(data.message);
  loadChannel();
  setTimeout(loadChannel, 1500);
  setTimeout(loadChannel, 5000); // a long list takes a while
}

// Moderators mute; bans and the auto-kick list are for administrators
function renderMaskKinds() {
  const select = document.getElementById('mask-kind');
  const kinds = [...(channelData?.admin ? [['ban', 'Ban']] : []), ['quiet', 'Mute'], ...(channelData?.admin ? [['akick', 'Auto-Kick']] : [])];
  const chosen = select.value;
  select.innerHTML = kinds.map(([value, label]) => `<option value="${value}">${label}</option>`).join('');
  if (kinds.some(([value]) => value === chosen)) select.value = chosen;
  maskKindChanged();
}

function maskKindChanged() {
  document.getElementById('mask-extra').placeholder = document.getElementById('mask-kind').value === 'akick'
    ? 'reason (may be empty)' : 'time: 30m, 2h, 7d (empty: the usual)';
}

const validTime = text => /^\d{1,8}[smhd]$/i.test(text);

async function addMask() {
  const field = id => document.getElementById(id);
  const kind = field('mask-kind').value;
  const mask = field('mask-text').value.trim();
  const extra = field('mask-extra').value.trim();
  if (!mask) return;
  if (/\s/.test(mask) || !/[^*?!@.~]/.test(mask)) return channelMessage('The mask must name a nick or a host, without spaces.');
  if (kind !== 'akick' && extra && !validTime(extra)) return channelMessage('Give a time such as 30m, 2h or 7d, or leave it empty.');
  const line = kind === 'akick' ? `!akick ${openedChannel.channel} add ${mask}` : `!${kind} ${openedChannel.channel} ${mask}`;
  if (!await channelCommand(extra ? `${line} ${extra}` : line)) return;
  field('mask-text').value = field('mask-extra').value = '';
  if (kind === 'akick') refreshAkicks();
}

// What a list entry stores for somebody here: the services account, which follows them, else the hostmask
const entryFor = m => m.account ? `account:${m.account}` : `*!${m.host}`;

// The positions of this member's entries in one list
const entriesOf = (m, mode) => (m.auto || []).filter(i => channelData.access[i].mode === mode);

// value, label; the menu of one member
function memberActions(m) {
  const d = channelData;
  const toggle = (mode, give, take, label) => m.modes.includes(mode) ? [take, `Remove ${label}`] : [give, `Give ${label}`];
  const now = [toggle('o', 'op', 'deop', 'op'), ...(d.halfop ? [toggle('h', 'half', 'dehalf', 'half-op')] : []),
    toggle('v', 'voice', 'devoice', 'voice'), ['quiet', 'Mute…'], ['kick', 'Kick…'], ...(d.admin ? [['kickban', 'Ban and kick…']] : [])];
  // the lists need the person's host, which may not be known yet
  const always = !d.admin || !m.host ? [] : [
    ...offeredLists().map(([mode, title]) => entriesOf(m, mode).length ? [`remove:${mode}`, `Remove from ${title}`] : [`add:${mode}`, `Add to ${title}`]),
    m.akick?.length ? ['akick-del', 'Remove from Auto-Kick'] : ['akick-add', 'Add to Auto-Kick…']];
  const group = (label, items) => items.length
    ? `<optgroup label="${label}">${items.map(([value, text]) => `<option value="${value}">${text}</option>`).join('')}</optgroup>` : '';
  return '<option value="">Actions…</option>' + group('Now', now) + group('Lists', always);
}

// Why this member gets something, or is removed, without anybody asking
function automaticPills(m) {
  const listed = (m.auto || []).map(i => channelData.access[i])
    .map(e => `<span class="pill pill-purple">${listOf(e.mode)[1]}: ${esc(e.who)}</span>`);
  if (m.admin_op) listed.push('<span class="pill pill-purple">Auto-Op: administrator of the bot</span>');
  return [...listed, ...(m.akick || []).map(i => `<span class="pill pill-red">Auto-Kick: ${esc(channelData.akicks[i].mask)}</span>`)].join(' ');
}

// ponytail: no paging; a very large channel is slow to draw, add it if that matters
function renderMembers() {
  const query = document.getElementById('member-search').value.trim().toLowerCase();
  const all = channelData?.members || [];
  const rank = m => {
    const at = RANKS.findIndex(([mode]) => m.modes.includes(mode));
    return at < 0 ? RANKS.length : at;
  };
  const shown = all.filter(m => `${m.nick} ${m.account || ''} ${m.host}`.toLowerCase().includes(query))
    .sort((a, b) => rank(a) - rank(b) || a.nick.localeCompare(b.nick));
  const rows = document.getElementById('member-rows');
  rows.innerHTML = shown.map((m, i) => `<tr>
    <td><strong>${esc(m.nick)}</strong>${m.account ? ` <span class="pill pill-green" title="Signed in to services">${esc(m.account)}</span>` : ''}</td>
    <td data-label="Status">${RANKS.filter(([mode]) => m.modes.includes(mode)).map(([, name]) => `<span class="pill pill-green">${name}</span>`).join('') || '—'} ${automaticPills(m)}</td>
    <td data-label="Host"><code>${esc(m.host) || '—'}</code></td>
    <td class="row-actions">${m.nick === channelData.me ? 'This bot'
      : `<select class="form-control" data-member="${i}" aria-label="Actions for ${esc(m.nick)}">${memberActions(m)}</select>`}</td>
  </tr>`).join('') || `<tr><td colspan="4">${channelData ? 'Nobody to show.' : 'Loading…'}</td></tr>`;
  rows.querySelectorAll('select[data-member]').forEach(select => select.addEventListener('change', () => {
    const action = select.value;
    select.value = '';
    memberAction(action, shown[select.dataset.member]);
  }));
  document.getElementById('member-count').innerText = channelData ? `${shown.length} of ${all.length} members` : '';
}

async function memberAction(action, m) {
  const { channel } = openedChannel;
  const [verb, mode] = action.split(':');
  if (verb === 'add') {
    const stored = m.account ? `services account ${m.account}`
      : `hostmask *!${m.host}\n(the bot has not seen them signed in to services)`;
    if (!confirm(`Add ${m.nick} to the ${listOf(mode)[1]} list of ${channel}?\nStored as: ${stored}`)) return;
    if (await changeAccess('access_add', mode, entryFor(m), m.nick)) reloadChannel();
  } else if (verb === 'remove') {
    await removeAccess(entriesOf(m, mode));
  } else if (verb === 'akick-add') {
    const reason = prompt(`Add ${m.nick} to the auto-kick list of ${channel}: they are banned and kicked now and whenever they join. Reason (may be empty):`, '');
    if (reason === null) return;
    if (await channelCommand(`!akick ${channel} add ${m.nick} ${reason.trim()}`)) refreshAkicks();
  } else if (verb === 'akick-del') {
    await removeAkicks(m.akick.map(i => channelData.akicks[i]));
  } else if (verb) {
    let line = `!${verb} ${channel} ${m.nick}`;
    if (verb === 'quiet' || verb === 'kickban') {
      const time = prompt(`${verb === 'quiet' ? 'Mute' : 'Ban'} ${m.nick} for how long? e.g. 30m, 2h, 7d (empty: the usual time)`, '');
      if (time === null) return;
      if (time.trim() && !validTime(time.trim())) return channelMessage('Give a time such as 30m, 2h or 7d, or leave it empty.');
      if (time.trim()) line += ' ' + time.trim();
    }
    if (verb === 'kick' || verb === 'kickban') {
      const reason = prompt(`${verb === 'kick' ? 'Kick' : 'Ban and kick'} ${m.nick} from ${channel}. Reason (may be empty):`, '');
      if (reason === null) return;
      if (reason.trim()) line += ' ' + reason.trim();
    }
    await channelCommand(line);
  }
}

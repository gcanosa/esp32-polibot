// A channel's lists: auto-op, half-op and voice, who the filters spare, and who is kicked on sight. Also the units of the timed voice.
const TIME_UNITS = [['Minutes', 1], ['Hours', 60], ['Days', 1440]];

// mode, name of the list, what is taken from somebody who holds it, the command that takes it
const ACCESS_LISTS = [['o', 'Auto-Op', 'operator status', 'deop'], ['h', 'Auto Half-Op', 'half-operator status', 'dehalf'], ['v', 'Auto-Voice', 'voice', 'devoice'], ['x', 'Filter Exemption']];

const listOf = mode => ACCESS_LISTS.find(([letter]) => letter === mode);

// Half-op is offered only where the server has it
const offeredLists = () => ACCESS_LISTS.filter(([mode]) => mode !== 'h' || channelData?.halfop);

// 120 -> 2 hours: the largest unit that divides it
function splitMinutes(minutes) {
  const unit = [1440, 60].find(size => minutes % size === 0) || 1;
  return { count: minutes / unit, unit };
}

// The members that entry number `index` means
const meantBy = index => (channelData.members || []).filter(m => m.auto?.includes(index));

function renderAccess() {
  const select = document.getElementById('access-mode');
  const chosen = select.value;
  select.innerHTML = offeredLists().map(([mode, title]) => `<option value="${mode}">${title}</option>`).join('');
  if (offeredLists().some(([mode]) => mode === chosen)) select.value = chosen;
  const entries = channelData?.access || [];
  const rows = document.getElementById('access-rows');
  rows.innerHTML = entries.map((e, i) => `<tr>
    <td><span class="pill pill-purple">${listOf(e.mode)[1]}</span></td>
    <td data-label="Who"><code>${esc(e.who)}</code></td>
    <td data-label="Here now">${esc(meantBy(i).map(m => m.nick).join(', ')) || '—'}</td>
    <td class="row-actions"><button type="button" class="btn btn-red btn-sm" data-icon="trash" data-entry="${i}">Remove</button></td>
  </tr>`).join('') || `<tr><td colspan="4">${channelData ? 'Nobody is listed.' : 'Loading…'}</td></tr>`;
  rows.querySelectorAll('button[data-entry]').forEach(button => button.addEventListener('click',
    () => removeAccess([Number(button.dataset.entry)])));
}

// `nick` names whoever is added, so that the mode can be given at once even if it was taken before
async function changeAccess(action, mode, who, nick) {
  const data = await channelRequest({ action, mode, who, nick });
  if (!data) return false;
  channelMessage(data.message);
  return true;
}

async function addAccess() {
  const input = document.getElementById('access-who');
  const who = input.value.trim();
  if (!who || !await changeAccess('access_add', document.getElementById('access-mode').value, who)) return;
  input.value = '';
  reloadChannel();
}

// Entries (positions in channelData.access, all of one mode), then optionally the mode they gave
async function removeAccess(indices) {
  const data = channelData;
  const entries = indices.map(i => data.access[i]);
  const [mode, title, status, takeAway] = listOf(entries[0].mode);
  const covered = [...new Set(indices.flatMap(i => meantBy(i).map(m => m.nick)))];
  const wide = entries.some(e => /[*?]/.test(e.who.replace(/^\*!/, '')));
  if (!confirm(`Remove from the ${title} list of ${openedChannel.channel}:\n${entries.map(e => e.who).join('\n')}`
    + (covered.length ? `\n\nHere now, it means: ${covered.join(', ')}` : '')
    + (wide ? '\nA mask with wildcards may also cover people who are not here.' : ''))) return;
  for (const e of entries) {
    if (!await changeAccess('access_del', e.mode, e.who)) return reloadChannel();
  }
  if (!takeAway) return reloadChannel(); // an exemption gives no mode that could be taken
  // those who still hold it and have no other claim to it
  const holders = data.members.filter(m => m.nick !== data.me && covered.includes(m.nick) && m.modes.includes(mode)
    && !(mode === 'o' && m.admin_op) && !m.auto.some(i => !indices.includes(i) && data.access[i].mode === mode)).map(m => m.nick);
  if (holders.length && confirm(`Also take ${status} away now from ${holders.join(', ')}?`)) {
    return channelCommand(`!${takeAway} ${openedChannel.channel} ${holders.join(' ')}`);
  }
  reloadChannel();
}

function renderChannelAkicks() {
  const entries = channelData?.akicks || [];
  const rows = document.getElementById('channel-akick-rows');
  rows.innerHTML = entries.map((a, i) => `<tr>
    <td><code>${esc(a.mask)}</code></td>
    <td data-label="Where">${a.channel ? 'This channel' : '<span class="pill pill-orange">All channels</span>'}</td>
    <td data-label="Reason">${esc(a.reason) || '—'}</td>
    <td class="row-actions"><button type="button" class="btn btn-red btn-sm" data-icon="trash" data-akick="${i}">Remove</button></td>
  </tr>`).join('') || `<tr><td colspan="4">${channelData ? 'Nobody is on it.' : 'Loading…'}</td></tr>`;
  rows.querySelectorAll('button[data-akick]').forEach(button => button.addEventListener('click',
    () => removeAkicks([entries[button.dataset.akick]])));
}

async function removeAkicks(entries) {
  const everywhere = entries.some(a => !a.channel);
  if (!confirm(`Remove from the auto-kick list${everywhere ? ' (for ALL channels where marked so)' : ''}:\n`
    + entries.map(a => `${a.mask} (${a.channel || 'all channels'})`).join('\n'))) return;
  for (const a of entries) await channelCommand(`!akick ${a.channel ? openedChannel.channel : '*'} del ${a.mask}`);
  refreshAkicks();
}

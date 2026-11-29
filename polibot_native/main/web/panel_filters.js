// A channel's own filter settings, over the general ones. The fields are those of Guardian Rules
// (panel_rules.js), so both are described once. Part of the channel window.

// What is said, and what concerns the whole device, is only set in general
const generalOnly = key => /reason|words$|lockdown_modes|unlock_after|auto_op/.test(key);

// card, field, where the value sits in a channel's settings
const filterFields = () => FORMS['guardian-forms']
  .filter(card => ['guardian', 'spam', 'raid'].includes(card.section))
  .map(card => ({ card, fields: card.fields.filter(f => !generalOnly(f.key))
    .map(field => ({ field, path: card.section === 'guardian' ? field.key : `${card.section}.${field.key}` })) }))
  .filter(group => group.fields.length);

const filterId = path => `chan-filter-${path}`;

const choicesOf = field => field.type === 'bool' ? [['true', 'Enabled'], ['false', 'Disabled']] : field.options;

function generalValue(card, field) {
  const from = card.section === 'guardian' ? currentConfig.guardian : currentConfig[card.section];
  const value = String(readPath(from, field.key) ?? field.fallback ?? field.options?.[0][0] ?? '');
  const choice = choicesOf(field)?.find(([v]) => v === value);
  return choice ? choice[1] : value || 'none';
}

function filterInput(card, field, path, own) {
  const id = filterId(path);
  const general = esc(`As general (${generalValue(card, field)})`);
  const choices = choicesOf(field);
  const input = choices
    ? `<select id="${id}" class="form-control"><option value="">${general}</option>${choices.map(([v, label]) =>
      `<option value="${esc(v)}" ${String(own) === v ? 'selected' : ''}>${esc(label)}</option>`).join('')}</select>`
    : `<input id="${id}" class="form-control" type="${field.type === 'int' ? 'number' : 'text'}" value="${esc(own)}" placeholder="${general}"
      ${field.type === 'int' ? `min="${field.min}" max="${field.max}"` : 'maxlength="300"'}>`;
  return `<div class="form-group"><label for="${id}">${esc(field.label)}</label>${input}</div>`;
}

// Drawn when the window gets its data, and not on later refreshes, which would undo what is being typed
function renderFilters() {
  const box = document.getElementById('channel-filter-fields');
  const own = channelData?.filters;
  if (!own) { box.innerHTML = ''; return; }
  box.innerHTML = filterFields().map(({ card, fields }) => `<h3 style="margin: 14px 0 8px;">${esc(card.title)}</h3>
    <div class="form-grid">${fields.map(({ field, path }) => filterInput(card, field, path, readPath(own, path) ?? '')).join('')}</div>`).join('');
}

async function saveFilters() {
  if (!channelData?.filters) return;
  const filters = {};
  for (const { fields } of filterFields()) {
    for (const { field, path } of fields) {
      const raw = document.getElementById(filterId(path)).value.trim();
      if (raw === '') continue;
      let value = raw;
      if (field.type === 'bool') value = raw === 'true';
      if (field.type === 'int') {
        value = Number(raw);
        if (!Number.isInteger(value) || value < field.min || value > field.max) {
          return channelMessage(`${field.label}: enter a whole number from ${field.min} to ${field.max}, or leave it empty.`);
        }
      }
      writePath(filters, path, value);
    }
  }
  if (!await channelRequest({ action: 'save_chan_config', config: { filters } })) return;
  channelData.filters = filters;
  channelMessage('Saved the filters of this channel.');
}

async function clearFilters() {
  if (!confirm(`Use the general settings for every filter in ${openedChannel.channel}?`)) return;
  if (!await channelRequest({ action: 'save_chan_config', config: { filters: {} } })) return;
  channelData.filters = {};
  renderFilters();
  channelMessage('The general settings apply here again.');
}

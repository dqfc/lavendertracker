// The songs on the front page. The sound is a recording made by the
// program; the pattern moves along with it. The explanations are the ones that
// the program's own Helper gives.
const box = document.querySelector('.demo');
const $ = (s) => box.querySelector(s);
const grid = $('.grid'), table = grid.querySelector('table'), audio = $('audio');
const playButton = $('.play'), followButton = $('.follow'), volume = $('.volume');
const where = $('.where'), clock = $('time'), strip = $('.orders'), picker = $('.songs');
const escape = (s) => s.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

let song, times, cells, bodies;                 // the open song; bodies are the tables made so far
let order, pattern, row, channel;
let playing = -1, following = true;
const startOf = (block) => (times.find((t) => t[1] === block)?.[0] ?? 0) / 1000;

async function load(id) {
  const r = await fetch(`assets/songs/${id}.json`);
  if (!r.ok) throw new Error(r.status);
  return r.json();
}

function use(data) {
  song = data;
  times = song.times;                           // when every row starts: [thousandths of a second, block, row]
  cells = song.patterns.map((p) => new Map(p.cells.map((c) => [c[0] * 100 + c[1], c])));
  bodies = new Map();
  [order, row, channel] = song.start;
  pattern = song.orders[order];
}

let current = box.dataset.song;
use(await load(current));                       // the page already shows this one
bodies.set(pattern, table.tBodies[0]);

// Another song from the list: new column headings, blocks and grid.
async function choose() {
  const id = picker.value, goOn = !audio.paused;
  audio.pause();
  let data;
  try { data = await load(id); } catch {
    if (picker.value === id) picker.value = current;
    where.textContent = 'The song could not be loaded.';
    return;
  }
  if (picker.value !== id) return;              // yet another was chosen meanwhile
  current = id;
  use(data);
  playing = -1;
  const names = ['note', 'ins', 'vol', 'fx'].map((n, i) => `<span class="${n}"><b>${['Note', 'In', 'Vol', 'Fx'][i]}</b></span>`).join('');
  table.tHead.rows[0].innerHTML = '<th scope="col">Row</th>' + song.channels.map((n, i) => `<th scope="col">${i + 1} ${escape(n)}<div>${names}</div></th>`).join('');
  strip.innerHTML = song.orders.map((p) => {
    const uses = song.orders.filter((o) => o === p).length;
    return `<button type="button" style="--chip:var(--chip-${p})">${escape(song.patterns[p].name)}<small>no. ${p}${uses > 1 ? ` · used ${uses}×` : ''}</small></button>`;
  }).join('');
  strip.children[order].setAttribute('aria-current', 'true');
  table.tBodies[0].replaceWith(body(pattern));
  $('.about').textContent = song.about;
  audio.src = `assets/songs/${id}.mp3`;
  showTime(0);
  setFollowing(true);
  grid.scrollTop = grid.scrollLeft = 0;
  centre(strip.children[order]);
  showCursor();
  reveal();
  if (goOn) toggle();
}

function body(p) {
  if (bodies.has(p)) return bodies.get(p);
  const part = (text, dots, name) => text ? `<span class="${name}">${text}</span>` : dots;
  let html = '';
  for (let r = 0; r < song.patterns[p].rows; ++r) {
    html += `<tr${r % 16 === 0 ? ' class="bar"' : r % 4 === 0 ? ' class="beat"' : ''}><th scope="row">${r}</th>`;
    for (let c = 0; c < song.channels.length; ++c) {
      const [, , note, ins, vol, fx] = cells[p].get(r * 100 + c) ?? [];
      html += `<td role="gridcell">${part(note, '···', 'note')} ${part(ins, '··', 'ins')} ${part(vol, '···', 'vol')} ${part(fx, '···', 'fx')}</td>`;
    }
    html += '</tr>';
  }
  const t = document.createElement('tbody');
  t.innerHTML = html;
  bodies.set(p, t);
  return t;
}

function showOrder(o) {
  if (o === order && table.tBodies[0] === bodies.get(pattern)) return;
  order = o;
  pattern = song.orders[o];
  table.tBodies[0].querySelector('.now')?.classList.remove('now');
  table.tBodies[0].replaceWith(body(pattern));
  strip.querySelector('[aria-current]')?.removeAttribute('aria-current');
  strip.children[o].setAttribute('aria-current', 'true');
  centre(strip.children[o]);
  showCursor();
}

// Only the strip moves, never the page.
function centre(block) {
  strip.scrollLeft = block.offsetLeft - strip.offsetLeft - strip.clientWidth / 2 + block.offsetWidth / 2;
}

function showCursor() {
  table.querySelector('.cursor')?.classList.remove('cursor');
  const cell = table.tBodies[0].rows[row].cells[channel + 1];
  cell.classList.add('cursor');
  cell.id = 'cursor-cell';
  for (const old of table.querySelectorAll('#cursor-cell')) if (old !== cell) old.removeAttribute('id');
  grid.setAttribute('aria-activedescendant', 'cursor-cell');
  const [, , note, ins, vol, fx] = cells[pattern].get(row * 100 + channel) ?? [];
  const part = (name, code, title, text) => `<p><span class="mono ${name}">${escape(code)}</span><b>${title}</b><br>${escape(text)}</p>`;
  let html = '';
  if (note) html += part('note', note, 'Note', song.notes[note]);
  if (ins) html += part('ins', ins, 'Instrument', `Played by "${song.instruments[ins - 1]}".`);
  if (vol) html += part('vol', vol, 'Volume column', song.volumes[vol]);
  if (fx) html += part('fx', fx, song.effects[fx][0], song.effects[fx][1]);
  $('.place').textContent = `Row ${row} (bar ${Math.floor(row / 16) + 1}, beat ${Math.floor(row % 16 / 4) + 1}), channel ${channel + 1}${song.channels[channel] && ', ' + song.channels[channel]}`;
  $('.cell').innerHTML = html || '<p>This cell is empty, so whatever is playing in this channel carries on.</p>';
  if (playing < 0) where.textContent = `Pattern ${pattern}, row ${row}`;
}

function reveal() {
  const tr = table.tBodies[0].rows[row], head = table.tHead.offsetHeight;
  if (tr.offsetTop - head < grid.scrollTop) grid.scrollTop = tr.offsetTop - head;
  else if (tr.offsetTop + tr.offsetHeight > grid.scrollTop + grid.clientHeight) grid.scrollTop = tr.offsetTop + tr.offsetHeight - grid.clientHeight;
  const td = tr.cells[channel + 1], gutter = tr.cells[0].offsetWidth;
  if (td.offsetLeft - gutter < grid.scrollLeft) grid.scrollLeft = td.offsetLeft - gutter;
  else if (td.offsetLeft + td.offsetWidth > grid.scrollLeft + grid.clientWidth) grid.scrollLeft = td.offsetLeft + td.offsetWidth - grid.clientWidth;
}

function setFollowing(on) {
  following = on;
  followButton.setAttribute('aria-pressed', on);
}

function frame() {
  if (audio.paused) return;
  let at = 0;
  for (let end = times.length, now = audio.currentTime * 1000; end - at > 1;) {
    const middle = (at + end) >> 1;
    if (times[middle][0] <= now) at = middle; else end = middle;
  }
  if (at !== playing) {
    playing = at;
    const [, o, r] = times[at];
    if (following) showOrder(o);
    table.querySelector('.now')?.classList.remove('now');
    if (o === order) {
      const tr = table.tBodies[0].rows[r];
      tr.classList.add('now');
      if (following) grid.scrollTop = tr.offsetTop - table.tHead.offsetHeight - (grid.clientHeight - table.tHead.offsetHeight) / 2;
    }
    where.textContent = `Block ${o + 1} of ${song.orders.length}, row ${r}`;
  }
  showTime(audio.currentTime);
  requestAnimationFrame(frame);
}

function showTime(seconds) {
  const s = Math.floor(seconds), text = `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
  if (clock.textContent !== text) clock.textContent = text;
}

function toggle() {
  if (audio.paused) { setFollowing(true); audio.play().catch(() => { where.textContent = 'The sound could not be loaded.'; }); }
  else audio.pause();
}

audio.addEventListener('play', () => { playButton.classList.add('playing'); requestAnimationFrame(frame); });
audio.addEventListener('pause', () => playButton.classList.remove('playing'));
audio.addEventListener('ended', () => {
  audio.currentTime = 0;
  playing = -1;
  showTime(0);
  table.querySelector('.now')?.classList.remove('now');
  showCursor();
});
playButton.addEventListener('click', toggle);
followButton.addEventListener('click', () => { setFollowing(!following); playing = -1; });
const setVolume = () => { audio.volume = (volume.value / 100) ** 2; volume.style.setProperty('--at', volume.value + '%'); };
volume.addEventListener('input', setVolume);
setVolume();

strip.addEventListener('click', (e) => {
  const i = [...strip.children].indexOf(e.target.closest('button'));
  if (i < 0) return;
  playing = -1;
  showOrder(i);
  setFollowing(true);
  audio.currentTime = startOf(i) + 0.005;
  showTime(startOf(i));
  where.textContent = `Block ${i + 1} of ${song.orders.length}, row 0`;
  grid.scrollTop = 0;
});
picker?.addEventListener('change', choose);

grid.addEventListener('click', (e) => {
  const td = e.target.closest('td');
  if (!td) return;
  row = td.parentElement.sectionRowIndex;
  channel = td.cellIndex - 1;
  if (!audio.paused) setFollowing(false);     // look around in peace, as in the program
  showCursor();
});
grid.addEventListener('keydown', (e) => {
  if (e.ctrlKey || e.altKey || e.metaKey) return;
  if (e.key === ' ') { e.preventDefault(); toggle(); return; }
  const step = { ArrowUp: [-1, 0], ArrowDown: [1, 0], ArrowLeft: [0, -1], ArrowRight: [0, 1], PageUp: [-16, 0], PageDown: [16, 0], Home: [-999, 0], End: [999, 0] }[e.key];
  if (!step) return;
  e.preventDefault();
  row = Math.min(Math.max(row + step[0], 0), song.patterns[pattern].rows - 1);
  channel = Math.min(Math.max(channel + step[1], 0), song.channels.length - 1);
  if (!audio.paused) setFollowing(false);
  showCursor();
  reveal();
});
centre(strip.children[order]);
showCursor();
reveal();
box.classList.add('ready');

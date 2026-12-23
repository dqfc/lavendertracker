// The colour theme, tabs, and the search of the manual. Everything on the
// site can be read without this file.
const root = document.documentElement;

for (const button of document.querySelectorAll('.theme')) {
  const show = () => button.setAttribute('aria-label', root.dataset.theme === 'light' ? 'Use dark colours' : 'Use light colours');
  show();
  button.addEventListener('click', () => {
    root.dataset.theme = root.dataset.theme === 'light' ? 'dark' : 'light';
    try { localStorage.setItem('theme', root.dataset.theme); } catch { /* private window */ }
    show();
  });
}

for (const tabs of document.querySelectorAll('.tabs')) {
  const buttons = [...tabs.querySelectorAll('[role=tab]')];
  const open = (button) => {
    for (const b of buttons) {
      const on = b === button;
      b.setAttribute('aria-selected', on);
      b.tabIndex = on ? 0 : -1;
      document.getElementById(b.getAttribute('aria-controls')).classList.toggle('open', on);
    }
  };
  buttons.forEach((b, i) => {
    b.addEventListener('click', () => open(b));
    b.addEventListener('keydown', (e) => {
      const to = { ArrowRight: i + 1, ArrowLeft: i - 1, Home: 0, End: buttons.length - 1 }[e.key];
      if (to === undefined) return;
      e.preventDefault();
      const next = buttons[(to + buttons.length) % buttons.length];
      open(next);
      next.focus();
    });
  });
}

const search = document.querySelector('#search');
if (search) {
  const side = search.closest('.side'), contents = side.querySelector('.contents'), pages = contents.innerHTML;
  let index;
  const escape = (s) => s.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
  const run = async () => {
    const words = search.value.toLowerCase().split(/\s+/).filter(Boolean);
    side.classList.toggle('searching', words.length > 0);
    if (!words.length) { contents.innerHTML = pages; return; }
    index ??= fetch('search.json').then((r) => r.json());
    let sections;
    try { sections = await index; } catch { index = undefined; return; }
    if (words.join(' ') !== search.value.toLowerCase().split(/\s+/).filter(Boolean).join(' ')) return;
    const found = [];
    for (const s of sections) {
      const heading = s.heading.toLowerCase(), text = s.text.toLowerCase();
      if (!words.every((w) => heading.includes(w) || text.includes(w))) continue;
      found.push({ s, score: words.filter((w) => heading.includes(w)).length * 10 + (words.every((w) => new RegExp('\\b' + w.replace(/\W/g, '\\$&')).test(heading + ' ' + text)) ? 5 : 0) });
    }
    found.sort((a, b) => b.score - a.score);
    contents.innerHTML = '<ul class="list results">' + (found.length ? '' : '<li class="none">Nothing found. Try a shorter word.</li>')
      + found.slice(0, 25).map(({ s }) => {
        const at = Math.max(0, s.text.toLowerCase().indexOf(words[0]) - 30);
        let piece = escape((at ? '...' : '') + s.text.slice(at, at + 110));
        for (const w of words) piece = piece.replace(new RegExp(escape(w).replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), 'gi'), '\u0001$&\u0002');
        piece = piece.replaceAll('\u0001', '<mark>').replaceAll('\u0002', '</mark>');
        return `<li><a href="${s.url}">${escape(s.heading)}<small>${s.page === s.heading ? '' : 'in ' + escape(s.page) + '<br>'}${piece}</small></a></li>`;
      }).join('') + '</ul>';
  };
  search.addEventListener('input', run);
  if (search.value) run();
}

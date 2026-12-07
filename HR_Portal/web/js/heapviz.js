/* heapviz.js - draws the live Max-Heap as a tree and the hash table as bucket chains */
(function () {
  if (document.body.dataset.page !== 'heap') return;
  const main = renderShell();
  if (!main) return;
  const MAX_NODES = 31;      /* five levels keep the drawing readable */
  let selected = null;

  main.innerHTML = pageHead('Heap visualiser', 'Left: the Max-Heap as a binary tree (node i has children 2i+1 and 2i+2). Right: the hash table that maps each ticket ID to its heap index. Click a node to find its hash entry.') +
    '<div class="actions" style="margin-bottom:1rem"><button class="btn" id="rf">Refresh</button><button class="btn primary" id="dp">Dispatch next urgent</button><span id="stats" class="muted"></span></div>' +
    '<div class="viz"><div id="tree"></div><div class="card"><h3>Hash table buckets</h3><div class="buckets" id="buckets"></div></div></div>';

  function layout(n) {
    const levels = Math.floor(Math.log2(n)) + 1;
    const W = 960, rowH = 104, pos = [];
    for (let i = 0; i < n; i++) {
      const lv = Math.floor(Math.log2(i + 1)), idx = i - (Math.pow(2, lv) - 1);
      pos.push({ x: (idx + 0.5) / Math.pow(2, lv) * W, y: 44 + lv * rowH });
    }
    return { pos, W, H: 44 + (levels - 1) * rowH + 64 };
  }

  async function load() {
    try {
      const d = (await api('GET', '/api/heap')).heap;
      const prev = JSON.parse(sessionStorage.getItem('heapPrev') || '{}');
      const shown = d.nodes.slice(0, MAX_NODES);
      document.getElementById('stats').textContent = 'size ' + d.size + ', capacity ' + d.capacity + ', ' + d.bucketCount + ' buckets, load factor ' + d.loadFactor + ', longest chain ' + d.longestChain;
      const tree = document.getElementById('tree');
      if (!shown.length) tree.innerHTML = '<div class="card empty">The heap is empty. Submit a complaint or run a scenario.</div>';
      else {
        const L = layout(shown.length);
        let svg = '<svg viewBox="0 0 ' + L.W + ' ' + L.H + '" role="img" aria-label="Max-heap drawn as a binary tree">';
        shown.forEach((n, i) => { if (n.parent >= 0) svg += '<line class="edge" x1="' + L.pos[n.parent].x + '" y1="' + L.pos[n.parent].y + '" x2="' + L.pos[i].x + '" y2="' + L.pos[i].y + '"/>'; });
        shown.forEach((n, i) => {
          const changed = prev[n.id] !== undefined && prev[n.id] !== n.index;
          svg += '<g class="node p-' + n.priority.toLowerCase() + (selected === n.id ? ' sel' : '') + (changed ? ' changed' : '') + '" data-id="' + esc(n.id) + '">' +
            '<circle cx="' + L.pos[i].x + '" cy="' + L.pos[i].y + '" r="30"/><text x="' + L.pos[i].x + '" y="' + (L.pos[i].y + 6) + '">' + n.score + '</text>' +
            '<text class="small" x="' + L.pos[i].x + '" y="' + (L.pos[i].y + 48) + '">' + esc(n.id) + ' [' + n.index + ']</text></g>';
        });
        tree.innerHTML = svg + '</svg>' + (d.size > MAX_NODES ? '<p class="muted">Showing the first ' + MAX_NODES + ' of ' + d.size + ' nodes (top five levels).</p>' : '');
        tree.querySelectorAll('.node').forEach(g => g.addEventListener('click', () => { selected = g.dataset.id; renderBuckets(d); tree.querySelectorAll('.node').forEach(x => x.classList.toggle('sel', x === g)); }));
      }
      renderBuckets(d);
      const snap = {}; d.nodes.forEach(n => { snap[n.id] = n.index; });
      sessionStorage.setItem('heapPrev', JSON.stringify(snap));
    } catch (e) { showError(main, e); }
  }

  function renderBuckets(d) {
    document.getElementById('buckets').innerHTML = d.buckets.map((b, i) =>
      '<div class="bucket"><span class="bi">' + i + '</span>' + (b.length ? b.map(e => '<span class="ent' + (e.id === selected ? ' sel' : '') + '">' + esc(e.id) + ' to ' + e.heapIndex + '</span>').join('') : '<span class="muted">empty</span>') + '</div>').join('');
  }

  document.getElementById('rf').addEventListener('click', load);
  document.getElementById('dp').addEventListener('click', async () => {
    try { const r = await api('POST', '/api/dispatch'); toast(r.ticket.id + ' resolved. The heap re-balanced.'); } catch (e) { toast(e.message, 'error'); }
    load();
  });
  load();
})();

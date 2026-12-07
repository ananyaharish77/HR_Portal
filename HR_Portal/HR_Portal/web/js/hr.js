/* hr.js - Dashboard, Requests, Ticket detail, Overdue, Priority and Audit log pages */

async function pageDashboard(main) {
  main.innerHTML = pageHead('Dashboard', 'The next urgent complaint and the state of the queue.') + '<div id="out"></div>';
  const out = document.getElementById('out');
  async function load() {
    try {
      const s = await api('GET', '/api/stats');
      let h = '';
      h += '<div class="stats"><div class="stat"><b>' + s.pending + '</b>Pending</div><div class="stat' + (s.overdue ? ' alert' : '') + '"><b>' + s.overdue +
        '</b>Overdue</div><div class="stat' + (s.dueSoon ? ' alert' : '') + '"><b>' + s.dueSoon + '</b>Due within 24 hours</div><div class="stat"><b>' + s.resolved +
        '</b>Resolved</div></div>';
      if (s.top) {
        const t = s.top;
        h += '<div class="card spot p-' + esc(t.priority.toLowerCase()) + '"><h2>Next urgent</h2><div><span class="id">' + esc(t.id) + '</span>' + badge(t) +
          '</div><div class="meta"><span>' + esc(t.employeeName) + ', ' + esc(t.tierName) + '</span><span>' +
          esc(TYPE_LABEL[t.requestType]) + '</span><span>Due ' + fmtDate(t.dueDate) + '</span><span>' + slaChip(t) + '</span></div><p>' + esc(t.description) +
          '</p><div class="actions"><button class="btn primary" id="dispatchBtn">Dispatch and mark resolved</button><a class="btn" href="/hr/ticket.html?id=' +
          encodeURIComponent(t.id) + '">Open ticket</a>' + '</div></div>';
      } else h += '<div class="card empty"><h2>The queue is clear</h2><p>New complaints will appear here as employees submit them.</p></div>';
      h += '<div class="card"><h3>Update priorities</h3><p class="muted">Recalculates every ticket\'s due-date urgency so old tickets rise as deadlines approach.</p>' +
        '<div class="actions"><button class="btn" id="refreshBtn">Refresh priorities</button></div></div>';
      out.innerHTML = h;
      tickSla();
      const d = document.getElementById('dispatchBtn');
      if (d) d.addEventListener('click', async () => {
        d.disabled = true;
        try { const r = await api('POST', '/api/dispatch'); toast(r.ticket.id + ' resolved.'); }
        catch (e) { toast(e.message, 'error'); }
        load();
      });
      document.getElementById('refreshBtn').addEventListener('click', async () => {
        try { const r = await api('POST', '/api/refresh-scores'); toast('Updated ' + r.updated + ' tickets.'); } catch (e) { toast(e.message, 'error'); }
        load();
      });
    } catch (e) { showError(out, e); }
  }
  load();
}

async function pageQueue(main) {
  main.innerHTML = pageHead('Requests', 'Highest priority first. Rows flash when their position changes.') +
    '<div class="card row"><div class="field"><label for="ft">Request type</label><select id="ft"><option value="">All types</option>' +
    Object.entries(TYPE_LABEL).map(p => '<option value="' + p[0] + '">' + p[1] + '</option>').join('') + '</select></div>' +
    '<div class="field"><label for="fr">Position tier</label><select id="fr"><option value="0">All tiers</option>' +
    TIERS.map(p => '<option value="' + p[0] + '">' + p[1] + '</option>').join('') + '</select></div>' +
    '<button class="btn" id="rf">Refresh</button></div><div id="out"></div>';
  const out = document.getElementById('out');
  async function load() {
    const t = document.getElementById('ft').value, r = document.getElementById('fr').value;
    try {
      const d = await api('GET', '/api/queue?type=' + t + '&tier=' + r);
      const prev = JSON.parse(sessionStorage.getItem('prevRanks') || '{}');
      out.innerHTML = '<p class="muted">' + d.count + ' of ' + d.queueSize + ' pending tickets shown.</p>' +
        ticketTable(d.tickets, { rank: true, link: true, moved: prev, empty: 'No pending tickets match these filters.' });
      d.tickets.forEach(x => { prev[x.id] = x.rank; });
      sessionStorage.setItem('prevRanks', JSON.stringify(prev));
      tickSla();
    } catch (e) { showError(out, e); }
  }
  ['ft', 'fr'].forEach(id => document.getElementById(id).addEventListener('change', load));
  document.getElementById('rf').addEventListener('click', load);
  load();
  setInterval(load, 15000);
}

async function pageTicket(main) {
  const id = (new URLSearchParams(location.search).get('id') || '').toUpperCase();
  main.innerHTML = pageHead('Ticket ' + id, 'Escalate or modify this complaint. Its position in the queue updates automatically.') + '<div id="out"></div>';
  const out = document.getElementById('out');
  async function load(msg) {
    try {
      const d = await api('GET', '/api/ticket/' + encodeURIComponent(id));
      const t = d.ticket;
      let form = '';
      if (t.status === 'PENDING') {
        const dd = String(t.dueDate), iso = dd.slice(0, 4) + '-' + dd.slice(4, 6) + '-' + dd.slice(6, 8);
        form = '<form class="card" id="ef"><h2>Escalate or modify</h2><div class="grid2"><div class="field"><label for="imp">Importance</label><select id="imp">' +
          opts(IMPORTANCE, t.importance) + '</select></div><div class="field"><label for="due">SLA due date</label><input type="date" id="due" value="' + iso +
          '"></div></div><div class="actions"><button class="btn primary" type="submit">Save and re-rank</button>' + '</div></form>';
      }
      out.innerHTML = (msg || '') + ticketCard(t) + form + '<p><a href="/hr/queue.html">Back to requests</a></p>';
      tickSla();
      const ef = document.getElementById('ef');
      if (ef) ef.addEventListener('submit', async ev => {
        ev.preventDefault();
        try {
          const r = await api('PUT', '/api/ticket/' + encodeURIComponent(id), { importance: Number(document.getElementById('imp').value), dueDate: document.getElementById('due').value });
          const dir = r.newRank < r.oldRank ? 'moved up' : r.newRank > r.oldRank ? 'moved down' : 'kept its position';
          const prev = JSON.parse(sessionStorage.getItem('prevRanks') || '{}'); prev[id] = r.oldRank; sessionStorage.setItem('prevRanks', JSON.stringify(prev));
          load('<div class="card result"><b>' + esc(id) + ' ' + dir + ': rank ' + r.oldRank + ' to ' + r.newRank + '</b></div>');
        } catch (e) { toast(e.message, 'error'); }
      });
    } catch (e) { showError(out, e); }
  }
  load();
}

async function pageBreaches(main) {
  main.innerHTML = pageHead('Overdue', 'Tickets already past their deadline or due within 24 hours.') + '<div id="out"></div>';
  const out = document.getElementById('out');
  try {
    const d = await api('GET', '/api/breaches');
    out.innerHTML = '<div class="stats"><div class="stat alert"><b>' + d.overdue + '</b>Overdue</div><div class="stat"><b>' + d.dueSoon + '</b>Due within 24 hours</div></div>' +
      ticketTable(d.tickets, { rank: true, link: true, empty: 'No tickets are overdue or close to their deadline.' });
    tickSla();
  } catch (e) { showError(out, e); }
}

async function pageTopK(main) {
  main.innerHTML = pageHead('Priority', 'The highest-priority pending requests. Choose how many to show.') +
    '<form class="card row" id="f"><div class="field"><label for="k">How many (K)</label><input type="number" id="k" min="1" max="100" value="5"></div>' +
    '<div class="field"><label for="ft">Request type</label><select id="ft"><option value="">All types</option>' + Object.entries(TYPE_LABEL).map(p => '<option value="' + p[0] + '">' + p[1] + '</option>').join('') + '</select></div>' +
    '<div class="field"><label for="fr">Position tier</label><select id="fr"><option value="0">All tiers</option>' + TIERS.map(p => '<option value="' + p[0] + '">' + p[1] + '</option>').join('') + '</select></div>' +
    '<button class="btn primary" type="submit">Run report</button></form><div id="out"></div>';
  const out = document.getElementById('out');
  async function run() {
    try {
      const d = await api('GET', '/api/topk?k=' + document.getElementById('k').value + '&type=' + document.getElementById('ft').value + '&tier=' + document.getElementById('fr').value);
      out.innerHTML = ticketTable(d.tickets, { rank: true, link: true, empty: 'No pending tickets match.' });
      tickSla();
    } catch (e) { showError(out, e); }
  }
  document.getElementById('f').addEventListener('submit', ev => { ev.preventDefault(); run(); });
  run();
}

async function pageAudit(main) {
  main.innerHTML = pageHead('Audit log', 'Every resolved or withdrawn ticket, newest first.') + '<div id="out"></div>';
  const out = document.getElementById('out');
  try {
    const d = await api('GET', '/api/audit?n=200');
    const rows = d.lines.slice().reverse().map(l => {
      const m = l.match(/^\[(.+?)\] (\w+) ticket=(\S+) by=(\S+) score=(\d+) queue_size_after=(\d+)/);
      return m ? '<tr><td>' + esc(m[1]) + '</td><td>' + esc(m[2].toLowerCase()) + '</td><td><b>' + esc(m[3]) + '</b></td><td>' + esc(m[4]) + '</td><td class="num">' + m[6] + '</td></tr>'
        : '<tr><td colspan="5">' + esc(l) + '</td></tr>';
    }).join('');
    out.innerHTML = rows ? '<div class="table-wrap"><table><thead><tr><th>When</th><th>Event</th><th>Ticket</th><th>By</th><th>Queue after</th></tr></thead><tbody>' + rows + '</tbody></table></div>'
      : '<div class="card empty">Nothing has been resolved yet. Dispatch a ticket from the dashboard and it will appear here.</div>';
  } catch (e) { showError(out, e); }
}

(function () {
  if (document.body.dataset.role !== 'HR') return;
  const main = renderShell();
  if (!main) return;
  const page = document.body.dataset.page;
  const pages = { dashboard: pageDashboard, queue: pageQueue, ticket: pageTicket, breaches: pageBreaches, topk: pageTopK, audit: pageAudit };
  if (pages[page]) pages[page](main);
})();

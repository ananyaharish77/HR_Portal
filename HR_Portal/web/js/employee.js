/* employee.js - Submit, Track and My tickets pages */
function pageSubmit(main, user) {
  main.innerHTML = pageHead('Submit a complaint', 'Tell HR what happened. The priority score is calculated for you and your ticket joins the queue immediately.') +
    '<form class="card" id="f" novalidate><div class="grid2">' +
    '<div class="field"><label for="tier">Your position</label><select id="tier">' + opts(TIERS, 2) + '</select></div>' +
    '<div class="field"><label for="type">Request type</label><select id="type">' + opts(Object.entries(TYPE_LABEL), 'PAYROLL') + '</select></div>' +
    '<div class="field"><label for="imp">How serious is it?</label><select id="imp">' + opts(IMPORTANCE, 3) + '</select></div>' +
    '<div class="field"><label for="due">Resolve by</label><input type="date" id="due" min="' + isoDate(0) + '" value="' + isoDate(7) + '"><div class="hint">The date you need an answer by (your SLA deadline).</div></div></div>' +
    '<div class="field"><label for="desc">What happened?</label><textarea id="desc" maxlength="250" placeholder="Describe the issue in a few sentences"></textarea></div>' +
    '<div class="actions"><button class="btn primary" type="submit">Submit complaint</button><span class="muted">Submitting as ' + esc(user.name) + ' (' + esc(user.userID) + ')</span></div></form><div id="out"></div>';
  document.getElementById('f').addEventListener('submit', async ev => {
    ev.preventDefault();
    const out = document.getElementById('out');
    try {
      const d = await api('POST', '/api/ticket', {
        positionTier: Number(document.getElementById('tier').value), requestType: document.getElementById('type').value,
        importance: Number(document.getElementById('imp').value), dueDate: document.getElementById('due').value,
        description: document.getElementById('desc').value.trim()
      });
      out.innerHTML = '<div class="card result"><h2>Complaint received</h2><p>Your ticket ID is <span class="big">' + esc(d.ticket.id) + '</span></p>' +
        '<p>Priority ' + badge(d.ticket) + ' with score <b class="num">' + d.ticket.score + '</b>. You are number <b class="num">' + d.ticket.rank +
        '</b> of ' + d.queueSize + ' in the queue.</p><div class="actions"><a class="btn primary" href="/employee/track.html?id=' + encodeURIComponent(d.ticket.id) +
        '">Track this ticket</a> ' + cx(d.complexity) + '</div></div>';
      document.getElementById('desc').value = '';
      tickSla();
      out.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
    } catch (e) { out.innerHTML = ''; toast(e.message || 'Could not submit.', 'error'); }
  });
}

function pageTrack(main) {
  main.innerHTML = pageHead('Track a ticket', 'Enter your ticket ID to see its status, queue position and time left.') +
    '<form class="card row" id="f"><div class="field"><label for="tid">Ticket ID</label><input id="tid" placeholder="T1001" autocomplete="off"></div>' +
    '<button class="btn primary" type="submit">Check status</button></form><div id="out"></div>';
  const out = document.getElementById('out'), input = document.getElementById('tid');
  let timer = null;
  async function load(id) {
    clearInterval(timer);
    try {
      const d = await api('GET', '/api/ticket/' + encodeURIComponent(id));
      const t = d.ticket;
      const w = t.status === 'PENDING' ? '<div class="actions"><button class="btn danger small" id="wd">Withdraw this ticket</button> ' + cx(d.complexity) + '</div>' : '<div>' + cx(d.complexity) + '</div>';
      out.innerHTML = ticketCard(t, w);
      tickSla();
      const wd = document.getElementById('wd');
      if (wd) wd.addEventListener('click', async () => {
        if (!confirm('Withdraw ticket ' + t.id + '? This cannot be undone.')) return;
        try { await api('DELETE', '/api/ticket/' + encodeURIComponent(t.id)); toast('Ticket ' + t.id + ' withdrawn.'); load(t.id); }
        catch (e) { toast(e.message, 'error'); }
      });
      if (t.status === 'PENDING') timer = setInterval(() => load(id), 20000);   /* keep rank fresh */
    } catch (e) { out.innerHTML = '<div class="card empty">' + esc(e.message || 'Not found.') + '</div>'; }
  }
  document.getElementById('f').addEventListener('submit', ev => { ev.preventDefault(); const v = input.value.trim().toUpperCase(); if (v) load(v); });
  const pre = new URLSearchParams(location.search).get('id');
  if (pre) { input.value = pre; load(pre); }
}

async function pageMyTickets(main) {
  main.innerHTML = pageHead('My tickets', 'Everything you have submitted, newest status first.') + '<div id="out"></div>';
  const out = document.getElementById('out');
  async function load() {
    try {
      const d = await api('GET', '/api/my-tickets');
      out.innerHTML = ticketTable(d.tickets, {
        empty: 'You have not submitted any complaints yet.',
        actions: t => t.status === 'PENDING' ? '<button class="btn danger small" data-wd="' + esc(t.id) + '">Withdraw</button>' : ''
      });
      tickSla();
      out.querySelectorAll('[data-wd]').forEach(b => b.addEventListener('click', async () => {
        if (!confirm('Withdraw ticket ' + b.dataset.wd + '?')) return;
        try { await api('DELETE', '/api/ticket/' + encodeURIComponent(b.dataset.wd)); toast('Ticket withdrawn.'); load(); }
        catch (e) { toast(e.message, 'error'); }
      }));
    } catch (e) { showError(out, e); }
  }
  load();
}

(function () {
  if (document.body.dataset.role !== 'EMPLOYEE') return;
  const main = renderShell();
  if (!main) return;
  const user = getUser(), page = document.body.dataset.page;
  if (page === 'submit') pageSubmit(main, user);
  else if (page === 'track') pageTrack(main);
  else if (page === 'mytickets') pageMyTickets(main);
  tickSla();
})();

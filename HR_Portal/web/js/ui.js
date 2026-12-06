/* ui.js - shared layout, formatting and table helpers */
function esc(s) {
  return String(s == null ? '' : s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
}

const TYPE_LABEL = { COMPLIANCE: 'Compliance / POSH', PAYROLL: 'Payroll', BENEFITS: 'Benefits', IT_ACCESS: 'IT access', LEAVE_POLICY: 'Leave / policy' };
const MONTHS = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];

function fmtDate(d) {
  const y = Math.floor(d / 10000), m = Math.floor(d / 100) % 100, day = d % 100;
  return day + ' ' + MONTHS[m - 1] + ' ' + y;
}

function fmtDuration(sec) {
  sec = Math.abs(Math.floor(sec));
  const d = Math.floor(sec / 86400), h = Math.floor(sec % 86400 / 3600), m = Math.floor(sec % 3600 / 60);
  if (d >= 1) return d + 'd ' + h + 'h';
  if (h >= 1) return h + 'h ' + m + 'm';
  return m + 'm';
}

function badge(t) { return '<span class="badge p-' + esc(t.priority.toLowerCase()) + '">' + esc(t.priority) + '</span>'; }

/* SLA chip with a live countdown; text refreshes every 30 s */
function slaChip(t) {
  if (t.status !== 'PENDING') return '<span class="chip closed">' + esc(t.status.toLowerCase()) + '</span>';
  const deadline = Math.floor(Date.now() / 1000) + t.secondsLeft;
  return '<span class="chip sla" data-deadline="' + deadline + '"></span>';
}

function tickSla() {
  const now = Math.floor(Date.now() / 1000);
  document.querySelectorAll('.sla').forEach(el => {
    const left = Number(el.dataset.deadline) - now;
    el.textContent = left < 0 ? 'OVERDUE ' + fmtDuration(left) : fmtDuration(left) + ' left';
    el.classList.toggle('urgent', left < 86400);
  });
}
setInterval(tickSla, 30000);

function cx(text) { return text ? '<span class="cx" title="Time complexity of this action">' + esc(text) + '</span>' : ''; }

function toast(msg, kind) {
  const box = document.getElementById('toasts');
  if (!box) return;
  const el = document.createElement('div');
  el.className = 'toast' + (kind === 'error' ? ' error' : '');
  el.textContent = msg;
  box.appendChild(el);
  setTimeout(() => el.remove(), kind === 'error' ? 6000 : 4000);
}

const NAV = {
  EMPLOYEE: [
    ['submit', '/employee/submit.html', 'Submit complaint'],
    ['track', '/employee/track.html', 'Track ticket'],
    ['mytickets', '/employee/my-tickets.html', 'My tickets']
  ],
  HR: [
    ['dashboard', '/hr/dashboard.html', 'Dashboard'],
    ['queue', '/hr/queue.html', 'Live queue'],
    ['breaches', '/hr/breaches.html', 'SLA breaches'],
    ['topk', '/hr/topk.html', 'Top-K report'],
    ['audit', '/hr/audit.html', 'Audit log'],
    ['scenarios', '/hr/scenarios.html', 'Scenario lab'],
    ['heap', '/hr/heap-viz.html', 'Heap visualiser']
  ]
};

/* builds sidebar + top bar and returns the <main> element */
function renderShell() {
  const role = document.body.dataset.role, page = document.body.dataset.page;
  const user = requireRole(role);
  if (!user) return null;
  const links = NAV[role].map(n => '<a href="' + n[1] + '"' + (n[0] === page ? ' class="active" aria-current="page"' : '') + '>' + n[2] + '</a>').join('');
  document.getElementById('shell').innerHTML =
    '<div class="app"><aside class="side"><div class="brand">HR Triage</div><nav>' + links + '</nav></aside>' +
    '<div class="content"><header class="top"><div class="who"><span class="role-pill">' + (role === 'HR' ? 'HR desk' : 'Employee') +
    '</span><span>' + esc(user.name) + ' (' + esc(user.userID) + ')</span></div><button class="btn ghost small" id="logoutBtn">Sign out</button></header>' +
    '<main id="main"></main></div></div><div id="toasts" aria-live="polite"></div>';
  document.getElementById('logoutBtn').addEventListener('click', logout);
  return document.getElementById('main');
}

function pageHead(title, sub) { return '<div class="page-head"><h1>' + esc(title) + '</h1>' + (sub ? '<p>' + esc(sub) + '</p>' : '') + '</div>'; }

/* ticket table. opts: {rank:bool, link:bool, actions:fn(ticket)->html, moved:{id:prevRank}} */
function ticketTable(list, opts) {
  opts = opts || {};
  if (!list.length) return '<div class="card empty">' + esc(opts.empty || 'No tickets to show.') + '</div>';
  let h = '<div class="table-wrap"><table><thead><tr>' + (opts.rank ? '<th>Rank</th>' : '<th>Ticket</th>');
  if (opts.rank) h += '<th>Ticket</th>';
  h += '<th>Employee</th><th>Request</th><th>Priority</th><th>Due</th><th>Status</th>' + (opts.actions ? '<th></th>' : '') + '</tr></thead><tbody>';
  for (const t of list) {
    let cls = 'p-' + t.priority.toLowerCase();
    if (opts.moved && opts.moved[t.id] != null && t.rank && opts.moved[t.id] !== t.rank) cls += t.rank < opts.moved[t.id] ? ' moved-up' : ' moved-down';
    const id = opts.link ? '<a href="/hr/ticket.html?id=' + encodeURIComponent(t.id) + '"><b>' + esc(t.id) + '</b></a>' : '<b>' + esc(t.id) + '</b>';
    h += '<tr class="' + cls + '">';
    h += opts.rank ? '<td class="num">' + (t.rank || '') + '</td><td>' + id + '</td>' : '<td>' + id + '</td>';
    h += '<td>' + esc(t.employeeName) + '<div class="sub">' + esc(t.tierName) + '</div></td>';
    h += '<td>' + esc(TYPE_LABEL[t.requestType] || t.requestType) + '<div class="sub">' + esc(t.description) + '</div></td>';
    h += '<td>' + badge(t) + ' <span class="num">' + t.score + '</span></td>';
    h += '<td>' + fmtDate(t.dueDate) + '<div>' + slaChip(t) + '</div></td>';
    h += '<td>' + esc(t.status.toLowerCase()) + '</td>';
    if (opts.actions) h += '<td>' + opts.actions(t) + '</td>';
    h += '</tr>';
  }
  return h + '</tbody></table></div>';
}

function showError(el, e) { el.innerHTML = '<div class="card empty">' + esc((e && e.message) || 'Something went wrong.') + '</div>'; }

/* ---- shared by both portals ---- */
const TIERS = [[1, 'Intern'], [2, 'Associate'], [3, 'Senior'], [4, 'Manager'], [5, 'Executive']];
const IMPORTANCE = [[1, '1 - Minor question'], [2, '2 - Low'], [3, '3 - Moderate'], [4, '4 - Serious'], [5, '5 - Critical']];

function isoDate(offsetDays) {
  const d = new Date(); d.setDate(d.getDate() + offsetDays);
  return d.getFullYear() + '-' + String(d.getMonth() + 1).padStart(2, '0') + '-' + String(d.getDate()).padStart(2, '0');
}

function opts(pairs, sel) { return pairs.map(p => '<option value="' + p[0] + '"' + (p[0] === sel ? ' selected' : '') + '>' + esc(p[1]) + '</option>').join(''); }

function ticketCard(t, extra) {
  return '<div class="card spot p-' + esc(t.priority.toLowerCase()) + '"><div><span class="id">' + esc(t.id) + '</span>' + badge(t) + '</div>' +
    '<div class="meta"><span>' + esc(TYPE_LABEL[t.requestType]) + '</span><span>' + esc(t.employeeName) + ', ' + esc(t.tierName) +
    '</span><span>Due ' + fmtDate(t.dueDate) + '</span><span>' + slaChip(t) + '</span></div>' +
    '<p>' + esc(t.description || 'No description given.') + '</p>' +
    '<div class="meta"><span>Priority score <b class="num">' + t.score + '</b></span><span>Status <b>' + esc(t.status.toLowerCase()) + '</b></span>' +
    (t.status === 'PENDING' ? '<span>Queue position <b class="num">' + t.rank + '</b></span>' : '') + '</div>' + (extra || '') + '</div>';
}


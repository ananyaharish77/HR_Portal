/* auth.js - session handling and the login form */
function getUser() {
  try { return JSON.parse(sessionStorage.getItem('user')); } catch (e) { return null; }
}

function requireRole(role) {
  const u = getUser();
  if (!u || !sessionStorage.getItem('token')) { location.href = '/login.html?role=' + (role || ''); return null; }
  if (role && u.role !== role) { location.href = u.role === 'HR' ? '/hr/dashboard.html' : '/employee/submit.html'; return null; }
  return u;
}

async function logout() {
  try { await api('POST', '/api/logout'); } catch (e) { /* already signed out */ }
  sessionStorage.clear();
  location.href = '/';
}

function initLogin() {
  const params = new URLSearchParams(location.search);
  const want = (params.get('role') || '').toUpperCase();
  const title = document.getElementById('loginTitle');
  if (want === 'HR') title.textContent = 'HR portal sign in';
  else if (want === 'EMPLOYEE') title.textContent = 'Employee portal sign in';
  const form = document.getElementById('loginForm');
  const err = document.getElementById('loginError');
  form.addEventListener('submit', async (ev) => {
    ev.preventDefault();
    err.textContent = '';
    try {
      const d = await api('POST', '/api/login', {
        userID: document.getElementById('userID').value.trim(),
        password: document.getElementById('password').value
      });
      if (want && d.role !== want) {
        await api('POST', '/api/logout').catch(() => {});
        sessionStorage.clear();
        err.textContent = want === 'HR' ? 'That account is not an HR account.' : 'HR accounts sign in through the HR portal.';
        return;
      }
      sessionStorage.setItem('token', d.token);
      sessionStorage.setItem('user', JSON.stringify({ userID: d.userID, name: d.name, role: d.role }));
      location.href = d.role === 'HR' ? '/hr/dashboard.html' : '/employee/submit.html';
    } catch (e) { err.textContent = e.message || 'Sign in failed.'; }
  });
}
if (document.body.dataset.page === 'login') initLogin();

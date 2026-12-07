/* api.js - one fetch wrapper for every call to the C server */
async function api(method, path, body) {
  const opts = { method, headers: { 'Content-Type': 'application/json' } };
  const token = sessionStorage.getItem('token');
  if (token) opts.headers['Authorization'] = 'Bearer ' + token;
  if (body !== undefined) opts.body = JSON.stringify(body);
  let res;
  try { res = await fetch(path, opts); }
  catch (e) { throw { ok: false, message: 'Cannot reach the server. Is hrtriage still running?' }; }
  let data;
  try { data = await res.json(); } catch (e) { data = { ok: false, message: 'The server sent an unreadable reply.' }; }
  if (res.status === 401 && path !== '/api/login') {
    sessionStorage.clear();
    location.href = '/login.html';
    throw data;
  }
  if (!data.ok) throw data;
  return data;
}

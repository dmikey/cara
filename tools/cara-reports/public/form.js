'use strict';
const el = id => document.getElementById(id);
const fragment = new URLSearchParams(location.hash.slice(1));
const local = location.protocol === 'file:' && window.webkit?.messageHandlers?.caraReport;
if (!local) history.replaceState(null, '', '/');
el('expand').onclick = () => {
  el('metrics').hidden = !el('metrics').hidden;
  el('expand').setAttribute('aria-expanded',String(!el('metrics').hidden));
};
el('include').onchange = () => {
  if (!el('include').checked && !el('metrics').hidden) el('expand').click();
};
const nonce = Array.from(crypto.getRandomValues(new Uint8Array(16)), x => x.toString(16).padStart(2,'0')).join('');
let draft, screenshot = '', generation = 0;
const prefix = 'data:image/jpeg;base64,';
function heading(title, hint) {
  el('title').textContent = title;
  el('hint').textContent = hint;
  el('error').textContent = '';
  el('title').focus();
  window.scrollTo(0,0);
}
function display(report) {
  el('details').hidden = true;
  el('review').hidden = false;
  el('name').textContent = report.game;
  el('story').textContent = report.description;
  el('info').hidden = !report.diagnostics;
  el('tech').textContent = report.diagnostics;
  el('photo').hidden = !report.screenshot;
  if (report.screenshot) el('photo').src = prefix + report.screenshot;
  else el('photo').removeAttribute('src');
}
async function post(path, data) {
  if (local) return local.postMessage(data);
  const response = await fetch('/api/' + path, {method:'POST', credentials:'omit', redirect:'error',
    headers:{'Content-Type':'application/json'}, body:JSON.stringify(data)});
  if (!response.ok) throw Error(String(response.status));
  return response.json();
}
function clearPhoto() {
  generation++;
  screenshot = '';
  el('thumb').removeAttribute('src');
  el('remove').hidden = el('thumb').hidden = true;
  el('file').value = '';
  el('pickText').textContent='Add screenshot';
  el('next').disabled = false;
  el('error').textContent = '';
}
el('remove').onclick = clearPhoto;
el('file').onchange = async () => {
  const file = el('file').files[0];
  clearPhoto();
  if (!file) return;
  const current = generation;
  el('next').disabled = true;
  try {
    if (file.size > 20000000 || !['image/jpeg','image/png','image/webp'].includes(file.type)) throw Error();
    const image = new Image();
    const url = URL.createObjectURL(file);
    try {
      image.src = url;
      await image.decode();
      if (generation !== current) return;
      const scale = Math.min(1,1600 / Math.max(image.width,image.height));
      const canvas = document.createElement('canvas');
      canvas.width = Math.max(1,Math.round(image.width*scale));
      canvas.height = Math.max(1,Math.round(image.height*scale));
      canvas.getContext('2d').drawImage(image,0,0,canvas.width,canvas.height);
      const jpeg = canvas.toDataURL('image/jpeg',.82);
      if (!jpeg.startsWith(prefix) || jpeg.length > 1800000) throw Error();
      screenshot = jpeg.slice(prefix.length);
      el('pickText').textContent='Change screenshot';
    el('thumb').src = jpeg;
      el('remove').hidden = el('thumb').hidden = false;
    } finally { URL.revokeObjectURL(url); }
  } catch {
    if (generation === current) el('error').textContent='Choose a smaller PNG, JPEG or WebP screenshot.';
  } finally { if (generation === current) el('next').disabled = false; }
};
el('details').onsubmit = event => {
  event.preventDefault();
  if (el('next').disabled) return;
  const game = el('game').value.trim() || (local ? 'Unidentified game' : '');
  draft = {nonce, screenshot, game, description:el('description').value.trim(),
    diagnostics:el('include').checked ? el('diagnostics').value.trim() : ''};
  if (!draft.game || !draft.description) { el('error').textContent=local ? 'Tell us what happened.' : 'Enter the game and a description.'; return; }
  if (el('category').value) draft.description = '[' + el('category').value + '] ' + draft.description;
  display(draft);
  heading('Review your report','Check your details and screenshot before sending.');
};
el('edit').onclick = () => {
  el('review').hidden = true;
  el('details').hidden = false;
  heading('Did Your Game Break? We Will Fix It!','Make your changes, then review the report again.');
};
el('send').onclick = async () => {
  el('send').disabled = el('edit').disabled = true;
  try {
    const result = await post('reports',{...draft,reviewed:true});
    el('review').hidden = true;
    heading('Report received','Thank you. Your reference is ' + result.ticket + '.');
  } catch (e) {
    el('error').textContent = e.message === '429' ? 'Too many reports. Please try again later.' :
      'Couldn’t confirm delivery. Your draft is still here. Please try again.';
    el('send').disabled = el('edit').disabled = false;
  }
};
if (local) {
  el('game').required = false;
  el('game').value = Array.from(window.caraDraft.game || 'Unidentified game').slice(0,120).join('');
  el('game').placeholder = 'Unidentified game';
  el('diagnostics').value = window.caraDraft.details;
  if (window.caraDraft.photo) {
    screenshot = window.caraDraft.photo;
    el('pickText').textContent='Change screenshot';
    el('thumb').src = prefix + screenshot;
    el('remove').hidden = el('thumb').hidden = false;
  }
  delete window.caraDraft;
} else if (fragment.has('view')) {
  el('actions').hidden = el('details').hidden = true;
  heading('Opening report…','');
  post('view',{token:fragment.get('view')}).then(report=>{
    display(report);
    heading('Game report','Private · ' + report.ticket);
  }).catch(()=>heading('Report unavailable','The private link may have expired.'));
} else {
  el('diagnostics').value = (fragment.get('diagnostics') || '').slice(0,8192);
}

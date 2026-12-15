#pragma once
// Webova stranka testera, ulozena priamo v programe
static const char STRANKA[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="sk"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>CAN tester</title><style>
:root{color-scheme:light dark;--b:#f6f7f8;--k:#fff;--t:#1b2126;--o:#c9d0d6;--a:#0b6b57}
@media(prefers-color-scheme:dark){:root{--b:#14181b;--k:#1e2428;--t:#e6eaed;--o:#3b444b;--a:#1c8a71}}
*{box-sizing:border-box}body{margin:0 auto;max-width:760px;padding:20px;background:var(--b);color:var(--t);font:16px system-ui,sans-serif}
h1{font-size:22px;margin:0 0 16px}form{display:flex;flex-wrap:wrap;gap:8px;align-items:end;margin-bottom:12px}
label{display:grid;gap:4px;font-size:14px}select,input,button{font:inherit;padding:9px 10px;border:1px solid var(--o);border-radius:6px;background:var(--k);color:var(--t)}
input[type=number]{width:96px}#c{flex:1;min-width:200px;font-family:ui-monospace,monospace}
button{background:var(--a);border-color:var(--a);color:#fff;cursor:pointer}
pre{background:var(--k);border:1px solid var(--o);border-radius:6px;padding:12px;height:50vh;overflow:auto;white-space:pre-wrap;font:14px/1.5 ui-monospace,monospace;margin:0}
[hidden]{display:none}</style></head><body>
<h1>CAN tester</h1>
<form id="f"><label>Čo poslať<select id="typ"><option value="vypinac">Vypínač<option value="teplota">Teplota<option value="pir">PIR<option value="rele">Stav relé modulu<option value="prikaz">Príkaz pre relé modul<option value="heartbeat">Heartbeat</select></label>
<label>Uzol<input id="uzol" type="number" min="1" max="15" value="1" required></label>
<label data-t="vypinac">Tlačidlo<select id="tl"><option>1<option>2<option>3<option>4</select></label>
<label data-t="vypinac">Akcia<select id="ak"><option>klik<option>dvojklik<option value="dlhe">dlhé</select></label>
<label data-t="teplota">°C<input id="st" type="number" step="0.01" min="-55" max="125" value="21.5" required></label>
<label data-t="teplota">Vlhkosť %<input id="vl" type="number" step="0.01" min="0" max="100" value="45"></label>
<label data-t="pir">Stav<select id="pi"><option>pohyb<option value="klud">kľud</select></label>
<label data-t="rele prikaz">Stav<select id="rs"><option>on<option>off</select></label>
<label data-t="heartbeat">Verzia<input id="ve" size="8" value="1.0.0" required></label>
<button>Poslať</button></form>
<form id="g"><input id="c" aria-label="Príkaz" placeholder="vypinac 1 2 klik" autocomplete="off" autocapitalize="off" spellcheck="false"><button>Odoslať príkaz</button></form>
<pre id="l" aria-live="polite"></pre>
<script>
const $=i=>document.getElementById(i),hist=[];let od=0,hi=0,bezi=false;
const pis=t=>{const l=$('l'),dole=l.scrollHeight-l.scrollTop-l.clientHeight<40;l.textContent+=t;if(dole)l.scrollTop=l.scrollHeight};
async function log(){if(bezi)return;bezi=true;try{const r=await fetch('/log?od='+od),n=+r.headers.get('X-Dalsi'),t=await r.text();od=n;if(t)pis(t);document.title='CAN tester'}catch(e){document.title='(odpojené) CAN tester'}bezi=false}
async function posli(p){try{await fetch('/cmd',{method:'POST',headers:{'Content-Type':'text/plain'},body:p});await log()}catch(e){pis('Tester neodpovedá, skontroluj napájanie a WiFi\n')}}
function typ(){document.querySelectorAll('[data-t]').forEach(e=>{e.hidden=!e.dataset.t.split(' ').includes($('typ').value);e.querySelectorAll('input').forEach(i=>i.disabled=e.hidden)})}
$('typ').onchange=typ;typ();
$('f').onsubmit=e=>{e.preventDefault();const t=$('typ').value,v=i=>$(i).value;posli([t,v('uzol'),...({vypinac:[v('tl'),v('ak')],teplota:[v('st'),v('vl')],pir:[v('pi')],rele:[v('rs')],prikaz:[v('rs')],heartbeat:[v('ve')]})[t]].join(' '))};
$('g').onsubmit=e=>{e.preventDefault();const p=$('c').value.trim();if(!p)return;hist.push(p);hi=hist.length;$('c').value='';posli(p)};
$('c').onkeydown=e=>{const d=e.key=='ArrowUp'?-1:e.key=='ArrowDown'?1:0;if(!d)return;e.preventDefault();hi=Math.max(0,Math.min(hist.length,hi+d));$('c').value=hist[hi]||''};
setInterval(log,1000);log();
</script></body></html>)HTML";

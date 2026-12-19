// End-to-end check of the web page in headless Chrome, emulating a phone with real touch events.
// usage: node --experimental-websocket tests/test_browser.js <url> [screenshot.png]
const { spawn } = require('child_process'), fs = require('fs'), os = require('os'), path = require('path');
const [url, shot] = process.argv.slice(2);
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'wuming-chrome-'));
const chrome = spawn('google-chrome', ['--headless=new', '--remote-debugging-port=9377', '--mute-audio', '--no-first-run',
  '--autoplay-policy=no-user-gesture-required', `--user-data-dir=${dir}`, 'about:blank'], { stdio: 'ignore' });
const sleep = ms => new Promise(r => setTimeout(r, ms));
let fails = 0;
const check = (ok, msg) => { console.log((ok ? '  ok   ' : ' FAIL  ') + msg); fails += !ok; };
(async () => {
  let page;
  for (let i = 0; i < 50 && !page; i++) {
    await sleep(200);
    page = await fetch('http://127.0.0.1:9377/json').then(r => r.json()).then(l => l.find(t => t.type === 'page')).catch(() => null);
  }
  const ws = new WebSocket(page.webSocketDebuggerUrl);
  await new Promise(r => ws.onopen = r);
  let id = 0; const wait = new Map();
  ws.onmessage = e => { const m = JSON.parse(e.data); wait.get(m.id)?.(m); };
  const cmd = (method, params = {}) => new Promise(r => { wait.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
  const js = async e => (await cmd('Runtime.evaluate', { expression: e, returnByValue: true, awaitPromise: true })).result.result.value;
  const peak = () => js(`new Promise(r => { let m = 0, n = 0; const b = new Float32Array(2048);
    const t = setInterval(() => { if (analyser) { analyser.getFloatTimeDomainData(b); for (const v of b) m = Math.max(m, Math.abs(v)); }
      if (++n === 12) { clearInterval(t); r(m); } }, 50); })`);
  const touch = (type, x, y) => cmd('Input.dispatchTouchEvent', { type, touchPoints: type === 'touchEnd' ? [] : [{ x, y }] });
  const tap = async sel => {
    const [x, y] = await js(`(() => { const e = document.querySelector('${sel}'); e.scrollIntoView({block:'center'}); const r = e.getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2]; })()`);
    await touch('touchStart', x, y); await touch('touchEnd'); await sleep(300);
  };
  await cmd('Emulation.setDeviceMetricsOverride', { width: 390, height: 844, deviceScaleFactor: 2, mobile: true });
  await cmd('Emulation.setTouchEmulationEnabled', { enabled: true });
  await cmd('Page.enable');
  await cmd('Page.navigate', { url });
  await sleep(3500);
  check(await js(`document.querySelector('#presets .on')?.dataset.name`) === '01_eyck_dlev', 'default template loads from presets/');
  check(await js(`document.documentElement.scrollWidth <= 390`), 'no horizontal overflow at phone width');
  check(await js('p.polish_on === 1'), 'default template has the polish group on');
  await touch('touchStart', 190, 180);
  await sleep(1500);
  check(await peak() > 0.02, 'touching the pad makes sound');
  await touch('touchMove', 320, 180);
  await sleep(900);
  const f = await js('state.f0');
  check(f > 600 && f < 900, `dragging right raises the pitch (${Math.round(f)} Hz)`);
  await touch('touchEnd');
  await sleep(2500);
  check(await peak() < 0.003, 'lifting the finger fades to silence');
  const multi = (type, pts) => cmd('Input.dispatchTouchEvent', { type, touchPoints: pts.map(([id, x]) => ({ id, x, y: 180 })) });
  const sounding = () => js('state.voices.filter(v => v[1] > 0.01).map(v => Math.round(v[0])).sort((a, b) => a - b)');
  await multi('touchStart', [[1, 90]]);
  await multi('touchStart', [[1, 90], [2, 200]]);
  await multi('touchStart', [[1, 90], [2, 200], [3, 310]]);
  await sleep(1500);
  let v = await sounding();
  check(v.length === 3 && v[0] < v[1] && v[1] < v[2], `three fingers = three voices (${v.join(', ')} Hz)`);
  if (shot) {
    const r = await cmd('Page.captureScreenshot'); fs.writeFileSync(shot.replace('.png', '-touch.png'), Buffer.from(r.result.data, 'base64'));
  }
  await multi('touchMove', [[1, 90], [2, 250], [3, 310]]);
  await sleep(900);
  const moved = await sounding();
  check(moved.length === 3 && moved[0] === v[0] && moved[1] > v[1] + 30 && moved[2] === v[2], `moving one finger bends only its own voice (${moved.join(', ')} Hz)`);
  await cmd('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
  await sleep(2500);
  check((await sounding()).length === 0 && await js('fingers.size') === 0 && await peak() < 0.003, 'lifting all fingers silences every voice');
  for (const s of ['09_bang_chhun_hong', '10_u_ia_hue', '08_ave_verum', '02_swan', '03_vocalise', '07_shchedryk_arr', '04_going_home']) {
    await tap(`#songs button[data-name="${s}"]`);
    for (let i = 0; i < 40 && await js('playing') !== s; i++) await sleep(200);
    await sleep(900);
    check(await js('playing') === s && await peak() > 0.02, `song ${s} plays`);
    if (s === '08_ave_verum') {
      await sleep(1500);
      check((await sounding()).length === 4, 'Ave verum shows four voices');
      if (shot) { const r = await cmd('Page.captureScreenshot'); fs.writeFileSync(shot.replace('.png', '-ave.png'), Buffer.from(r.result.data, 'base64')); }
    }
  }
  if (shot) {
    await js('scrollTo(0,0)'); await sleep(400);
    const r = await cmd('Page.captureScreenshot'); fs.writeFileSync(shot, Buffer.from(r.result.data, 'base64'));
  }
  for (const n of ['02_eyck_dry', '03_eyck_echo', '04_cello_ish', '09_violin', '05_voice_ish', '07_clarinet', '06_flute_ish', '08_musical_saw']) {
    await tap(`#presets button[data-name="${n}"]`);
    for (let i = 0; i < 40 && await js(`document.querySelector('#presets .on').dataset.name`) !== n; i++) await sleep(200);
    check(await js(`document.querySelector('#presets .on').dataset.name`) === n && await peak() > 0.01, `instrument ${n} sounds, song keeps running`);
  }
  await tap('#presets button[data-name="01_eyck_dlev"]');
  for (let i = 0; i < 40 && !await js('p.polish_on === 1'); i++) await sleep(200);
  await sleep(800);
  check(await js('!!revs.tail') && await peak() > 0.01, 'polish on: long tail reverb is running');
  await tap('#polish_on');
  await sleep(1200);
  check(await js('p.polish_on === 0 && !revs.tail') && await peak() > 0.01, 'polish off: tail reverb is gone, sound continues');
  await tap('#presets button[data-name="08_musical_saw"]');
  for (let i = 0; i < 40 && !await js('p.vib_depth === 65'); i++) await sleep(200);
  check(await js('p.vib_depth === 65 && p.glide_ms === 170 && exprKey === "6.3,65,170"'), 'instrument brings its own vibrato and glide');
  await tap('#songs button[data-name="04_going_home"]');
  await sleep(4500);
  check(await js('playing === null') && await peak() < 0.01, 'tapping the song again stops it');
  await tap('#songs button[data-name="10_u_ia_hue"]');
  check(await js('location.hash') === '#u-ia-hue', 'picking a song puts its link in the address bar');
  const open = async (query, hash) => {
    await cmd('Page.navigate', { url: url + '?' + query + hash });
    await sleep(5000);
  };
  await open('a', '#bang-chhun-hong');
  check(await js(`playing === '09_bang_chhun_hong' && document.querySelector('#gate').hidden`) && await peak() > 0.02, 'a #link plays at once when autoplay is allowed');
  await open('b', '#' + encodeURIComponent('雨夜花'));
  check(await js(`playing === '10_u_ia_hue'`), 'a link with the Chinese title works too');
  await open('c', '#no-such-song');
  check(await js(`playing === null && document.querySelector('#gate').hidden`), 'an unknown #link does nothing');
  const link = (...a) => '#' + require('child_process').execFileSync('node', [path.join(__dirname, 'link.js'.replace('link.js', '../tools/link.js')), ...a], { encoding: 'utf8' }).trim().split('#')[1];
  await open('s', link(path.join(__dirname, '../songs/10_u_ia_hue.song')));
  check(await js(`playing?.startsWith('s=1.') && song.parts.length === 4 && song.title === '雨夜花'`) && await peak() > 0.02, 'a #s= link carries a four-part song and plays it');
  const perfFile = path.join(dir, 'glide.perf');
  fs.writeFileSync(perfFile, Array.from({ length: 800 }, (_, i) => `${(220 * 2 ** (i / 800)).toFixed(3)} 0.6`).join('\n'));
  await open('c', link(perfFile, '--seconds', '8'));
  check(await js(`playing?.startsWith('c=1.') && song.curve.f0.length === 900`) && await peak() > 0.02, 'a #c= link carries a performance curve and plays it');
  check(await js(`Math.abs(1200 * Math.log2(song.curve.f0[400] / (220 * Math.SQRT2))) < 6`), 'the decoded curve is within a few cents of the source');
  await open('e', '#c=1.this-is-not-valid');
  check(await js(`playing === null && document.querySelector('#err').textContent.length > 0 && document.querySelectorAll('#songs button').length === 7`), 'a broken link shows an error and leaves the page working');
  await cmd('Page.addScriptToEvaluateOnNewDocument', { source: `
    window.__locked = true;
    addEventListener('touchstart', () => window.__locked = false, true);
    const d = Object.getOwnPropertyDescriptor(BaseAudioContext.prototype, 'state');
    Object.defineProperty(BaseAudioContext.prototype, 'state', { get() { return window.__locked ? 'suspended' : d.get.call(this); } });` });
  await open('d', '#bang-chhun-hong');
  check(await js(`playing === null && !document.querySelector('#gate').hidden`), 'when autoplay is blocked a play button waits on the pad');
  if (shot) { const r = await cmd('Page.captureScreenshot'); fs.writeFileSync(shot.replace('.png', '-gate.png'), Buffer.from(r.result.data, 'base64')); }
  await tap('#gate');
  await sleep(2500);
  check(await js(`playing === '09_bang_chhun_hong' && document.querySelector('#gate').hidden && fingers.size === 0`) && await peak() > 0.02, 'one tap on it starts the song');
  await open('lang1', '');
  await js(`localStorage.setItem('wuming.lang', 'zh-Hans')`);
  await open('lang2', '#' + encodeURIComponent('望春風'));
  check(await js(`LANG === 'zh-Hans' && document.querySelector('#songs button').textContent === '▶ 望春风' && document.querySelector('h2').textContent === '歌' && document.documentElement.lang === 'zh-Hans' && document.querySelector('#gate').textContent === '▶ 点一下播放 望春风'`), 'saved language switches the whole page, and a Traditional-title link still finds the song');
  await js(`localStorage.setItem('wuming.lang', 'en')`);
  await open('lang3', '');
  check(await js(`document.querySelector('#presets button').textContent === 'Wuming' && document.querySelector('#polish_on').textContent === 'wuming effects: on'`), 'English page text');
  await js(`localStorage.removeItem('wuming.lang')`);
})().catch(e => { console.error(e); fails++; }).finally(async () => {
  chrome.kill(); await sleep(500);
  fs.rmSync(dir, { recursive: true, force: true });
  process.exit(fails ? 1 : 0);
});

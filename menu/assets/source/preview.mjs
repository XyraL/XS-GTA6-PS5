// Draws menu/docs/*.png from what the menu's own code draws. The fonts and icons are stand-ins, as the game has its own.
// Usage: node menu/assets/source/preview.mjs <frames.json> <out folder> [scene]   or   --widths <file>, before preview.cxx runs
import { writeFileSync, rmSync, mkdtempSync, readFileSync, readdirSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { tmpdir } from 'node:os';
const edge = process.env.EDGE ?? 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe';
const tmp = mkdtempSync(`${tmpdir()}/xs-pre-`), file = name => fileURLToPath(new URL(name, import.meta.url));
const run = (...args) => execFileSync(edge, ['--headless=new', '--disable-gpu', '--hide-scrollbars', `--user-data-dir=${tmp}/profile`, ...args], { timeout: 60000, stdio: ['ignore', 'pipe', 'ignore'], maxBuffer: 1 << 26 }).toString();
// The game's fonts by number: a similar one, its weight and its stretch
const fonts = { 30: ['Bahnschrift Condensed', 400, 75], 12: ['Bahnschrift SemiCondensed', 400, 87], 13: ['Bahnschrift SemiCondensed', 700, 87], 15: ['Segoe UI', 400, 100], 14: ['Segoe UI', 700, 100], 21: ['Georgia', 400, 100], 22: ['Consolas', 400, 100], 19: ['Impact', 400, 100], 26: ['Segoe Script', 700, 100] };
const css = n => { const [f, w, s] = fonts[n] ?? fonts[30]; return `font-family:'${f}';font-weight:${w};font-stretch:${s}%`; };
if (process.argv[2] === '--widths') {
  writeFileSync(`${tmp}/w.html`, `<body>${Object.keys(fonts).map(n => `<p id="f${n}" style="${css(n)};font-size:100px;white-space:pre"></p>`).join('')}<script>let o='';for(const n of [${Object.keys(fonts)}]){const p=document.getElementById('f'+n);o+=n;for(let c=32;c<127;c++){p.innerHTML='<span></span>';p.firstChild.textContent='|'+String.fromCharCode(c)+'|';const a=p.firstChild.getBoundingClientRect().width;p.firstChild.textContent='||';o+=' '+((a-p.firstChild.getBoundingClientRect().width)/100).toFixed(4)}o+='\\n'}document.body.innerHTML='<pre>'+o+'</pre>'</script>`);
  writeFileSync(process.argv[3], run('--dump-dom', pathToFileURL(`${tmp}/w.html`).href).match(/<pre>([^<]*)/)[1]);
} else {
  const image = name => `data:image/png;base64,${readFileSync(file(`../${name}.png`)).toString('base64')}`;
  const headers = readdirSync(file('../headers')).filter(f => f.endsWith('.png')).sort();
  const pictures = Object.fromEntries([1869375400, 1869375300].flatMap((first) => [ // the second is for the one beside another menu
    [`img://0/${first + 90}`, image('footer')], ...headers.map((f, i) => [`img://0/${first + 60 + i}`, first === 1869375300 && i === 0 ? image('online') : image(`headers/${f.slice(0, -4)}`)])]));
  const icons = Object.fromEntries([...readFileSync(file('../../../base/include/ol/icons.hpp'), 'utf8').matchAll(/uint32_t (\w+) = 0x([0-9a-f]{8});/g)].map(m => [parseInt(m[2], 16) | 0, m[1]]));
  const glyph = { bolt: '⚡', heart: '♥', weights: '🏋', star: '★', car: '🚘', pin: '📍', gun: '🔫', umbrella: '☂', backpack: '🎒', people: '👥', personSitting: '🧘', bomb: '💣', joystick: '🕹', toolbox: '🧰', starWrench: '✪', cards: '🂡', brush: '🖌', screen: '🖥', clock: '🕒', cross: '✖', carSport: '🏎', laptop: '💻', policeStation: '🚓', carSide: '🚗', lock: '🔒', person: '👤', cctv: '📹', raceFlag: '🏁', helicopter: '🚁', gunSmall: '🔫', trophy: '🏆', carKey: '🔑' };
  const button = { 9: '◂▸', 30: '✕', 31: '○', 32: '□', 33: '△', 34: 'L1', 36: 'R1', 16: 'L3', 25: 'R3', 35: 'L2', 37: 'R2' };
  const hex = n => '#' + (n >>> 0).toString(16).padStart(6, '0');
  let ids = 0, defs = '';
  const paths = draw => {
    let out = '', fill = '', d = '';
    for (const [name, ...a] of draw) {
      if (name === 'beginFill') fill = `fill="${hex(a[0])}" fill-opacity="${a[1] ?? 1}"`;
      else if (name === 'beginGradientFill') {
        const [colors, alphas, [w, h, turn, x, y]] = a, id = `g${ids++}`, cx = x + w / 2, cy = y + h / 2, dx = Math.cos(turn) * w / 2, dy = Math.sin(turn) * h / 2;
        defs += `<linearGradient id="${id}" gradientUnits="userSpaceOnUse" x1="${cx - dx}" y1="${cy - dy}" x2="${cx + dx}" y2="${cy + dy}"><stop stop-color="${hex(colors[0])}" stop-opacity="${alphas[0]}"/><stop offset="1" stop-color="${hex(colors[1])}" stop-opacity="${alphas[1]}"/></linearGradient>`;
        fill = `fill="url(#${id})"`;
      } else if (name === 'drawRoundRect') out += `<rect x="${a[0]}" y="${a[1]}" width="${Math.max(0, a[2])}" height="${Math.max(0, a[3])}" rx="${a[4] / 2}" ry="${a[5] / 2}" ${fill}/>`;
      else if (name === 'drawEllipse') out += `<ellipse cx="${a[0] + a[2] / 2}" cy="${a[1] + a[3] / 2}" rx="${a[2] / 2}" ry="${a[3] / 2}" ${fill}/>`;
      else if (name === 'moveTo') d = `M${a}`; else if (name === 'lineTo') d += `L${a}`;
      else if (name === 'endFill' && d) { out += `<path d="${d}Z" ${fill}/>`; d = ''; }
    }
    return out;
  };
  const text = o => {
    const align = o.html.match(/align="(\w+)"/)?.[1] ?? 'left', first = +(o.html.match(/size="(\d+)"/)?.[1] ?? 20);
    const spans = [...o.html.matchAll(/<font face="\$font(\d+)" size="(\d+)" color="(#\w+)">([^<]*)<\/font>/g)].map(m => `<tspan style="${css(m[1])};font-size:${m[2]}px" fill="${m[3]}">${m[4]}</tspan>`).join('');
    const x = align === 'left' ? o.x : align === 'right' ? o.x + o.w : o.x + o.w / 2;
    return `<text xml:space="preserve" x="${x}" y="${o.y + first * 1.08}" text-anchor="${{ left: 'start', right: 'end', center: 'middle' }[align]}" filter="url(#ts)">${spans}</text>`;
  };
  const draw = (o, masks, scene) => {
    if (!o.visible || masks.has(o.id)) return '';
    let out = paths(o.draw);
    if (o.class === 'flash.text.TextField' && o.html) out += text(o);
    if (o.class === 'flash.display.Loader' && o.w > 0) {
      const tint = `rgb(${o.tint.map(t => Math.round(t * 255))})`, name = icons[o.url.split('/').pop() | 0];
      if (pictures[o.url]) out += `<image href="${pictures[o.url]}" x="${o.x}" y="${o.y}" width="${o.w}" height="${o.h}" preserveAspectRatio="none"/>`;
      else if (o.url.startsWith('img://786')) out += `<text x="${o.x + o.w / 2}" y="${o.y + o.h * .8}" font-size="${o.h * .8}" text-anchor="middle" fill="${tint}" style="font-family:'Segoe UI Symbol'">${(glyph[name] ?? '◆')}&#xFE0E;</text>`;
      else out += `<g filter="url(#blur)">${scene}</g><rect width="3840" height="2160" fill="#000" opacity=".55"/>`;
    }
    if (o.picture) out += `<g transform="translate(${o.x} ${o.y}) scale(${o.scale})"><rect x="3" y="3" width="58" height="58" rx="${button[o.picture]?.length > 1 ? 14 : 29}" fill="#1c1a26" stroke="#e8e4f4" stroke-width="3"/><text x="32" y="43" font-size="30" font-family="Segoe UI Symbol" text-anchor="middle" fill="#fff">${button[o.picture] ?? '?'}</text></g>`;
    const inner = new Set([...masks, ...o.children.map(c => c.mask).filter(Boolean)]);
    for (const c of o.children) {
      let part = draw(c, inner, scene);
      if (c.mask) {
        const id = `m${ids++}`, shape = o.children.find(k => k.id === c.mask);
        defs += `<clipPath id="${id}">${paths(shape?.draw ?? [])}</clipPath>`;
        part = `<g clip-path="url(#${id})">${part}</g>`;
      }
      out += part;
    }
    return o.class === 'flash.display.Sprite' && o.x ? `<g transform="translate(${o.x} 0)">${out}</g>` : out;
  };
  // A pretend evening at the beach behind the menu; it is not a picture of the game
  const scene = process.env.BACK ? `<image filter="url(#bk)" x="-500" y="-160" href="${pathToFileURL(process.env.BACK).href}" width="4600" height="2588"/>` : `<rect width="3840" height="2160" fill="url(#sky)"/><circle cx="2700" cy="1180" r="330" fill="#ffd9a0" opacity=".9"/><rect y="1330" width="3840" height="830" fill="url(#sea)"/>${Array.from({ length: 46 }, (_, i) => { const h = 90 + (i * 7919 % 420); return `<rect x="${i * 86 - 20}" y="${1335 - h}" width="${60 + i * 31 % 40}" height="${h}" fill="#3a1650"/>`; }).join('')}`;
  for (const { name, root } of JSON.parse(readFileSync(process.argv[2], 'utf8'))) {
    if (process.argv[4] && name !== process.argv[4]) continue;
    defs = `<linearGradient id="sky" x2="0" y2="1"><stop stop-color="#2b1055"/><stop offset=".4" stop-color="#b0317f"/><stop offset=".62" stop-color="#ff8a5c"/></linearGradient><linearGradient id="sea" x2="0" y2="1"><stop stop-color="#c84a86"/><stop offset="1" stop-color="#1d0d40"/></linearGradient><filter id="bk"><feGaussianBlur stdDeviation="16"/></filter><filter id="blur"><feGaussianBlur stdDeviation="40"/></filter><filter id="ts" x="-5%" y="-20%" width="110%" height="150%"><feDropShadow dx="2" dy="2" stdDeviation="3" flood-opacity=".75"/></filter>`;
    const body = scene + draw(root, new Set(), scene);
    writeFileSync(`${tmp}/p.html`, `<!doctype html><meta charset="utf-8"><body style="margin:0;background:#000"><svg xmlns="http://www.w3.org/2000/svg" width="1920" height="1080" viewBox="0 0 3840 2160"><defs>${defs}</defs>${body}</svg>`);
    run('--window-size=1920,1080', `--force-device-scale-factor=${process.env.SCALE ?? 1}`, `--screenshot=${process.argv[3]}/${name}.png`, pathToFileURL(`${tmp}/p.html`).href);
  }
}
rmSync(tmp, { recursive: true, force: true, maxRetries: 5, retryDelay: 300 });

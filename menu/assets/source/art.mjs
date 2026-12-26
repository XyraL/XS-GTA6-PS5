// Draws header.png and footer.png. Usage: node menu/assets/source/art.mjs
// Needs Microsoft Edge (or EDGE=<a Chromium browser>), and the internet for the font Yellowtail (Apache 2.0).
import { writeFileSync, mkdtempSync, rmSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { tmpdir } from 'node:os';

const edge = process.env.EDGE ?? 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe';
const tmp = mkdtempSync(`${tmpdir()}/xs-art-`);
let seed = 11;
const random = () => ((seed = (seed * 48271) % 2147483647) / 2147483647);
const between = (a, b) => a + random() * (b - a);

const defs = `<linearGradient id="sky" x2="0" y2="1"><stop stop-color="#1b0b3f"/><stop offset=".3" stop-color="#5c1a86"/><stop offset=".58" stop-color="#e0358f"/><stop offset=".82" stop-color="#ff7a5c"/><stop offset="1" stop-color="#ffc27a"/></linearGradient>
  <linearGradient id="sun" x2="0" y2="1"><stop stop-color="#fff0a8"/><stop offset=".5" stop-color="#ffb25e"/><stop offset="1" stop-color="#ff4f8b"/></linearGradient>
  <linearGradient id="sea" x2="0" y2="1"><stop stop-color="#d9478f"/><stop offset=".35" stop-color="#7a2a94"/><stop offset="1" stop-color="#1a0b3a"/></linearGradient>
  <linearGradient id="word" x2="0" y2="1"><stop offset=".12" stop-color="#ffffff"/><stop offset=".5" stop-color="#ffe3b0"/><stop offset=".68" stop-color="#ff9ad0"/><stop offset=".95" stop-color="#ff4fa8"/></linearGradient>
  <linearGradient id="fade" x2="0" y2="1"><stop stop-color="#150a28" stop-opacity="0"/><stop offset=".75" stop-color="#150a28" stop-opacity=".85"/><stop offset="1" stop-color="#150a28"/></linearGradient>
  <linearGradient id="top" x2="0" y2="1"><stop stop-color="#0c0420" stop-opacity=".8"/><stop offset="1" stop-color="#0c0420" stop-opacity="0"/></linearGradient>
  <filter id="glow" x="-20%" y="-50%" width="140%" height="200%"><feGaussianBlur stdDeviation="8"/></filter>
  <filter id="soft" x="-40%" y="-40%" width="180%" height="180%"><feGaussianBlur stdDeviation="18"/></filter>`;

// A palm: a bent trunk, and leaves that hang down with a fringe.
function palm(x, ground, height, lean, size, color) {
  const top = ground - height, tx = x + lean;
  let out = `<path d="M${x - size * .055} ${ground}Q${x + lean * .15} ${ground - height * .55} ${tx - size * .02} ${top}L${tx + size * .02} ${top}Q${x + lean * .3 + size * .05} ${ground - height * .5} ${x + size * .07} ${ground}Z"/>`;
  for (const [dx, dy, lift] of [[-1, .34, .5], [-.95, -.06, .5], [-.62, .7, .42], [-.52, -.4, .3], [.05, -.52, .1], [.58, -.36, .3], [.98, -.02, .5], [1, .38, .5], [.6, .72, .42], [-.2, .62, .2], [.22, .64, .2]]) {
    const ex = tx + dx * size, ey = top + dy * size, cx = tx + dx * size * .5, cy = top + dy * size * .3 - lift * size * .55;
    out += `<path d="M${tx} ${top}Q${cx} ${cy} ${ex} ${ey}Q${cx} ${cy + size * .15} ${tx} ${top}"/>`;
    for (let i = 2; i < 15; i++) {
      const t = i / 15, u = 1 - t, px = u * u * tx + 2 * u * t * cx + t * t * ex, py = u * u * top + 2 * u * t * cy + t * t * ey;
      const long = size * .26 * Math.sin(Math.PI * Math.min(1, t + .12));
      out += `<path d="M${px - 1.1} ${py}L${px + dx * long * .45} ${py + long}L${px + 1.6} ${py}Z"/>`;
    }
  }
  return `<g fill="${color}">${out}</g>`;
}

// Beach hotels with stepped roofs and neon edges, low in the middle so that the sun is free.
function hotels(horizon) {
  const neon = ['#ff5fb4', '#4fe3e0', '#ffd27a', '#c77dff'];
  let out = '', x = -8;
  while (x < 806) {
    const w = between(20, 40), side = Math.abs(x + w / 2 - 403) / 403, h = 6 + side * between(26, 66), y = horizon - h;
    if (side < .28) { x += w; continue; }
    out += `<path fill="#2c0f4d" d="M${x} ${horizon}V${y + 7}H${x + w * .22}V${y + 3}H${x + w * .38}V${y - 4}H${x + w * .62}V${y + 3}H${x + w * .78}V${y + 7}H${x + w}V${horizon}Z"/>`;
    const color = neon[Math.floor(random() * 4)];
    if (h > 26) out += `<path d="M${x + w / 2} ${y - 2}V${y + h * .62}" stroke="${color}" stroke-width="1.8" opacity=".95"/>`;
    for (let wy = y + 12; wy < horizon - 4; wy += 6) for (let wx = x + 3; wx < x + w - 4; wx += 5.5)
      if (Math.abs(wx - x - w / 2) > 3 && random() < .42) out += `<rect x="${wx}" y="${wy}" width="2.8" height="2.4" fill="#ffd9a0" opacity="${between(.45, .95)}"/>`;
    x += w + between(0, 3);
  }
  return out;
}

function sea(horizon, height, center) {
  let out = `<rect y="${horizon}" width="806" height="${height - horizon}" fill="url(#sea)"/>`;
  for (let i = 0; i < 70; i++) {
    const t = random(), y = horizon + 2 + t * (height - horizon - 3), spread = 60 + t * 90, w = between(12, 60) * (.5 + t);
    out += `<rect x="${center + (random() - .5) * 2 * spread - w / 2}" y="${y}" width="${w}" height="${1 + t * 1.4}" rx="1" fill="#ffd9a0" opacity="${between(.25, .8)}"/>`;
  }
  for (let i = 0; i < 60; i++) out += `<rect x="${random() * 806}" y="${horizon + 2 + random() * (height - horizon)}" width="${between(10, 50)}" height="1" fill="#ff9ad0" opacity="${between(.1, .4)}"/>`;
  return out;
}

const bird = (x, y, s) => `<path d="M${x - s} ${y - s * .35}Q${x - s * .4} ${y - s * .6} ${x} ${y}Q${x + s * .4} ${y - s * .6} ${x + s} ${y - s * .35}" fill="none" stroke="#2c0f4d" stroke-width="1.6"/>`;

const header = () => {
  const horizon = 172, dark = '#14062b';
  let stars = '', clouds = '';
  for (let i = 0; i < 46; i++) stars += `<circle cx="${random() * 806}" cy="${random() * 48}" r="${between(.4, 1.1)}" fill="#fff" opacity="${between(.3, .9)}"/>`;
  for (let i = 0; i < 16; i++) clouds += `<rect x="${between(-60, 760)}" y="${between(58, 150)}" width="${between(70, 210)}" height="${between(1.5, 5)}" rx="2.5" fill="${random() < .5 ? '#ffb0c8' : '#8a2a9c'}" opacity="${between(.2, .5)}"/>`;
  const word = (y, rest) => `<text x="403" y="${y}" ${rest}>XyraLScripts</text>`;
  return `<svg xmlns="http://www.w3.org/2000/svg" width="806" height="218"><defs>${defs}</defs><rect width="806" height="${horizon}" fill="url(#sky)"/>${stars}
  <circle cx="403" cy="122" r="96" fill="#ffc27a" opacity=".55" filter="url(#soft)"/>${clouds}<mask id="cuts"><rect width="806" height="218" fill="#fff"/>${[112, 124, 137, 151, 166].map((y, i) => `<rect y="${y}" width="806" height="${2.5 + i * 1.3}" fill="#000"/>`).join('')}</mask><circle cx="403" cy="112" r="92" fill="url(#sun)" mask="url(#cuts)"/><rect width="806" height="80" fill="url(#top)"/>
  ${bird(262, 48, 9)}${bird(284, 38, 7)}${bird(548, 34, 8)}
  ${hotels(horizon)}${sea(horizon, 218, 403)}
  ${palm(134, 226, 158, -26, 58, '#260c47')}${palm(676, 226, 162, 24, 60, '#260c47')}
  ${palm(20, 232, 176, 34, 78, dark)}${palm(792, 232, 186, -40, 82, dark)}
  <rect y="140" width="806" height="78" fill="url(#fade)"/>
  <g font-family="Yellowtail" font-size="127" text-anchor="middle" transform="rotate(-4 403 120)">
    ${word(150, 'fill="#ff2f92" stroke="#ff2f92" stroke-width="16" opacity=".75" filter="url(#glow)"')}
    ${word(155, 'fill="#2a0a4a" stroke="#2a0a4a" stroke-width="13" stroke-linejoin="round"')}
    ${word(150, 'fill="#ff3d9a" stroke="#ff3d9a" stroke-width="6" stroke-linejoin="round"')}
    ${word(150, 'fill="#2a0a4a" stroke="#2a0a4a" stroke-width="2.5" stroke-linejoin="round"')}
    ${word(148, 'fill="url(#word)"')}</g></svg>`;
};

const footer = () => `<svg xmlns="http://www.w3.org/2000/svg" width="806" height="76"><defs>${defs}</defs>${sea(0, 76, 403)}
  <rect width="806" height="76" fill="#14062b" opacity=".45"/><rect width="806" height="2" fill="#ff5fb4"/>
  ${palm(40, 86, 62, 10, 30, '#14062b')}${palm(766, 86, 62, -10, 30, '#14062b')}
  <text x="403" y="51" fill="#fff" font-family="Yellowtail" font-size="42" text-anchor="middle" style="paint-order:stroke" stroke="#2a0a4a" stroke-width="6">github.com/<tspan fill="#ffb4dc">XyraL</tspan></text></svg>`;

function shot(svg, name, height) {
  writeFileSync(`${tmp}/p.html`, `<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Yellowtail&display=block"><body style="margin:0;background:#14062b">${svg}</body>`);
  execFileSync(edge, ['--headless', '--disable-gpu', '--hide-scrollbars', `--user-data-dir=${tmp}/profile`, '--force-device-scale-factor=1', '--virtual-time-budget=8000',
    `--window-size=806,${height}`, `--screenshot=${fileURLToPath(new URL(`../${name}.png`, import.meta.url))}`, pathToFileURL(`${tmp}/p.html`).href], { stdio: 'ignore', timeout: 60000 });
}
shot(header(), 'header', 218);
shot(footer(), 'footer', 76);
rmSync(tmp, { recursive: true, force: true, maxRetries: 5, retryDelay: 300 });

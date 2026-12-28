// Draws headers/*.png and footer.png. Usage: node menu/assets/source/headers.mjs <folder>
// In the folder: letters/<name>.png from letters.py, and two official pictures of the game: art/car.jpg and art/roof.jpg.
// Needs sharp, playwright and Microsoft Edge. PACKAGE=<a package.json> says which project has the first two.
import { createRequire } from 'node:module';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
const load = createRequire(process.env.PACKAGE ?? import.meta.url), sharp = load('sharp'), { chromium } = load('playwright');
const folder = process.argv[2], assets = fileURLToPath(new URL('..', import.meta.url)), car = `${folder}/art/car.jpg`, roof = `${folder}/art/roof.jpg`;
const data = buffer => 'data:image/png;base64,' + buffer.toString('base64');
const cut = async (f, l, t, w) => data(await sharp(f).extract({ left: l, top: t, width: w, height: Math.round(w * 218 / 806) }).resize(1612, 436, { kernel: 'lanczos3' }).sharpen({ sigma: .8 }).png().toBuffer());
const bg = { car: await cut(car, 0, 2, 640), duo: await cut(roof, 0, 40, 2380), city: await cut(roof, 0, 470, 1150), wide: await cut(roof, 0, 560, 1150), palms: await cut(car, 338, 6, 302) };
// background, its filter, wash over it, title x y scale, glow, byline x and color
const H = {
  chrome: ['car', 'saturate(1.12) contrast(1.05)', 'linear-gradient(90deg,#2a083800 30%,#3a0a4a88 60%,#2a0838b0),linear-gradient(0deg,#1a0630d0,#1a063000 34%)', 366, 36, .58, 'drop-shadow(0 7px 8px #14021fcc) drop-shadow(0 0 18px #ff4fa477)', 612, '#ffe6d0'],
  neon: ['duo', 'brightness(.62) saturate(1.35) contrast(1.12) hue-rotate(-8deg)', 'linear-gradient(90deg,#07031ae6,#07031a99 45%,#07031a00 72%),linear-gradient(0deg,#07031acc,#07031a00 30%)', -44, 22, .68, 'drop-shadow(0 0 5px #ff2f92) drop-shadow(0 0 20px #ff2f92cc) drop-shadow(0 0 46px #7a2bffcc)', 240, '#8fe9ff'],
  iced: ['wide', 'brightness(.42) saturate(.8) sepia(.55) contrast(1.15)', 'radial-gradient(60% 90% at 50% 45%,#d08a1e55,#0a060200),linear-gradient(0deg,#0a0602e0,#0a060200 45%)', 28, 0, .93, 'drop-shadow(0 8px 9px #000d) drop-shadow(0 0 22px #ffb52e66)', 403, '#ffe2a0'],
  candy: ['palms', 'saturate(1.3) brightness(1.02) blur(1.2px)', 'linear-gradient(0deg,#7a1590aa,#7a159000 45%)', 28, 0, .93, 'drop-shadow(0 8px 9px #3a0650b0)', 403, '#ffffff'],
  ice: ['city', 'hue-rotate(-52deg) brightness(.7) saturate(1.1) contrast(1.1)', 'radial-gradient(60% 90% at 50% 40%,#4fc3ff66,#02122a00),linear-gradient(0deg,#02122ae0,#02122a00 45%)', 28, 0, .93, 'drop-shadow(0 8px 9px #010a1acc) drop-shadow(0 0 24px #49bcff88)', 403, '#d6f2ff'],
  blackout: ['duo', 'grayscale(1) brightness(.55) contrast(1.25)', 'linear-gradient(90deg,#050705e0,#05070577 45%,#05070500 72%),linear-gradient(0deg,#3c6a0055,#3c6a0022),linear-gradient(0deg,#050705cc,#05070500 30%)', -44, 22, .68, 'drop-shadow(0 0 4px #a4ff14) drop-shadow(0 0 22px #8cff00aa)', 240, '#d8ff9a'],
};
// file, which of them, and a filter over it
const L = [['01-gold', 'iced', ''], ['02-sunset', 'chrome', ''], ['03-sign', 'neon', ''], ['04-candy', 'candy', ''], ['05-ice', 'ice', ''], ['06-blackout', 'blackout', ''],
  ['07-redline', 'blackout', 'hue-rotate(-86deg) saturate(2.1) brightness(.92) contrast(1.05)'], ['08-ultraviolet', 'blackout', 'hue-rotate(176deg) saturate(1.9) brightness(1.05)'],
  ['09-silver', 'iced', 'grayscale(1) brightness(1.12) contrast(1.06)'], ['10-rose', 'iced', 'hue-rotate(-42deg) saturate(.78) brightness(1.08)']];
const browser = await chromium.launch({ channel: 'msedge' });
const shot = async (html, width, height) => {
  const page = await browser.newPage({ viewport: { width, height }, deviceScaleFactor: 2 });
  await page.setContent(html); await page.waitForTimeout(200);
  const picture = await page.screenshot(); await page.close(); return picture;
};
const save = async (html, height, file) => sharp(await shot(html, 806, height)).resize(806, height, { kernel: 'lanczos3' }).removeAlpha().png().toFile(assets + file);
const drawn = Object.fromEntries(await Promise.all(Object.entries(H).map(async ([n, [k, f, wash, x, y, s, glow, bx, c]]) => [n, await shot(`<body style="margin:0;width:806px;height:218px;overflow:hidden;position:relative;background:#000"><div style="position:absolute;inset:-6px;background:url(${bg[k]}) 50% 50%/cover;filter:${f}"></div><div style="position:absolute;inset:0;background:${wash}"></div><img src="${data(readFileSync(`${folder}/letters/${n}.png`))}" style="position:absolute;left:${x}px;top:${y}px;width:${806 * s}px;filter:${glow}"><div style="position:absolute;left:${bx - 200}px;width:400px;top:${s > .9 ? 192 : y + 218 * s * .84 + 6}px;text-align:center;font:600 14px Bahnschrift;letter-spacing:6px;text-indent:6px;color:${c};text-shadow:0 1px 3px #000c,0 0 8px #0009">BY XYRALSCRIPTS</div></body>`, 806, 218)])));
await Promise.all(L.map(([n, k, f]) => save(`<body style="margin:0;background:#000"><img src="${data(drawn[k])}" style="display:block;width:806px;height:218px;filter:${f || 'none'}">`, 218, `headers/${n}.png`)));
// One quiet footer for all of them: the skyline in the dark, without a color of its own
const line = await sharp(roof).extract({ left: 0, top: 560, width: 1150, height: 108 }).resize(1612, 152).png().toBuffer();
await save(`<body style="margin:0;background:#08080a"><div style="position:absolute;inset:0;background:url(${data(line)}) 50%/cover;filter:grayscale(1) brightness(.34) contrast(1.15)"></div><div style="position:absolute;inset:0;background:linear-gradient(0deg,#050506ee,#05050655 70%,#050506aa)"></div>`, 76, 'footer.png');
await browser.close();

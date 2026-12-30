/* Forepaw-2 README preview composer.
 *
 * Reads dist/frames/frames.bin + clips.h (produced by bake.cjs) and composes a
 * showcase image (assets/preview.png) from real baked frames, drawn pointer
 * dots (black for the black cat, orange for the orange tabby) and a soft cream
 * background in the catcursor.space spirit.
 *
 * Run from tools/bake after `node bake.cjs`:
 *   node preview.cjs
 */
const fs = require('node:fs');
const path = require('node:path');
const sharp = require('sharp');

const here = __dirname;
const projectRoot = path.resolve(here, '..', '..');
const framesDir = path.join(projectRoot, 'dist', 'frames');
const outFile = path.join(projectRoot, 'assets', 'preview.png');

const W = 1600;
const H = 860;

const clipsSrc = fs.readFileSync(path.join(framesDir, 'clips.h'), 'utf8');
const clips = {};
for (const m of clipsSrc.matchAll(/constexpr Clip (\w+)\{(\d+),(\d+),(\d+)\};/g)) {
  clips[m[1]] = { start: +m[2], dirs: +m[3], count: +m[4] };
}
const coatOffset = +clipsSrc.match(/constexpr int coatOffset = (\d+);/)[1];
const buf = fs.readFileSync(path.join(framesDir, 'frames.bin'));

function frameId(coat, name, dir, frame) {
  const c = clips[name] || clips['black_' + name];
  if (!c) throw new Error('unknown clip: ' + name);
  const base = clips[name] ? 0 : coatOffset;
  return c.start + dir * c.count + frame + (coat === 'orange' ? base : 0);
}

function framePng(coat, name, dir, frame) {
  const id = frameId(coat, name, dir, frame);
  const off = buf.readInt32LE(id * 24 + 16);
  const len = buf.readInt32LE(id * 24 + 20);
  return buf.subarray(off, off + len);
}

const background = `
<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${H}" viewBox="0 0 ${W} ${H}">
  <defs>
    <linearGradient id="bg" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#F8F1E9"/>
      <stop offset="1" stop-color="#EDE0D2"/>
    </linearGradient>
    <linearGradient id="stage" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#FFFBF6"/>
      <stop offset="1" stop-color="#F6EADD"/>
    </linearGradient>
    <radialGradient id="glow" cx="0.5" cy="0.5" r="0.5">
      <stop offset="0" stop-color="#FFFFFF" stop-opacity="0.85"/>
      <stop offset="1" stop-color="#FFFFFF" stop-opacity="0"/>
    </radialGradient>
  </defs>
  <rect width="${W}" height="${H}" fill="url(#bg)"/>
  <ellipse cx="1180" cy="120" rx="420" ry="200" fill="url(#glow)"/>
  <rect x="64" y="292" width="1472" height="512" rx="44" fill="url(#stage)" stroke="#E3D4C3" stroke-width="2"/>
  <ellipse cx="800" cy="742" rx="640" ry="44" fill="#E5D3BF" opacity="0.45"/>

  <!-- title -->
  <text x="88" y="122" font-family="Segoe UI, Microsoft YaHei, sans-serif" font-size="92" font-weight="800" fill="#1D1917" letter-spacing="-1">Forepaw-2</text>
  <text x="92" y="178" font-family="Microsoft YaHei, Segoe UI, sans-serif" font-size="31" fill="#6A5A4E">开源猫猫鼠标 · 黑英短「前前」/ 橘猫追着光点跑（光标随毛色黑 / 橘）</text>

  <!-- chips -->
  <g font-family="Microsoft YaHei, Segoe UI, sans-serif" font-size="23" fill="#3F342C">
    <rect x="92" y="212" width="456" height="46" rx="23" fill="#FFFFFF" stroke="#E1D0BD"/>
    <circle cx="116" cy="235" r="11.5" fill="none" stroke="#FFFFFF" stroke-width="3.5"/>
    <circle cx="116" cy="235" r="8.5" fill="#0C0C0E"/>
    <circle cx="136" cy="235" r="11.5" fill="none" stroke="#FFFFFF" stroke-width="3.5"/>
    <circle cx="136" cy="235" r="8.5" fill="#FF7A1A" stroke="#D95A0A" stroke-width="1.5"/>
    <text x="158" y="243">黑猫黑点 · 橘猫橘点 = 真实点击位置</text>

    <rect x="564" y="212" width="266" height="46" rx="23" fill="#FFFFFF" stroke="#E1D0BD"/>
    <text x="591" y="243">黑猫 / 橘猫 · 4 档大小</text>

    <rect x="846" y="212" width="330" height="46" rx="23" fill="#FFFFFF" stroke="#E1D0BD"/>
    <text x="873" y="243">API / MCP / Skill / 插件生态</text>

    <rect x="1192" y="212" width="232" height="46" rx="23" fill="#FFFFFF" stroke="#E1D0BD"/>
    <text x="1219" y="243">Windows 10 / 11 x64</text>
  </g>

  <!-- labels -->
  <g font-family="Microsoft YaHei, Segoe UI, sans-serif" font-size="21" fill="#8B7765" text-anchor="middle">
    <text x="230" y="776">橘猫</text>
    <text x="620" y="776">黑英短 · 前前</text>
    <text x="1150" y="776">摸头 / 打盹 / 呼噜</text>
    <text x="1390" y="776">橘猫坐下</text>
  </g>

  <!-- ground shadows -->
  <ellipse cx="215" cy="716" rx="98" ry="15" fill="#3B2C20" opacity="0.10"/>
  <ellipse cx="620" cy="716" rx="102" ry="15" fill="#3B2C20" opacity="0.10"/>
  <ellipse cx="1120" cy="732" rx="142" ry="17" fill="#3B2C20" opacity="0.10"/>
  <ellipse cx="1388" cy="712" rx="118" ry="15" fill="#3B2C20" opacity="0.10"/>
  <ellipse cx="910" cy="700" rx="62" ry="11" fill="#3B2C20" opacity="0.10"/>

  <!-- orange pointer dot (for the orange tabby) with warm halo, ring and click ripples -->
  <g>
    <circle cx="412" cy="610" r="58" fill="#FF9A4A" fill-opacity="0.10"/>
    <circle cx="412" cy="610" r="40" fill="#FF9A4A" fill-opacity="0.14"/>
    <circle cx="412" cy="610" r="22" fill="#FFE8D2" fill-opacity="0.65"/>
    <circle cx="412" cy="610" r="17" fill="#FFFFFF"/>
    <circle cx="412" cy="610" r="12" fill="#FF7A1A" stroke="#D95A0A" stroke-width="2"/>
  </g>
  <text x="412" y="690" font-family="Microsoft YaHei, Segoe UI, sans-serif" font-size="19" fill="#8B7765" text-anchor="middle">橘色光标</text>

  <!-- black pointer dot with halo, ring and click ripples -->
  <g>
    <circle cx="790" cy="548" r="66" fill="none" stroke="#1D1917" stroke-opacity="0.08" stroke-width="3"/>
    <circle cx="790" cy="548" r="46" fill="none" stroke="#1D1917" stroke-opacity="0.14" stroke-width="3"/>
    <circle cx="790" cy="548" r="25" fill="#FFFFFF" fill-opacity="0.55"/>
    <circle cx="790" cy="548" r="19" fill="#FFFFFF"/>
    <circle cx="790" cy="548" r="13.5" fill="#0C0C0E"/>
  </g>
  <text x="790" y="630" font-family="Microsoft YaHei, Segoe UI, sans-serif" font-size="21" fill="#8B7765" text-anchor="middle">真实光标</text>

  <!-- dashed chase trails -->
  <path d="M 316 672 C 345 682, 380 668, 393 648" fill="none" stroke="#D9905A" stroke-width="4" stroke-linecap="round" stroke-dasharray="2 13"/>
  <path d="M 692 654 C 720 662, 752 638, 770 598" fill="none" stroke="#B49B85" stroke-width="4" stroke-linecap="round" stroke-dasharray="2 14"/>
</svg>`;

async function place(composite, png, height, x, y) {
  const resized = await sharp(png).resize({ height, fit: 'inside' }).png().toBuffer();
  const meta = await sharp(resized).metadata();
  composite.push({ input: resized, left: Math.round(x), top: Math.round(y) });
  return meta;
}

async function main() {
  const composite = [];
  // orange cat running on the left, chasing the orange dot
  await place(composite, framePng('orange', 'run', 2, 6), 292, 96, 428);
  // black cat (Qianqian) chasing the black dot
  await place(composite, framePng('black', 'walk', 2, 5), 300, 512, 420);
  // yarn ball
  await place(composite, framePng('black', 'ball', 0, 10), 122, 850, 590);
  // hero: black cat sitting (big) after a pet
  await place(composite, framePng('black', 'sit', 0, 6), 356, 994, 380);
  // orange cat sitting on the right
  await place(composite, framePng('orange', 'sit', 0, 6), 318, 1252, 398);

  // speech bubble pointing at the hero cat
  const bubble = `
<svg xmlns="http://www.w3.org/2000/svg" width="420" height="120" viewBox="0 0 420 120">
  <g font-family="Microsoft YaHei, Segoe UI, sans-serif">
    <rect x="6" y="8" width="408" height="78" rx="30" fill="#FFFFFF" stroke="#2A2320" stroke-width="5"/>
    <path d="M 52 84 L 78 112 L 96 84 Z" fill="#FFFFFF" stroke="#2A2320" stroke-width="5" stroke-linejoin="round"/>
    <rect x="54" y="80" width="40" height="10" fill="#FFFFFF"/>
    <text x="210" y="60" font-size="34" font-weight="700" fill="#1D1917" text-anchor="middle">呼噜呼噜～ 追到光点啦！</text>
  </g>
</svg>`;
  composite.push({ input: Buffer.from(bubble), left: 948, top: 306 });

  fs.mkdirSync(path.dirname(outFile), { recursive: true });
  await sharp(Buffer.from(background))
    .composite(composite)
    .png({ compressionLevel: 9, palette: true, quality: 92 })
    .toFile(outFile);
  const st = fs.statSync(outFile);
  console.log('Forepaw-2 preview ->', outFile, st.size, 'bytes');
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
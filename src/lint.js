// node src/lint.js: oxlint on the inline <script> of localreel.html. oxlint is fetched by npx (dev only), never shipped.
const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');

const OXLINT = 'oxlint@1.98.0';
const html = fs.readFileSync(path.join(__dirname, '..', 'localreel.html'), 'utf8');
const m = /<script>([\s\S]*?)<\/script>/.exec(html);
if (!m) {
  console.error('[ERROR] localreel.html has no inline <script>.');
  process.exit(1);
}
const script = m[1];
// Leading newlines keep reported line numbers equal to the HTML lines.
const pad = '\n'.repeat(html.slice(0, m.index + '<script>'.length).split('\n').length - 1);
// Functions called only from on* attributes (markup and innerHTML templates) are used, not dead.
const declared = new Set([...script.matchAll(/\bfunction\s+([A-Za-z_$][\w$]*)/g)].map(x => x[1]));
const fromMarkup = new Set();
for (const [, body] of html.matchAll(/\bon[a-z]+="([^"]*)"/g)) {
  for (const [, name] of body.matchAll(/(?<![\w$.])([A-Za-z_$][\w$]*)\(/g)) if (declared.has(name)) fromMarkup.add(name);
}
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'localreel-lint-'));
fs.writeFileSync(path.join(dir, 'page.js'), pad + script + `\nvoid [${[...fromMarkup].sort().join(', ')}];\n`);
const r = spawnSync('npx', ['--yes', OXLINT, '-c', `"${path.join(__dirname, '.oxlintrc.json')}"`, '-f', 'unix', 'page.js'],
  { cwd: dir, encoding: 'utf8', shell: true });
fs.rmSync(dir, { recursive: true, force: true });
process.stdout.write((r.stdout || '').replace(/^page\.js:/gm, 'localreel.html:'));
process.stderr.write(r.stderr || '');
process.exit(r.status ?? 1);

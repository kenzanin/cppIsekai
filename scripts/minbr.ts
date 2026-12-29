// Minify custom static js + brotli q11 -> <name>.js.br. Sources untouched.
// Minifier: uglify-js via `bunx --package uglify-js` (already in bun global store;
// bun build/Bun.build tree-shakes unexported top-level decls -> empty bundle, wrong
// shape for classic <script src> globals). -m keeps top-level names (toplevel:false),
// --keep-fnames keeps every fn name for inline-template/sibling callers.
// ponytail: swap to esbuild --minify for ~15% smaller output if ever needed.
import { brotliCompressSync, constants } from "node:zlib";
import { readFileSync, readdirSync, statSync, writeFileSync } from "node:fs";
import path from "node:path";

const STATIC_DIR = "src/ui/web/static";
const TEMPLATES_DIR = "src/ui/web/templates";

let n = 0;
for (const f of readdirSync(STATIC_DIR)) {
  if (!f.endsWith(".js") || f.includes(".min.")) continue;
  const src = path.join(STATIC_DIR, f);
  const p = Bun.spawnSync(["bunx", "--package", "uglify-js", "uglifyjs", src, "-c", "-m", "--keep-fnames"], {
    stdout: "pipe",
    stderr: "inherit",
  });
  if (!p.success || p.exitCode !== 0) {
    console.error(`${f}: uglify failed (exit ${p.exitCode})`);
    process.exit(1);
  }
  const min = p.stdout.toString();
  const br = brotliCompressSync(Buffer.from(min), {
    params: { [constants.BROTLI_PARAM_QUALITY]: 11 },
  });
  writeFileSync(`${src}.br`, br);
  console.log(`${f}: ${statSync(src).size}B -> min ${Buffer.byteLength(min)}B -> br ${br.length}B`);
  n++;
}
// Tailwind: compile the utility CSS from templates + inline :class strings.
// The old static/tailwind.min.js was the Play CDN runtime hosted locally;
// this is the real compiled stylesheet, so no CDN-style JIT in the browser.
const tw = Bun.spawnSync(
  ["tailwindcss", "-i", path.join(STATIC_DIR, "input.css"), "-o", path.join(STATIC_DIR, "app.css"), "--minify"],
  { stdout: "pipe", stderr: "inherit", cwd: "." },
);
if (!tw.success || tw.exitCode !== 0) {
  console.error(`tailwindcss failed (exit ${tw.exitCode})`);
  process.exit(1);
}
const css = path.join(STATIC_DIR, "app.css");
const cssBr = brotliCompressSync(statSync(css).size ? readFileSync(css) : Buffer.alloc(0), {
  params: { [constants.BROTLI_PARAM_QUALITY]: 11 },
});
writeFileSync(`${css}.br`, cssBr);
console.log(`app.css: ${statSync(css).size}B -> br ${cssBr.length}B`);

console.log(`${n} js asset(s) regenerated`);

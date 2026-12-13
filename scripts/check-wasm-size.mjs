import { statSync } from "node:fs";

const budget = 524_506; // WKR-21, raw bytes
const files = [
  "build/wasm/gomo.wasm",
  "build/wasm/gomo.js",
  "bindings/wasm/worker_transport.mjs",
];

let total = 0;
for (const file of files) {
  const stat = statSync(new URL("../" + file, import.meta.url));
  if (!stat.isFile() || !stat.size) throw new Error(`Missing or empty artifact: ${file}`);
  console.log(`${file}  ${stat.size} B`);
  total += stat.size;
}

console.log(`Total  ${total} B (budget ${budget} B)`);
if (total > budget) process.exitCode = 1;

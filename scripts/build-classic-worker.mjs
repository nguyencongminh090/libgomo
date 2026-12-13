import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';

const source = new URL('../bindings/wasm/worker_transport.mjs', import.meta.url);
const output = new URL('../build/wasm/worker_transport.js', import.meta.url);

// Keep module helpers private and expose only the two transport bindings to importScripts.
const body = readFileSync(source, 'utf8')
  .replace(/^export (?=function joinUnit\()/m, '')
  .replace(/^export (?=class WorkerTransport )/m, '');
const script = `// Generated from bindings/wasm/worker_transport.mjs
(() => {
'use strict';
${body}
Object.assign(globalThis, { WorkerTransport, joinUnit });
})();
`;

mkdirSync(new URL('.', output), { recursive: true });
writeFileSync(output, script);
console.log(`Built ${output.pathname}`);

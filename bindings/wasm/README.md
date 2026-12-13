# Worker transport

Module Workers can import `WorkerTransport` and `joinUnit` from `worker_transport.mjs`.

For a classic Worker, run `node scripts/build-classic-worker.mjs` from the repository root.
Copy `build/wasm/worker_transport.js` beside the Worker script and load it there.

```js
importScripts('./worker_transport.js');
const transport = new WorkerTransport({ module, profileText, sendCommand });
```

The generated script exposes `WorkerTransport` and `joinUnit` on the Worker global.
The host supplies the initialized gomo Wasm module, profile text and command callback.
Regenerate the script after changing the ES module.

With the wasm preset built, run `node tests/wasm/replay_fixtures.mjs --classic` to
regenerate and test the classic script. Omit `--classic` to test the ES module.

// JS Worker transport connecting libgomo (gomo.wasm) to an engine module in one Web Worker
// (ADR-06, ADR-07, ADR-12).
//
// Contract:
//  - Each outgoing protocol unit (single line or multi-line block) is joined with '\n' and sent
//    with one `sendCommand(unit)` call (ADR-07).
//  - Lines printed by the engine while `sendCommand` is on the stack are buffered and fed to
//    `gomo_feed_line` after `sendCommand` returns (ADR-06 pump).
//  - Owns `terminate()` for single-thread engine builds where `capabilities().canStop` is false.

function withCString(mod, text, fn) {
  if (text === null || text === undefined) {
    return fn(0);
  }
  const str = String(text);
  const byteLength = mod.lengthBytesUTF8(str) + 1;
  const ptr = mod._malloc(byteLength);
  if (ptr === 0) {
    throw new Error('gomo.wasm: out of memory allocating UTF-8 string');
  }
  try {
    mod.stringToUTF8(str, ptr, byteLength);
    return fn(ptr);
  } finally {
    mod._free(ptr);
  }
}

function readCString(mod, ptr) {
  if (ptr === 0) {
    return null;
  }
  const text = mod.UTF8ToString(ptr);
  mod._gomo_free(ptr);
  return text;
}

function readJson(mod, ptr) {
  const text = readCString(mod, ptr);
  return text === null ? null : JSON.parse(text);
}

/**
 * Joins a protocol unit (array of lines or pre-joined string) with '\n' and no trailing newline.
 */
export function joinUnit(unit) {
  return Array.isArray(unit) ? unit.join('\n') : String(unit);
}

export class WorkerTransport {
  #mod;
  #handle;
  #sendCommand;
  #onEvent;
  #terminateFn;
  #writerPtr = 0;
  #writing = false;
  #pumping = false;
  #pending = [];
  #destroyed = false;
  #terminated = false;

  /**
   * @param {object} options
   * @param {object} options.module Emscripten module returned by createGomoModule().
   * @param {string} [options.profileText=''] Engine profile text passed to gomo_create().
   * @param {(unit: string) => void | boolean | number} options.sendCommand Sends one '\n'-joined unit.
   * @param {(event: object) => void} [options.onEvent] Receives each parsed JSON SearchEvent.
   * @param {() => void} [options.terminate] Host hook that terminates a single-thread engine/Worker.
   */
  constructor({ module, profileText = '', sendCommand, onEvent = null, terminate = null }) {
    if (!module) {
      throw new TypeError('WorkerTransport requires an initialized gomo.wasm module');
    }
    if (typeof sendCommand !== 'function') {
      throw new TypeError('WorkerTransport requires a sendCommand(unit) function');
    }
    this.#mod = module;
    this.#sendCommand = sendCommand;
    this.#onEvent = onEvent;
    this.#terminateFn = terminate;

    this.#handle = withCString(module, profileText, (ptr) => module._gomo_create(ptr));
    if (this.#handle === 0) {
      const err = readJson(module, module._gomo_last_error());
      const message = err && err.message ? err.message : 'gomo_create failed';
      const error = new Error(message);
      error.apiResult = err;
      throw error;
    }

    this.#writerPtr = module.addFunction((unitPtr) => {
      const unit = joinUnit(module.UTF8ToString(unitPtr));
      return this.#dispatchUnit(unit);
    }, 'ipp');

    const res = readJson(module, module._gomo_set_writer(this.#handle, this.#writerPtr, 0));
    if (!res || !res.ok) {
      this.destroy();
      throw new Error(res && res.message ? res.message : 'gomo_set_writer failed');
    }
  }

  #assertAlive() {
    if (this.#destroyed) {
      throw new Error('WorkerTransport has been destroyed');
    }
  }

  #dispatchUnit(unit) {
    this.#writing = true;
    try {
      const result = this.#sendCommand(unit);
      if (result === false || (typeof result === 'number' && result !== 0)) {
        return 1;
      }
      return 0;
    } catch {
      return 1;
    } finally {
      this.#writing = false;
    }
  }

  #drainEvents() {
    if (!this.#onEvent || this.#destroyed) {
      return;
    }
    while (!this.#destroyed) {
      const event = readJson(this.#mod, this.#mod._gomo_poll(this.#handle));
      if (event === null) {
        break;
      }
      this.#onEvent(event);
    }
  }

  schemaVersion() {
    return this.#mod._gomo_schema_version();
  }

  capabilities() {
    this.#assertAlive();
    return readJson(this.#mod, this.#mod._gomo_capabilities(this.#handle));
  }

  state() {
    this.#assertAlive();
    return readJson(this.#mod, this.#mod._gomo_state(this.#handle));
  }

  engineInfo() {
    this.#assertAlive();
    return readJson(this.#mod, this.#mod._gomo_engine_info(this.#handle));
  }

  setRules(rules) {
    this.#assertAlive();
    const json = typeof rules === 'string' ? rules : JSON.stringify(rules);
    return withCString(this.#mod, json, (ptr) =>
      readJson(this.#mod, this.#mod._gomo_set_rules(this.#handle, ptr)),
    );
  }

  setOptions(options) {
    this.#assertAlive();
    const payload =
      typeof options === 'string'
        ? options
        : JSON.stringify(
            options && Object.prototype.hasOwnProperty.call(options, 'options')
              ? options
              : { options },
          );
    const result = withCString(this.#mod, payload, (ptr) =>
      readJson(this.#mod, this.#mod._gomo_set_options(this.#handle, ptr)),
    );
    this.flush();
    return result;
  }

  // The v1 limits object carries multiPv and minSecondMoveDistance unchanged to the C API.
  startSearch(position, limits = {}) {
    this.#assertAlive();
    const posJson = typeof position === 'string' ? position : JSON.stringify(position);
    const limJson = typeof limits === 'string' ? limits : JSON.stringify(limits);
    const result = withCString(this.#mod, posJson, (posPtr) =>
      withCString(this.#mod, limJson, (limPtr) =>
        readJson(this.#mod, this.#mod._gomo_start_search(this.#handle, posPtr, limPtr)),
      ),
    );
    this.flush();
    return result;
  }

  stop() {
    this.#assertAlive();
    const result = readJson(this.#mod, this.#mod._gomo_stop(this.#handle));
    this.flush();
    return result;
  }

  sendRaw(line) {
    this.#assertAlive();
    const result = withCString(this.#mod, line, (ptr) =>
      readJson(this.#mod, this.#mod._gomo_send_raw(this.#handle, ptr)),
    );
    this.flush();
    return result;
  }

  tick(nowMs) {
    this.#assertAlive();
    const result = readJson(this.#mod, this.#mod._gomo_tick(this.#handle, BigInt(Math.trunc(nowMs))));
    this.#drainEvents();
    return result;
  }

  /**
   * Accepts one output line printed by the engine. Buffers while sendCommand is on the stack and
   * feeds buffered lines to gomo_feed_line once the call returns.
   */
  onEngineLine(line) {
    if (this.#destroyed) {
      return;
    }
    this.#pending.push({ kind: 'line', text: String(line) });
    if (!this.#writing && !this.#pumping) {
      this.flush();
    }
  }

  /**
   * Reports that the engine's output stream closed (EOF).
   */
  onEngineClosed() {
    if (this.#destroyed) {
      return;
    }
    this.#pending.push({ kind: 'closed' });
    if (!this.#writing && !this.#pumping) {
      this.flush();
    }
  }

  /**
   * Drains buffered engine output lines into gomo_feed_line / gomo_feed_closed and dispatches
   * resulting events.
   */
  flush() {
    if (this.#destroyed || this.#writing || this.#pumping) {
      return;
    }
    this.#pumping = true;
    try {
      while (!this.#destroyed && !this.#writing && this.#pending.length > 0) {
        const item = this.#pending.shift();
        if (item.kind === 'line') {
          withCString(this.#mod, item.text, (ptr) => {
            const resPtr = this.#mod._gomo_feed_line(this.#handle, ptr);
            if (resPtr !== 0) {
              this.#mod._gomo_free(resPtr);
            }
          });
        } else {
          const resPtr = this.#mod._gomo_feed_closed(this.#handle);
          if (resPtr !== 0) {
            this.#mod._gomo_free(resPtr);
          }
        }
        this.#drainEvents();
      }
    } finally {
      this.#pumping = false;
    }
  }

  /**
   * Pulls the next queued SearchEvent JSON object when no onEvent callback was supplied.
   */
  poll() {
    this.#assertAlive();
    return readJson(this.#mod, this.#mod._gomo_poll(this.#handle));
  }

  /**
   * Terminates the underlying single-thread engine/Worker, discards buffered lines, and reports
   * transport closure to libgomo.
   */
  terminate() {
    if (this.#terminated) {
      return;
    }
    this.#terminated = true;
    this.#pending.length = 0;
    if (typeof this.#terminateFn === 'function') {
      this.#terminateFn();
    }
    if (!this.#destroyed) {
      const resPtr = this.#mod._gomo_feed_closed(this.#handle);
      if (resPtr !== 0) {
        this.#mod._gomo_free(resPtr);
      }
      this.#drainEvents();
    }
  }

  /**
   * Releases the libgomo handle and its Emscripten callback table slot.
   */
  destroy() {
    if (this.#destroyed) {
      return;
    }
    this.#destroyed = true;
    this.#pending.length = 0;
    if (this.#handle !== 0) {
      this.#mod._gomo_destroy(this.#handle);
      this.#handle = 0;
    }
    if (this.#writerPtr !== 0) {
      this.#mod.removeFunction(this.#writerPtr);
      this.#writerPtr = 0;
    }
  }
}

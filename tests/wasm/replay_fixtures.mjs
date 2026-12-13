#!/usr/bin/env node
// Replays the gomoku-vn Rapfi V3 golden fixtures through gomo.wasm + WorkerTransport in Node
// and verifies emitted JSON events, unit-preserving writes, buffered output pumping, deadlines,
// push sink callbacks, and single-thread terminate() (WKR-14).

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import createGomoModule from '../../build/wasm/gomo.js';
import vm from 'node:vm';

async function loadClassicTransport() {
  await import('../../scripts/build-classic-worker.mjs');
  const script = new URL('../../build/wasm/worker_transport.js', import.meta.url);
  // Share prototypes with the strict event comparisons and instanceof Error checks below.
  const worker = { JSON, Error };
  vm.runInNewContext(fs.readFileSync(script, 'utf8'), worker, { filename: script.pathname });
  return worker;
}

const { WorkerTransport, joinUnit } = process.argv.includes('--classic')
  ? await loadClassicTransport()
  : await import('../../bindings/wasm/worker_transport.mjs');

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const repoRoot = path.resolve(__dirname, '../..');
const profilePath = path.join(repoRoot, 'apps/gomo-cli/examples/rapfi-v3.ext');
const fixturesDir = path.join(repoRoot, 'tests/fixtures/gomocup/rapfi-v3');

const profileText = fs.readFileSync(profilePath, 'utf8');

function parseCoord(text) {
  const [x, y] = text.split(',').map((n) => Number.parseInt(n, 10));
  return { x, y };
}

function parseScore(text) {
  if (text === '+M*') return { kind: 'mateUnknown' };
  if (text === '-M*') return { kind: 'matedUnknown' };
  if (text.startsWith('+M')) return { kind: 'mateIn', value: Number.parseInt(text.slice(2), 10) };
  if (text.startsWith('-M')) return { kind: 'matedIn', value: Number.parseInt(text.slice(2), 10) };
  return { kind: 'eval', value: Number.parseInt(text, 10) };
}

function flipScore(score) {
  switch (score.kind) {
    case 'eval':
      return { kind: 'eval', value: -score.value };
    case 'mateIn':
      return { kind: 'matedIn', value: score.value };
    case 'matedIn':
      return { kind: 'mateIn', value: score.value };
    case 'mateUnknown':
      return { kind: 'matedUnknown' };
    case 'matedUnknown':
      return { kind: 'mateUnknown' };
    default:
      throw new Error(`unexpected score kind: ${score.kind}`);
  }
}

function expectedBlackViewScore(score, sideToMove) {
  return sideToMove === 'black' ? score : flipScore(score);
}

/**
 * Computes the expected JSON events directly from a Rapfi V3 transcript fixture.
 */
function buildExpectedFromFixture(lines, sideToMove) {
  const expectedInfoBlocks = [];
  const expectedMessages = [];
  let expectedBestMove = null;
  let block = [];

  for (let i = 1; i < lines.length; ++i) {
    const line = lines[i];
    if (line === 'INFO PV DONE') {
      const read = (label) => {
        const prefix = `INFO ${label} `;
        const hit = block.find((entry) => entry.startsWith(prefix));
        assert.ok(hit, `fixture block missing ${label}`);
        return hit.slice(prefix.length);
      };
      const rank = Number.parseInt(read('PV'), 10) + 1;
      const pvCount = Number.parseInt(read('NUMPV'), 10);
      const depth = Number.parseInt(read('DEPTH'), 10);
      const visits = Number.parseInt(read('NODES'), 10);
      const nodes = Number.parseInt(read('TOTALNODES'), 10);
      const elapsedMs = Number.parseInt(read('TOTALTIME'), 10);
      const score = parseScore(read('EVAL'));
      const winrate = Number.parseFloat(read('WINRATE'));
      const pv = read('BESTLINE').trim().split(/\s+/).map(parseCoord);

      const candidate = {
        rank,
        move: pv[0],
        score,
        blackView: { score: expectedBlackViewScore(score, sideToMove) },
        visits,
        winrate,
        principalVariation: pv,
      };
      const info = {
        schemaVersion: 1,
        type: 'info',
        sideToMove,
        depth,
        nodes,
        elapsedMs,
        pvCount,
        candidates: [candidate],
      };
      if (rank === 1) {
        info.score = score;
        info.blackView = { score: expectedBlackViewScore(score, sideToMove) };
        info.principalVariation = pv;
      }
      expectedInfoBlocks.push(info);
      block = [];
    } else if (line.startsWith('INFO ')) {
      block.push(line);
    } else if (line.startsWith('MESSAGE depth ')) {
      // Rapfi prints a legacy MESSAGE depth ... summary line after each INFO PV block;
      // GomocupParser parses these into InfoEvents as well.
    } else if (line.startsWith('MESSAGE ')) {
      expectedMessages.push(line.slice('MESSAGE '.length));
    } else if (line.startsWith('ERROR ')) {
      expectedMessages.push(line);
    } else if (/^\d+,\d+$/.test(line)) {
      expectedBestMove = parseCoord(line);
    }
  }
  assert.equal(block.length, 0, 'unclosed INFO PV block in fixture');
  assert.ok(expectedBestMove, 'fixture missing terminal best move');
  return { expectedInfoBlocks, expectedMessages, expectedBestMove };
}

async function main() {
  const mod = await createGomoModule();
  assert.equal(mod._gomo_schema_version(), 1);

  // 1. Replay all 4 gomoku-vn Rapfi V3 golden fixtures through WorkerTransport.
  const fixtures = [
    {
      name: 'error-and-block.txt',
      expectedBlocks: 5,
      position: { width: 15, height: 15, moves: [] },
      sideToMove: 'black',
    },
    {
      name: 'mate-black-to-move.txt',
      expectedBlocks: 25,
      position: { width: 15, height: 15, moves: [{ x: 7, y: 7 }, { x: 8, y: 8 }] },
      sideToMove: 'black',
    },
    {
      name: 'wall-portal-style1.txt',
      expectedBlocks: 27,
      position: {
        width: 15,
        height: 15,
        moves: [{ x: 7, y: 7 }, { x: 8, y: 8 }],
        layout: {
          blocked: [{ x: 0, y: 0 }],
          portals: [[{ x: 1, y: 1 }, { x: 13, y: 13 }]],
        },
      },
      sideToMove: 'black',
    },
    {
      name: 'white-to-move.txt',
      expectedBlocks: 22,
      position: { width: 15, height: 15, moves: [{ x: 7, y: 7 }] },
      sideToMove: 'white',
    },
  ];

  let totalInfoBlocks = 0;

  for (const fx of fixtures) {
    const rawLines = fs
      .readFileSync(path.join(fixturesDir, fx.name), 'utf8')
      .trimEnd()
      .split(/\r?\n/);
    assert.equal(rawLines[0], 'OK', `${fx.name}: first line must be OK`);

    let replayProfile = profileText;
    if (fx.name === 'error-and-block.txt') {
      const fatalEvents = [];
      const units = [];
      const wt = new WorkerTransport({
        module: mod,
        profileText,
        sendCommand(unit) { units.push(unit); },
        onEvent(event) { fatalEvents.push(event); },
      });
      assert.equal(wt.setOptions({ styleMargin: 60 }).ok, true);
      assert.deepEqual(units, ['INFO STYLE_MARGIN 60']);
      assert.equal(wt.startSearch(fx.position, {}).ok, true);
      for (const line of rawLines) wt.onEngineLine(line);
      assert.equal(wt.state().state, 'desynced');
      assert.deepEqual(fatalEvents.map((event) => event.type), ['unparsed', 'error']);
      assert.equal(fatalEvents[1].message, 'engine desynced: ERROR Unknown command: FOOBAR');
      wt.destroy();

      // Replay the same transcript under the default nonfatal policy to check all five PVs.
      replayProfile = profileText.replace(/^fatal regex="\^ERROR"$/m, '');
    }

    const { expectedInfoBlocks, expectedMessages, expectedBestMove } = buildExpectedFromFixture(
      rawLines,
      fx.sideToMove,
    );
    assert.equal(expectedInfoBlocks.length, fx.expectedBlocks, `${fx.name}: block count`);

    const sentUnits = [];
    const events = [];
    let transport = null;
    let linesFedInsideSend = 0;

    transport = new WorkerTransport({
      module: mod,
      profileText: replayProfile,
      sendCommand(unit) {
        sentUnits.push(unit);
        // Simulate single-thread Rapfi WASM printing synchronously inside sendCommand().
        if (unit.startsWith('START ') || unit.startsWith('RECTSTART ')) {
          transport.onEngineLine(rawLines[0]);
          linesFedInsideSend += 1;
        } else if (unit === 'BEGIN' || unit.startsWith('BOARD\n')) {
          // Verify no events have been delivered yet while still inside sendCommand.
          const eventsBefore = events.length;
          for (let i = 1; i < rawLines.length; ++i) {
            transport.onEngineLine(rawLines[i]);
            linesFedInsideSend += 1;
          }
          assert.equal(
            events.length,
            eventsBefore,
            `${fx.name}: events must not fire re-entrantly inside sendCommand`,
          );
        }
      },
      onEvent(event) {
        events.push(event);
      },
    });

    const caps = transport.capabilities();
    assert.equal(caps.schemaVersion, 1);
    assert.equal(caps.canStop, true);

    const startRes = transport.startSearch(fx.position, {});
    assert.equal(startRes.ok, true, `${fx.name}: startSearch failed: ${JSON.stringify(startRes)}`);
    assert.equal(linesFedInsideSend, rawLines.length, `${fx.name}: all fixture lines fed`);

    // Verify ADR-07 unit grouping: BOARD ... DONE was sent as a single '\n'-joined unit.
    if (fx.position.moves.length > 0 || fx.position.layout?.walls?.length) {
      const boardUnits = sentUnits.filter((u) => u.startsWith('BOARD\n'));
      assert.equal(boardUnits.length, 1, `${fx.name}: expected one BOARD unit`);
      assert.ok(boardUnits[0].endsWith('\nDONE'), `${fx.name}: BOARD unit must end with DONE`);
    } else {
      assert.ok(sentUnits.includes('BEGIN'), `${fx.name}: empty board sends BEGIN`);
    }

    // Verify no unparsed events in the search stream (only the initial START ack "OK").
    const unparsed = events.filter((e) => e.type === 'unparsed');
    assert.deepEqual(
      unparsed,
      [
        {
          schemaVersion: 1,
          type: 'unparsed',
          line: 'OK',
          tokens: [{ kind: 'text', value: 'OK', column: 0, length: 2 }],
        },
      ],
      `${fx.name}: unexpected unparsed events: ${JSON.stringify(unparsed)}`,
    );

    // Verify every detail-block InfoEvent (those with pvCount from INFO PV frames) against the
    // expected JSON, and confirm each trailing `MESSAGE depth ...` line also parsed as an InfoEvent.
    const allInfoEvents = events.filter((e) => e.type === 'info');
    const frameInfoEvents = allInfoEvents.filter((e) => e.pvCount !== undefined);
    const legacyInfoEvents = allInfoEvents.filter((e) => e.pvCount === undefined);
    assert.equal(frameInfoEvents.length, expectedInfoBlocks.length, `${fx.name}: frame InfoEvent count`);
    assert.equal(
      legacyInfoEvents.length,
      expectedInfoBlocks.length,
      `${fx.name}: legacy MESSAGE depth InfoEvent count`,
    );
    for (let i = 0; i < expectedInfoBlocks.length; ++i) {
      assert.deepEqual(
        frameInfoEvents[i],
        expectedInfoBlocks[i],
        `${fx.name}: frame InfoEvent[${i}] mismatch`,
      );
    }

    // Verify MessageEvents (including ERROR Unknown command: FOOBAR in error-and-block.txt).
    const msgEvents = events.filter((e) => e.type === 'message').map((e) => e.text);
    assert.deepEqual(msgEvents, expectedMessages, `${fx.name}: MessageEvents mismatch`);

    // Verify terminal BestMoveEvent.
    const last = events[events.length - 1];
    assert.deepEqual(last, {
      schemaVersion: 1,
      type: 'bestMove',
      coord: expectedBestMove,
    });
    assert.equal(transport.state().state, 'ready');

    totalInfoBlocks += frameInfoEvents.length;
    transport.destroy();
    console.log(
      `PASS ${fx.name}: ${frameInfoEvents.length} detail-block info events + ${legacyInfoEvents.length} summary info events, ${msgEvents.length} messages, bestMove=${last.coord.x},${last.coord.y} (sideToMove=${fx.sideToMove})`,
    );
  }

  assert.equal(totalInfoBlocks, 79, 'expected 79 total detail blocks across the 4 fixtures');

  // WKR-18: exercise both object and pre-serialized limits through the Wasm boundary.
  {
    const units = [];
    const wt = new WorkerTransport({
      module: mod,
      profileText,
      sendCommand(unit) { units.push(unit); },
    });
    const position = { width: 15, height: 15, moves: [] };
    assert.equal(wt.startSearch(position, { multiPv: 0 }).code, 'invalidValue');
    assert.equal(wt.startSearch(position, '{"minSecondMoveDistance":-1}').code, 'invalidValue');
    assert.deepEqual(units, []);
    assert.equal(wt.startSearch(position, { multiPv: 3, minSecondMoveDistance: 4 }).ok, true);
    assert.equal(units.at(-1), 'YXNBEST 3');
    wt.destroy();
  }

  // 2. Verify joinUnit helper, YXBLOCK unit grouping, deadline tick, and single-thread terminate().
  assert.equal(joinUnit(['BOARD', '7,7,1', 'DONE']), 'BOARD\n7,7,1\nDONE');
  assert.equal(joinUnit('BEGIN'), 'BEGIN');

  {
    const units = [];
    const events = [];
    let terminated = false;
    const singleThreadProfile = `${profileText}\ncapabilities can_stop=false\n`;
    const wt = new WorkerTransport({
      module: mod,
      profileText: singleThreadProfile,
      sendCommand(u) {
        units.push(u);
      },
      onEvent(ev) {
        events.push(ev);
      },
      terminate() {
        terminated = true;
      },
    });

    assert.equal(wt.capabilities().canStop, false);

    assert.equal(wt.tick(1000).ok, true);
    const optRes = wt.setOptions({
      rootExclusions: { type: 'coords', value: [{ x: 0, y: 0 }, { x: 1, y: 1 }] },
    });
    assert.equal(optRes.ok, true, `setOptions failed: ${JSON.stringify(optRes)}`);
    const startRes = wt.startSearch(
      {
        width: 15,
        height: 15,
        moves: [{ x: 7, y: 7 }],
      },
      { turnTimeMs: 200 },
    );
    assert.equal(startRes.ok, true);
    assert.ok(
      units.includes('YXBLOCK\n0,0\n1,1\nDONE'),
      `expected single YXBLOCK unit, got: ${JSON.stringify(units)}`,
    );

    // stop() on single-thread build reports unsupported; terminate() closes the engine.
    const stopRes = wt.stop();
    assert.equal(stopRes.ok, false);
    assert.equal(stopRes.result, 'unsupported');

    // Advance clock past turnTimeMs + grace to verify timer-based deadline works in WASM.
    assert.equal(wt.tick(15000).ok, true);
    assert.ok(
      events.some((e) => e.type === 'error'),
      `expected deadline error event, got: ${JSON.stringify(events)}`,
    );

    // terminate() after timeout invokes host hook and transitions state to closed.
    wt.terminate();
    assert.equal(terminated, true);
    assert.equal(wt.state().state, 'closed');
    wt.destroy();
  }

  // 2b. Verify terminate() during an active search on a single-thread build emits closed.
  {
    const events = [];
    let terminated = false;
    const singleThreadProfile = `${profileText}\ncapabilities can_stop=false\n`;
    const wt = new WorkerTransport({
      module: mod,
      profileText: singleThreadProfile,
      sendCommand() {},
      onEvent(ev) {
        events.push(ev);
      },
      terminate() {
        terminated = true;
      },
    });
    assert.equal(wt.startSearch({ width: 15, height: 15, moves: [] }, {}).ok, true);
    assert.equal(wt.state().state, 'busy');
    wt.terminate();
    assert.equal(terminated, true);
    assert.equal(wt.state().state, 'closed');
    assert.ok(events.some((e) => e.type === 'error'));
    wt.destroy();
  }

  // 3. Verify invalid profile surfaces invalidProfile ApiResult.
  assert.throws(
    () =>
      new WorkerTransport({
        module: mod,
        profileText: 'unknown-directive foo\n',
        sendCommand() {},
      }),
    (err) => err instanceof Error && err.apiResult?.code === 'invalidProfile',
  );

  // 4. Verify push event callback (gomo_set_sink, ADR-12 option C) directly on gomo.wasm.
  {
    const handle = mod._gomo_create(0);
    assert.notEqual(handle, 0);
    const pushed = [];
    const sinkPtr = mod.addFunction((evPtr) => {
      pushed.push(JSON.parse(mod.UTF8ToString(evPtr)));
    }, 'vpp');
    const sinkResPtr = mod._gomo_set_sink(handle, sinkPtr, 0);
    assert.equal(JSON.parse(mod.UTF8ToString(sinkResPtr)).ok, true);
    mod._gomo_free(sinkResPtr);

    const posStr = JSON.stringify({ width: 15, height: 15, moves: [] });
    const posLen = mod.lengthBytesUTF8(posStr) + 1;
    const posPtr = mod._malloc(posLen);
    mod.stringToUTF8(posStr, posPtr, posLen);
    const limLen = 3;
    const limPtr = mod._malloc(limLen);
    mod.stringToUTF8('{}', limPtr, limLen);
    const startPtr = mod._gomo_start_search(handle, posPtr, limPtr);
    assert.equal(JSON.parse(mod.UTF8ToString(startPtr)).ok, true);
    mod._gomo_free(startPtr);
    mod._free(posPtr);
    mod._free(limPtr);

    // Drain outgoing units in pull mode.
    const pulledUnits = [];
    while (true) {
      const uPtr = mod._gomo_poll_command(handle);
      if (uPtr === 0) break;
      pulledUnits.push(mod.UTF8ToString(uPtr));
      mod._gomo_free(uPtr);
    }
    assert.ok(pulledUnits.includes('BEGIN'));

    // Feed best move and verify push sink fired synchronously on gomo_feed_line's stack.
    const movePtr = mod._malloc(4);
    mod.stringToUTF8('7,7', movePtr, 4);
    const feedPtr = mod._gomo_feed_line(handle, movePtr);
    assert.equal(JSON.parse(mod.UTF8ToString(feedPtr)).ok, true);
    mod._gomo_free(feedPtr);
    mod._free(movePtr);

    assert.deepEqual(pushed, [{ schemaVersion: 1, type: 'bestMove', coord: { x: 7, y: 7 } }]);

    mod._gomo_destroy(handle);
    mod.removeFunction(sinkPtr);
  }

  console.log('ALL WKR-14 WASM REPLAY AND TRANSPORT CHECKS PASSED');
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});

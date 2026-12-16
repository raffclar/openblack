// Test of the list of the canvases that a thread sends (web/page/canvas-keep.js). Run with node.
'use strict';

const assert = require('node:assert/strict');
const { keepSentCanvases } = require('../web/page/canvas-keep.js');

let count = 0;
const check = (name, body) => {
  body();
  count += 1;
  console.log(`ok ${count} ${name}`);
};

class FakeCanvas {}
const isCanvas = (item) => item instanceof FakeCanvas;

// A page scope: it has a Worker class whose postMessage records each call
const pageScope = () => {
  const sent = [];
  class Worker {
    postMessage(message, options) {
      sent.push({ worker: this, message, options });
    }
  }
  return { scope: { Worker }, sent };
};

// A worker scope: the global object is an instance of WorkerGlobalScope and has its own postMessage
const workerScope = () => {
  const sent = [];
  class WorkerGlobalScope {}
  const scope = new WorkerGlobalScope();
  scope.WorkerGlobalScope = WorkerGlobalScope;
  scope.postMessage = (message, options) => sent.push({ message, options });
  return { scope, sent };
};

check('the page keeps a canvas that it sends to a worker in a transfer list', () => {
  const { scope, sent } = pageScope();
  const kept = keepSentCanvases(scope, isCanvas);
  const canvas = new FakeCanvas();
  const worker = new scope.Worker();
  worker.postMessage({ cmd: 2 }, [canvas]);
  assert.deepEqual(kept, [canvas]);
  assert.equal(sent.length, 1);
  assert.equal(sent[0].worker, worker);
  assert.deepEqual(sent[0].message, { cmd: 2 });
  assert.deepEqual(sent[0].options, [canvas]);
});

check('the page keeps a canvas of a transfer list in an options object', () => {
  const { scope } = pageScope();
  const kept = keepSentCanvases(scope, isCanvas);
  const canvas = new FakeCanvas();
  new scope.Worker().postMessage('start', { transfer: [canvas] });
  assert.deepEqual(kept, [canvas]);
});

check('a worker keeps a canvas that it sends to the page', () => {
  const { scope, sent } = workerScope();
  const kept = keepSentCanvases(scope, isCanvas);
  const canvas = new FakeCanvas();
  scope.postMessage({ cmd: 'spawnThread' }, [canvas]);
  assert.deepEqual(kept, [canvas]);
  assert.equal(sent.length, 1);
});

check('the list does not keep other transferred items or messages with no transfer list', () => {
  const { scope } = workerScope();
  const kept = keepSentCanvases(scope, isCanvas);
  scope.postMessage({ openblackLog: 'text' });
  scope.postMessage('bytes', [new ArrayBuffer(4)]);
  assert.deepEqual(kept, []);
});

check('a canvas that a thread sends again stays in the list one time', () => {
  const { scope } = pageScope();
  const kept = keepSentCanvases(scope, isCanvas);
  const canvas = new FakeCanvas();
  const worker = new scope.Worker();
  worker.postMessage(1, [canvas]);
  worker.postMessage(2, [canvas]);
  assert.deepEqual(kept, [canvas]);
});

check('a page scope with no worker class and a worker scope with no send function change nothing', () => {
  assert.deepEqual(keepSentCanvases({}, isCanvas), []);
  class WorkerGlobalScope {}
  const scope = new WorkerGlobalScope();
  scope.WorkerGlobalScope = WorkerGlobalScope;
  assert.deepEqual(keepSentCanvases(scope, isCanvas), []);
  assert.equal(scope.postMessage, undefined);
});

console.log(`1..${count}`);

// Test of the clock of the display frames of a hidden tab (web/page/frame-clock-worker.js). Run with node.
'use strict';

const assert = require('node:assert/strict');
const { makeFrameClock, k_HiddenFrameMs } = require('../web/page/frame-clock-worker.js');

let count = 0;
const check = (name, body) => {
  body();
  count += 1;
  console.log(`ok ${count} ${name}`);
};

// Fake timers: run(ms) moves the time and calls each interval that is due
const fakeTimers = () => {
  let now = 0;
  let next = 1;
  const intervals = new Map();
  return {
    setInterval(callback, ms) {
      intervals.set(next, { callback, ms, due: now + ms });
      return next++;
    },
    clearInterval(id) {
      intervals.delete(id);
    },
    run(ms) {
      const end = now + ms;
      for (;;) {
        const due = [...intervals.values()].filter((timer) => timer.due <= end).sort((a, b) => a.due - b.due)[0];
        if (!due) {
          break;
        }
        now = due.due;
        due.due += due.ms;
        due.callback();
      }
      now = end;
    },
    count: () => intervals.size,
  };
};

const frames = () => new Int32Array(new SharedArrayBuffer(Int32Array.BYTES_PER_ELEMENT));

check('the clock ticks 60 times each second', () => {
  assert.equal(Math.round(1000 / k_HiddenFrameMs), 60);
});

check('a visible tab gets no ticks from the clock', () => {
  const timers = fakeTimers();
  const displayFrames = frames();
  const clock = makeFrameClock(displayFrames, timers);
  clock.setHidden(false);
  timers.run(1000);
  assert.equal(Atomics.load(displayFrames, 0), 0);
  assert.equal(clock.running(), false);
});

check('a hidden tab gets 60 display frames each second', () => {
  const timers = fakeTimers();
  const displayFrames = frames();
  const clock = makeFrameClock(displayFrames, timers);
  clock.setHidden(true);
  timers.run(1000);
  assert.equal(Atomics.load(displayFrames, 0), 60);
  // The clock continues at the same rate for ten minutes. The fake time adds fractions of a millisecond, thus the
  // count can be one less.
  timers.run(600000);
  assert.ok(Math.abs(Atomics.load(displayFrames, 0) - (60 + 36000)) <= 1);
});

check('the clock stops when the tab shows again', () => {
  const timers = fakeTimers();
  const displayFrames = frames();
  const clock = makeFrameClock(displayFrames, timers);
  clock.setHidden(true);
  timers.run(500);
  clock.setHidden(false);
  const shown = Atomics.load(displayFrames, 0);
  timers.run(1000);
  assert.equal(Atomics.load(displayFrames, 0), shown);
  assert.equal(timers.count(), 0);
});

check('two hidden messages start one clock only', () => {
  const timers = fakeTimers();
  const displayFrames = frames();
  const clock = makeFrameClock(displayFrames, timers);
  clock.setHidden(true);
  clock.setHidden(true);
  assert.equal(timers.count(), 1);
  timers.run(1000);
  assert.equal(Atomics.load(displayFrames, 0), 60);
});

check('a tick wakes a thread that waits for the count to change', () => {
  const timers = fakeTimers();
  const displayFrames = frames();
  const clock = makeFrameClock(displayFrames, timers);
  const before = Atomics.load(displayFrames, 0);
  clock.setHidden(true);
  timers.run(k_HiddenFrameMs);
  // The wait returns at once because the count changed
  assert.equal(Atomics.wait(displayFrames, 0, before, 0), 'not-equal');
});

console.log(`1..${count}`);

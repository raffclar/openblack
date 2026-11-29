// openblack web page: the display frames of a hidden tab (deviation 305). The game threads start each frame at a display
// frame of the page (web/page/launcher.js). A hidden tab gets no display frames, and the timers of the page come only
// about one time each second. The timers of a worker continue at their rate in a hidden tab, in Chrome and in Firefox.
// Thus, while the tab is hidden, this worker adds one to the count of display frames 60 times each second. The game
// then continues its turns and its lobby messages, and draws nothing.
'use strict';

// The time between two display frames of a hidden tab, in milliseconds. The game plays at most 60 frames each second.
const k_HiddenFrameMs = 1000 / 60;

/**
 * The clock of the display frames of a hidden tab. setHidden(true) starts the clock, setHidden(false) stops it. Each tick
 * adds one to the count of display frames and wakes the threads that wait for the count to change.
 */
function makeFrameClock(displayFrames, timers = globalThis) {
  let interval = null;
  const tick = () => {
    Atomics.add(displayFrames, 0, 1);
    Atomics.notify(displayFrames, 0);
  };
  return {
    setHidden(hidden) {
      if (hidden && interval === null) {
        interval = timers.setInterval(tick, k_HiddenFrameMs);
      } else if (!hidden && interval !== null) {
        timers.clearInterval(interval);
        interval = null;
      }
    },
    running: () => interval !== null,
  };
}

if (typeof module !== 'undefined') {
  module.exports = { makeFrameClock, k_HiddenFrameMs };
} else {
  // The first message gives the shared count of display frames. Each message tells if the tab is hidden.
  let clock = null;
  self.onmessage = (event) => {
    const { displayFrames, hidden } = event.data;
    if (clock === null && displayFrames) {
      clock = makeFrameClock(displayFrames);
    }
    clock?.setHidden(Boolean(hidden));
  };
}

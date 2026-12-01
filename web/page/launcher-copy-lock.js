// openblack web page: a lock between the pages of the game in this browser, for the copy of the game data in the
// private storage of the site (OPFS).
//
// A page that plays from the copy reads the files of the copy while the game plays. A page in another tab that makes
// the copy again removes these files and writes them again. The reads of the first game then fail, and the game stops.
// Thus a page that uses the copy holds the lock together with the other pages that use it. A page that writes the copy
// must get the lock for itself alone. When another page holds the lock, the page does not write the copy.
'use strict';

// The name of the lock. All the pages of the same site in this browser share it.
const k_CopyLockName = 'openblack-game-copy';

// True when the browser gives locks between its pages (Web Locks)
function hasLocks(locks) {
  return Boolean(locks) && typeof locks.request === 'function';
}

// Holds the lock together with the other pages that read the copy. A page that writes the copy at this time keeps the
// lock until its copy is complete, thus this function waits for it. Gives a function that lets the lock go. Without
// Web Locks, or when the browser refuses the lock, it gives a function that does nothing.
async function holdCopyForReading(locks) {
  if (!hasLocks(locks)) {
    return () => {};
  }
  let letGo = () => {};
  const held = new Promise((resolve) => {
    letGo = resolve;
  });
  const got = await new Promise((resolve) => {
    locks.request(k_CopyLockName, { mode: 'shared' }, () => {
      resolve(true);
      return held;
    }).catch(() => resolve(false));
  });
  return got ? () => letGo() : () => {};
}

// Does the write of the copy only when no other page holds the lock. Gives { written: true, result } with the result
// of the write, or { written: false } when another page reads or writes the copy. Without Web Locks, or when the
// browser refuses the lock, the write occurs with no lock.
async function writeCopyAlone(locks, write) {
  if (!hasLocks(locks)) {
    return { written: true, result: await write() };
  }
  let started = false;
  try {
    return await locks.request(k_CopyLockName, { mode: 'exclusive', ifAvailable: true }, async (lock) => {
      if (!lock) {
        return { written: false };
      }
      started = true;
      return { written: true, result: await write() };
    });
  } catch (error) {
    // An error of the write itself goes to the caller. Only a refused lock lets the write occur without it.
    if (started) {
      throw error;
    }
    return { written: true, result: await write() };
  }
}

if (typeof module !== 'undefined') {
  module.exports = { holdCopyForReading, writeCopyAlone, k_CopyLockName };
}

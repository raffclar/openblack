// Test of the lock of the copy of the game data (web/page/launcher-copy-lock.js). Run with node.
'use strict';

const assert = require('node:assert/strict');
const { holdCopyForReading, writeCopyAlone, k_CopyLockName } = require('../web/page/launcher-copy-lock.js');

let count = 0;
const check = async (name, body) => {
  await body();
  count += 1;
  console.log(`ok ${count} ${name}`);
};

// A fake lock manager with shared and exclusive locks, as the Web Locks of a browser. A request waits until its lock is
// free, or with ifAvailable it gets null at once. The names of the requests go in the list.
const fakeLocks = () => {
  let exclusive = false;
  let shared = 0;
  const waiting = [];
  const names = [];
  const free = (mode) => (mode === 'exclusive' ? !exclusive && shared === 0 : !exclusive);
  const run = (request) => {
    if (request.mode === 'exclusive') {
      exclusive = true;
    } else {
      shared += 1;
    }
    const end = () => {
      if (request.mode === 'exclusive') {
        exclusive = false;
      } else {
        shared -= 1;
      }
      grant();
    };
    Promise.resolve()
      .then(() => request.callback({ name: request.name, mode: request.mode }))
      .then((value) => {
        end();
        request.resolve(value);
      }, (error) => {
        end();
        request.reject(error);
      });
  };
  const grant = () => {
    while (waiting.length > 0 && free(waiting[0].mode)) {
      run(waiting.shift());
    }
  };
  return {
    names,
    held: () => ({ exclusive, shared }),
    request(name, options, callback) {
      names.push(name);
      const mode = options.mode ?? 'exclusive';
      if (options.ifAvailable && (!free(mode) || waiting.length > 0)) {
        return Promise.resolve().then(() => callback(null));
      }
      return new Promise((resolve, reject) => {
        waiting.push({ name, mode, callback, resolve, reject });
        grant();
      });
    },
  };
};

const tick = () => new Promise((resolve) => setTimeout(resolve, 0));

(async () => {
  await check('without Web Locks the write occurs', async () => {
    let writes = 0;
    const copy = await writeCopyAlone(undefined, async () => {
      writes += 1;
      return true;
    });
    assert.deepEqual(copy, { written: true, result: true });
    assert.equal(writes, 1);
    const letGo = await holdCopyForReading(undefined);
    assert.equal(typeof letGo, 'function');
    letGo();
  });

  await check('with no page on the copy the write occurs and gives its result', async () => {
    const locks = fakeLocks();
    const copy = await writeCopyAlone(locks, async () => 'done');
    assert.deepEqual(copy, { written: true, result: 'done' });
    assert.deepEqual(locks.names, [k_CopyLockName]);
    assert.deepEqual(locks.held(), { exclusive: false, shared: 0 });
  });

  await check('a page that plays from the copy stops the write of another page', async () => {
    const locks = fakeLocks();
    const letGo = await holdCopyForReading(locks);
    let writes = 0;
    const copy = await writeCopyAlone(locks, async () => {
      writes += 1;
      return true;
    });
    assert.deepEqual(copy, { written: false });
    assert.equal(writes, 0);
    letGo();
    await tick();
    const after = await writeCopyAlone(locks, async () => true);
    assert.deepEqual(after, { written: true, result: true });
  });

  await check('two pages can play from the copy at the same time', async () => {
    const locks = fakeLocks();
    const first = await holdCopyForReading(locks);
    const second = await holdCopyForReading(locks);
    assert.deepEqual(locks.held(), { exclusive: false, shared: 2 });
    first();
    second();
    await tick();
    assert.deepEqual(locks.held(), { exclusive: false, shared: 0 });
  });

  await check('a page that chooses the copy during a write waits until the copy is complete', async () => {
    const locks = fakeLocks();
    let finishWrite = () => {};
    const writing = writeCopyAlone(locks, () => new Promise((resolve) => {
      finishWrite = () => resolve(true);
    }));
    await tick();
    let reading = false;
    const hold = holdCopyForReading(locks).then((letGo) => {
      reading = true;
      return letGo;
    });
    await tick();
    assert.equal(reading, false);
    finishWrite();
    assert.deepEqual(await writing, { written: true, result: true });
    const letGo = await hold;
    assert.equal(reading, true);
    letGo();
  });

  await check('an error of the write goes to the caller and the write does not occur again', async () => {
    const locks = fakeLocks();
    let writes = 0;
    await assert.rejects(writeCopyAlone(locks, async () => {
      writes += 1;
      throw new Error('disk full');
    }), /disk full/);
    assert.equal(writes, 1);
    assert.deepEqual(locks.held(), { exclusive: false, shared: 0 });
  });

  await check('a refused lock lets the write and the read occur without it', async () => {
    const refusing = { request: () => Promise.reject(new Error('SecurityError')) };
    let writes = 0;
    const copy = await writeCopyAlone(refusing, async () => {
      writes += 1;
      return true;
    });
    assert.deepEqual(copy, { written: true, result: true });
    assert.equal(writes, 1);
    const letGo = await holdCopyForReading(refusing);
    letGo();
  });

  console.log(`${count} checks passed`);
})().catch((error) => {
  console.error(error);
  process.exit(1);
});

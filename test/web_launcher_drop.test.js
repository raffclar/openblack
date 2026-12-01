// Test of a folder that the user drops on the web page (web/page/launcher-drop.js). Run with node.
'use strict';

const assert = require('node:assert/strict');
const { droppedEntries, dropIsOneFolder, readDroppedEntries, listenForDrops } = require('../web/page/launcher-drop.js');

// Fakes of the file system entries that a browser gives for a drop. A folder gives its entries in parts of the given
// size, and then an empty part, as the browsers do.
const fakeFile = (name) => ({
  name,
  isFile: true,
  isDirectory: false,
  file: (resolve) => resolve({ name }),
});
const fakeFolder = (name, children, partSize = 2, { failRead = false } = {}) => ({
  name,
  isFile: false,
  isDirectory: true,
  createReader() {
    let next = 0;
    return {
      readEntries(resolve, reject) {
        if (failRead) {
          reject(new Error('NotReadableError'));
          return;
        }
        const part = children.slice(next, next + partSize);
        next += part.length;
        resolve(part);
      },
    };
  },
});

// Simple fakes of the rules of the launcher: the top folders that the game reads, and the files that it reads
const gameFolders = new Set(['audio', 'data', 'scripts', 'plug ins', 'online maps']);
const isGameFile = (path) => {
  const parts = path.split('/');
  if (parts.length === 1) {
    return !/\.exe$/i.test(path);
  }
  return gameFolders.has(parts[0].toLowerCase());
};

const install = () => [
  fakeFolder('Data', [fakeFile('Allmeshes.g3d'), fakeFolder('Landscape', [fakeFile('Land1.lnd')])]),
  fakeFolder('Scripts', [fakeFile('Land1.txt'), fakeFile('InfoScript.txt'), fakeFile('Objective.txt')]),
  fakeFolder('Movies', [fakeFile('Intro.bik')]),
  fakeFile('runblack.exe'),
  fakeFile('readme.txt'),
];
const paths = (files) => files.map((entry) => entry.path).sort();
const k_InstallPaths = [
  'Data/Allmeshes.g3d',
  'Data/Landscape/Land1.lnd',
  'Scripts/InfoScript.txt',
  'Scripts/Land1.txt',
  'Scripts/Objective.txt',
  'readme.txt',
];

// Fakes of the page parts for the drop events
const fakeTarget = () => {
  const listeners = {};
  return {
    listeners,
    addEventListener: (type, listener) => (listeners[type] ??= []).push(listener),
    fire(type, event) {
      for (const listener of listeners[type] ?? []) {
        listener(event);
      }
    },
  };
};
const fakeZone = () => {
  const zone = fakeTarget();
  zone.classes = new Set();
  zone.classList = { add: (name) => zone.classes.add(name), remove: (name) => zone.classes.delete(name) };
  zone.contains = (node) => node === zone || node === 'zone-text';
  return zone;
};
const fakeEvent = (target, items = []) => {
  const event = { target, prevented: false, dataTransfer: { items, dropEffect: 'move' } };
  event.preventDefault = () => {
    event.prevented = true;
  };
  return event;
};
const fakeItem = (entry, kind = 'file') => ({ kind, webkitGetAsEntry: () => entry });

const tests = [
  ['the drop of the install folder gives paths relative to that folder', async () => {
    const files = await readDroppedEntries([fakeFolder('Black & White', install())], isGameFile, gameFolders);
    assert.deepEqual(paths(files), k_InstallPaths);
  }],
  ['the drop of the parts of the install gives the same paths', async () => {
    const files = await readDroppedEntries(install(), isGameFile, gameFolders);
    assert.deepEqual(paths(files), k_InstallPaths);
  }],
  ['each file has its File object from the browser', async () => {
    const files = await readDroppedEntries([fakeFile('readme.txt')], isGameFile, gameFolders);
    assert.deepEqual(files, [{ path: 'readme.txt', file: { name: 'readme.txt' } }]);
  }],
  ['a folder with many entries gives all the parts', async () => {
    const many = Array.from({ length: 250 }, (_, index) => fakeFile(`file${index}.txt`));
    const files = await readDroppedEntries([fakeFolder('Black & White', [fakeFolder('Data', many, 100)])], isGameFile,
      gameFolders);
    assert.equal(files.length, 250);
  }],
  ['the top folders that the game does not read are not read', async () => {
    const files = await readDroppedEntries([fakeFolder('Black & White', [fakeFolder('Movies', [], 2,
      { failRead: true })])], isGameFile, gameFolders);
    assert.deepEqual(files, []);
  }],
  ['a read error goes to the caller', async () => {
    await assert.rejects(
      readDroppedEntries([fakeFolder('Black & White', [], 2, { failRead: true })], isGameFile, gameFolders),
      /NotReadableError/);
  }],
  ['only one folder alone is the install folder', async () => {
    assert.equal(dropIsOneFolder([fakeFolder('Black & White', [])]), true);
    assert.equal(dropIsOneFolder([fakeFile('readme.txt')]), false);
    assert.equal(dropIsOneFolder([fakeFolder('Data', []), fakeFolder('Scripts', [])]), false);
    assert.equal(dropIsOneFolder([]), false);
  }],
  ['the entries of a drop are only the file items with an entry', async () => {
    const folder = fakeFolder('Black & White', []);
    const items = [fakeItem(folder), fakeItem(null), fakeItem(fakeFile('x'), 'string'), { kind: 'file' }];
    assert.deepEqual(droppedEntries({ items }), [folder]);
    assert.deepEqual(droppedEntries(null), []);
    assert.deepEqual(droppedEntries({}), []);
  }],
  ['a drop on the zone gives the entries and stops the browser', async () => {
    const win = fakeTarget();
    const zone = fakeZone();
    const drops = [];
    listenForDrops(win, zone, (entries) => drops.push(entries));
    const folder = fakeFolder('Black & White', []);

    const over = fakeEvent('zone-text', [fakeItem(folder)]);
    zone.fire('dragover', over);
    win.fire('dragover', over);
    assert.equal(over.prevented, true);
    assert.equal(over.dataTransfer.dropEffect, 'copy');
    assert.equal(zone.classes.has('active'), true);

    const drop = fakeEvent('zone-text', [fakeItem(folder)]);
    zone.fire('drop', drop);
    win.fire('drop', drop);
    assert.equal(drop.prevented, true);
    assert.equal(zone.classes.has('active'), false);
    assert.deepEqual(drops, [[folder]]);
  }],
  ['a drop out of the zone does nothing and does not open the item', async () => {
    const win = fakeTarget();
    const zone = fakeZone();
    const drops = [];
    listenForDrops(win, zone, (entries) => drops.push(entries));

    const over = fakeEvent('page', [fakeItem(fakeFolder('Black & White', []))]);
    win.fire('dragover', over);
    assert.equal(over.prevented, true);
    assert.equal(over.dataTransfer.dropEffect, 'none');

    const drop = fakeEvent('page', [fakeItem(fakeFolder('Black & White', []))]);
    win.fire('drop', drop);
    assert.equal(drop.prevented, true);
    assert.deepEqual(drops, []);
  }],
  ['the zone is not active after the pointer goes out', async () => {
    const zone = fakeZone();
    listenForDrops(fakeTarget(), zone, () => {});
    zone.fire('dragover', fakeEvent(zone));
    zone.fire('dragleave', fakeEvent(zone));
    assert.equal(zone.classes.has('active'), false);
  }],
];

(async () => {
  let failed = 0;
  for (const [name, body] of tests) {
    try {
      await body();
      console.log(`ok ${name}`);
    } catch (error) {
      failed += 1;
      console.error(`FAILED ${name}\n${error.stack}`);
    }
  }
  console.log(`${tests.length - failed}/${tests.length} passed`);
  process.exit(failed ? 1 : 0);
})();

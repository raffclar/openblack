// ******************************************************************************
// Copyright (c) 2018-2026 openblack developers
//
// For a complete list of all authors, please refer to contributors.md
// Interested in contributing? Visit https://github.com/openblack/openblack
//
// openblack is licensed under the GNU General Public License version 3.
// ******************************************************************************
// Test page worker: writes each file of the list into game-copy/<path> of the private storage, then the marker file
// of a complete copy. Only a worker can write a file of this storage in place in all browsers.
'use strict';

self.onmessage = async (event) => {
  const { from, list } = event.data;
  try {
    const root = await navigator.storage.getDirectory();
    await root.removeEntry('game-copy', { recursive: true }).catch(() => {});
    const copy = await root.getDirectoryHandle('game-copy', { create: true });
    let count = 0;
    for (const { path } of list) {
      const parts = path.split('/');
      let folder = copy;
      for (const part of parts.slice(0, -1)) {
        folder = await folder.getDirectoryHandle(part, { create: true });
      }
      const file = await folder.getFileHandle(parts.at(-1), { create: true });
      const answer = await fetch(`${from}/game/${parts.map(encodeURIComponent).join('/')}`);
      const bytes = new Uint8Array(await answer.arrayBuffer());
      const access = await file.createSyncAccessHandle();
      access.truncate(0);
      access.write(bytes, { at: 0 });
      access.flush();
      access.close();
      count += 1;
      if (count % 50 === 0) {
        postMessage({ count });
      }
    }
    const marker = await (await copy.getFileHandle('.openblack-copy-complete', { create: true })).createSyncAccessHandle();
    marker.write(new TextEncoder().encode(`${count} files\n`), { at: 0 });
    marker.flush();
    marker.close();
    postMessage({ done: true });
  } catch (error) {
    postMessage({ error: String(error) });
  }
};

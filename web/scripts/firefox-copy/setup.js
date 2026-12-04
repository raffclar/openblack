// ******************************************************************************
// Copyright (c) 2018-2026 openblack developers
//
// For a complete list of all authors, please refer to contributors.md
// Interested in contributing? Visit https://github.com/openblack/openblack
//
// openblack is licensed under the GNU General Public License version 3.
// ******************************************************************************
// Test page: copies the game data from a local game file server (game-files-serve.py) into the private storage of the
// page origin, as the game page keeps its copy (game-copy). The game page then reads the copy with "Use the copy".
// A test browser that cannot give a folder to the file input of the page (Firefox through WebDriver) uses this page.
//
// Serve this folder with web/scripts/serve.py --overlay, on the port of the game page, because the private storage
// belongs to one origin. Give the game file server with the page parameter "from", for example
// setup.html?from=http://127.0.0.1:8950, and with serve.py --connect for that origin.
'use strict';

const lines = [];
// The test script reads this text, as it reads the game log of the game page
globalThis.openblackLogText = () => lines.join('\n');
const out = document.getElementById('out');

async function copyAll() {
  const from = new URLSearchParams(location.search).get('from') || 'http://127.0.0.1:8950';
  const list = await (await fetch(`${from}/list.json`)).json();
  const worker = new Worker('setup-worker.js');
  const start = performance.now();
  await new Promise((resolve, reject) => {
    worker.onmessage = (event) => {
      if (event.data.error) {
        reject(new Error(event.data.error));
      } else if (event.data.done) {
        resolve();
      } else {
        out.textContent = `${event.data.count} of ${list.length} files`;
      }
    };
    worker.postMessage({ from, list });
  });
  lines.push(`SETUP DONE: ${list.length} files in ${((performance.now() - start) / 1000).toFixed(1)} s`);
}

copyAll().catch((error) => lines.push(`SETUP DONE with an error: ${error}`));

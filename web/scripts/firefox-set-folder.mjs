// ******************************************************************************
// Copyright (c) 2018-2026 openblack developers
//
// For a complete list of all authors, please refer to contributors.md
// Interested in contributing? Visit https://github.com/openblack/openblack
//
// openblack is licensed under the GNU General Public License version 3.
// ******************************************************************************
// Gives a folder to the folder input (#folder-input) of the page in the top tab of a test Firefox, through WebDriver
// BiDi. Marionette cannot give a folder to an input with webkitdirectory; the BiDi command input.setFiles can.
//
// Usage: node firefox-set-folder.mjs <BiDi port> <url> <folder> [selector]
// The Firefox must run with --remote-debugging-port <BiDi port> and have no other WebDriver session: Firefox has one
// session at a time. The script opens the address in the top tab, gives the folder, ends its session and leaves the
// Firefox open.
const [port, url, folder, selector = '#folder-input'] = process.argv.slice(2);

const socket = new WebSocket(`ws://127.0.0.1:${port}/session`);
let next = 0;
const waiting = new Map();
const send = (method, params = {}) => new Promise((resolve, reject) => {
  const id = ++next;
  waiting.set(id, { resolve, reject });
  socket.send(JSON.stringify({ id, method, params }));
});
socket.onmessage = (event) => {
  const message = JSON.parse(event.data);
  const entry = waiting.get(message.id);
  if (!entry) {
    return;
  }
  waiting.delete(message.id);
  if (message.type === 'error') {
    entry.reject(new Error(`${message.error}: ${message.message}`));
  } else {
    entry.resolve(message.result);
  }
};
await new Promise((resolve, reject) => {
  socket.onopen = resolve;
  socket.onerror = () => reject(new Error('BiDi does not answer'));
});

try {
  await send('session.new', { capabilities: {} });
  const tree = await send('browsingContext.getTree', { maxDepth: 0 });
  const context = tree.contexts[0].context;
  await send('browsingContext.navigate', { context, url, wait: 'complete' });
  let element = null;
  // The page can take some time to make the input: ask again until it is there
  for (let i = 0; i < 600 && !element; ++i) {
    const found = await send('script.evaluate', {
      expression: `document.querySelector(${JSON.stringify(selector)})`,
      target: { context },
      awaitPromise: false,
      resultOwnership: 'root',
    });
    if (found.type === 'success' && found.result.type === 'node') {
      element = { sharedId: found.result.sharedId };
    } else {
      await new Promise((resolve) => setTimeout(resolve, 100));
    }
  }
  if (!element) {
    throw new Error(`the page has no ${selector}`);
  }
  await send('input.setFiles', { context, element, files: [folder] });
  console.log(`folder given: ${folder}`);
  await send('session.end');
} catch (error) {
  console.log(`folder not given: ${error.message}`);
  process.exitCode = 1;
}
socket.close();

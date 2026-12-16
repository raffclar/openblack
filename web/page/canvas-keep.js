// openblack web build: code that the build puts before the game's own JavaScript. It runs in each thread of the game.
//
// The game canvas moves from the page to the game thread. Then it moves through the page to the render thread. Each
// move leaves an empty copy of the canvas in the thread that sent it. In Firefox, all the copies share one link to the
// canvas on the page. When the browser removes an empty copy from memory, it also breaks this link. The render thread
// then draws its frames, but the page shows no new frame: the canvas stops on a picture, or it becomes black.
//
// Thus each thread keeps every canvas that it sends to another thread. The browser then does not remove the empty
// copies. A thread sends the canvas only a few times, so the list stays small.

/**
 * Keeps each OffscreenCanvas that a message sends from this thread. Each send function that the scope has adds the
 * canvases of its transfer list to the list `kept`.
 * - scope: the global object of the thread. In the page it has Worker, in a worker it has postMessage.
 * - isCanvas: tells if an item of a transfer list is an OffscreenCanvas.
 * Returns the list of the kept canvases.
 */
function keepSentCanvases(scope, isCanvas, kept = []) {
  const keep = (options) => {
    const transfer = Array.isArray(options) ? options : options && options.transfer;
    if (!Array.isArray(transfer)) {
      return;
    }
    for (const item of transfer) {
      if (isCanvas(item) && !kept.includes(item)) {
        kept.push(item);
      }
    }
  };
  const wrap = (owner, name) => {
    const send = owner && owner[name];
    if (typeof send !== 'function') {
      return;
    }
    owner[name] = function (message, options, ...rest) {
      keep(options);
      return send.call(this, message, options, ...rest);
    };
  };
  // The page sends the canvas to a worker. A worker sends the canvas to the page.
  wrap(scope.Worker && scope.Worker.prototype, 'postMessage');
  if (typeof scope.WorkerGlobalScope !== 'undefined' && scope instanceof scope.WorkerGlobalScope) {
    wrap(scope, 'postMessage');
  }
  return kept;
}

if (typeof module !== 'undefined' && module.exports) {
  module.exports = { keepSentCanvases };
} else if (typeof OffscreenCanvas !== 'undefined') {
  globalThis.openblackSentCanvases = keepSentCanvases(globalThis, (item) => item instanceof OffscreenCanvas);
}

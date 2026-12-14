// openblack web build: the mouse and keyboard of the page. The build puts this code after the game's own JavaScript.
//
// The game moves its own pointer, because a web page cannot move the pointer of the system. The page locks the pointer
// to the game canvas, and the game gets only the movements of the mouse:
// - A click on the game canvas takes the pointer, from the time that the game window listens to the lock.
// - The browser frees the pointer on Escape. Thus the first Escape frees the pointer, and the second Escape goes to the
//   game. In full screen with a keyboard lock, the game gets the first Escape and asks the page to free the pointer.
// - Where the browser has it (Chromium), the lock asks for the raw movements of the mouse, without the pointer speed
//   and the acceleration of the system. After a browser refuses them, the page asks for the lock without them. This
//   request then comes in the event of the click, as Firefox wants it.
//
// The browser lets only the main thread lock the pointer and show the page on the full screen. The game thread asks
// the page through globalThis.openblackInput (see src/Web/WebPointer.cpp).
if (typeof WorkerGlobalScope === 'undefined' || !(self instanceof WorkerGlobalScope)) {
  const canvas = Module['canvas'];
  const game = canvas.parentElement;
  const say = (text) => (Module['print'] || console.log)(`Input: ${text}`);

  // Tell the game thread when the lock starts or stops. The call runs on this thread and only writes a value. Until
  // the game code is ready, the page tries again a short time later.
  const tellGame = () => {
    const locked = document.pointerLockElement === canvas;
    const changed = typeof _openblack_web_pointer_lock_changed === 'function'
      ? _openblack_web_pointer_lock_changed : Module['_openblack_web_pointer_lock_changed'];
    try {
      changed(locked ? 1 : 0, lockClick ? lockClick.x : -1, lockClick ? lockClick.y : -1);
    } catch {
      setTimeout(tellGame, 100);
    }
  };

  // The browser's answers to the requests for the raw movements of the mouse
  const buttonRules = globalThis.openblackButtons;
  const lockRequests = buttonRules ? new buttonRules.PointerLockRequests() : null;
  // The options of the request that the browser does now
  let lockOptions = null;
  // The place of the click that took the lock, in the CSS pixels of the game canvas. The game changes it to the pixels
  // of its back buffer.
  let lockClick = null;
  // The game window must listen to the pointer lock before the lock starts, else the window does not know of the lock
  let lockAllowed = false;
  // Gives true when the page must send the request again without options. Without the rules file, the page does not
  // keep the answers of the browser.
  const lockRefused = (options, errorName) => (lockRequests
    ? lockRequests.refused(options, errorName) : Boolean(options) && errorName === 'NotSupportedError');
  const requestLock = (options) => {
    lockOptions = options;
    let request;
    try {
      request = options ? canvas.requestPointerLock(options) : canvas.requestPointerLock();
    } catch (error) {
      // An older browser throws when the options have a value that it does not know
      if (lockRefused(options, 'NotSupportedError')) {
        requestLock(null);
      } else {
        say(`the browser did not lock the pointer: ${error.name}`);
      }
      return;
    }
    if (!request || !request.then) {
      // An older browser gives no promise and does not read the options
      if (lockRequests) {
        lockRequests.noAnswer();
      }
      lockOptions = null;
      return;
    }
    request.then(() => lockRequests && lockRequests.locked(options), (error) => {
      if (lockRefused(options, error.name)) {
        say('the browser has no raw movements: the page asks for the pointer without them');
        requestLock(null);
      } else {
        say(`the browser did not lock the pointer: ${error.name}. Click the game again.`);
      }
    });
  };
  const lockPointer = () => {
    if (!lockAllowed || document.pointerLockElement === canvas) {
      return;
    }
    requestLock(lockRequests ? lockRequests.options() : { unadjustedMovement: true });
  };

  document.addEventListener('pointerlockchange', () => {
    const locked = document.pointerLockElement === canvas;
    tellGame();
    say(locked ? `the game has the pointer (${lockOptions ? 'raw' : 'system'} movements)` : 'the pointer is free');
  });
  document.addEventListener('pointerlockerror', () => say('the browser did not lock the pointer'));

  // A click on the game takes the pointer. The click goes to the game too, as on the desktop.
  canvas.addEventListener('mousedown', (event) => {
    if (document.pointerLockElement !== canvas) {
      const box = canvas.getBoundingClientRect();
      lockClick = { x: Math.max(0, Math.round(event.clientX - box.left)), y: Math.max(0, Math.round(event.clientY - box.top)) };
      lockPointer();
    }
  }, true);
  // The wheel turns no page zoom and no page scroll while it is over the game
  canvas.addEventListener('wheel', (event) => event.preventDefault(), { passive: false });

  // The releases of the mouse buttons. The game holds a button from its press on the game canvas until its release on
  // the page. When the browser gives the release to another window, the page gives the game a release itself:
  // - The page loses the focus (Alt+Tab, a window of the system) or the page goes hidden. The game lets go of all the
  //   buttons.
  // - A movement of the mouse shows a held button as up. The game lets go of that button before it gets the movement.
  // - The browser cancels the pointer, or the capture of the pointer stops while the buttons show as up.
  // Without the pointer lock, the canvas captures the pointer at a press. Thus a release outside the canvas also comes to
  // the canvas. The rules of a drag in the game stay the same: only a lost release changes.
  const heldButtons = buttonRules ? new buttonRules.HeldButtons() : null;
  const giveRelease = (button, reason) => {
    const held = heldButtons.list();
    heldButtons.release(button);
    say(`the page gives the release of button ${button} (${reason})`);
    document.dispatchEvent(new MouseEvent('mouseup', { bubbles: true, button, buttons: buttonRules.buttonsAfterRelease(held, button) }));
  };
  const giveReleases = (buttons, reason) => buttons.forEach((button) => giveRelease(button, reason));
  if (heldButtons) {
    canvas.addEventListener('mousedown', (event) => heldButtons.press(event.button), true);
    document.addEventListener('mouseup', (event) => heldButtons.release(event.button), true);
    window.addEventListener('mousemove', (event) => giveReleases(heldButtons.lostReleases(event.buttons), 'the button is up'), true);
    canvas.addEventListener('pointerdown', (event) => {
      if (document.pointerLockElement === canvas) {
        return;
      }
      try {
        canvas.setPointerCapture(event.pointerId);
      } catch {
        // The browser does not capture a pointer that is not active
      }
    });
    canvas.addEventListener('pointercancel', () => giveReleases(heldButtons.allReleases(), 'the browser cancelled the pointer'));
    // The capture also stops at the last release, and when the pointer lock starts. Only a button that shows as up gets
    // a release.
    canvas.addEventListener('lostpointercapture', (event) => giveReleases(heldButtons.lostReleases(event.buttons), 'the capture stopped'));
    window.addEventListener('blur', () => giveReleases(heldButtons.allReleases(), 'the page lost the focus'));
    document.addEventListener('visibilitychange', () => {
      if (document.visibilityState === 'hidden') {
        giveReleases(heldButtons.allReleases(), 'the page is hidden');
      }
    });
  }

  // Full screen. The game asks for it after a key press. The browser lets the page start the full screen only soon
  // after a press or a click, thus a request that fails waits for the next press or click.
  let fullscreenWanted = false;
  const startFullscreen = () => {
    fullscreenWanted = false;
    if (document.fullscreenElement === game) {
      return;
    }
    game.requestFullscreen({ navigationUI: 'hide' }).catch(() => {
      fullscreenWanted = true;
      say('full screen starts at the next key press or click');
    });
  };
  const requestFullscreen = (fullscreen) => {
    if (fullscreen) {
      startFullscreen();
    } else if (document.fullscreenElement) {
      document.exitFullscreen().catch(() => {});
    }
  };
  const retryFullscreen = () => {
    if (fullscreenWanted) {
      startFullscreen();
    }
  };
  window.addEventListener('keyup', retryFullscreen, true);
  window.addEventListener('mouseup', retryFullscreen, true);

  // The game canvas fills the page, and in full screen it fills the screen (page.css). SDL takes the new size from the
  // canvas at the resize event. In Chromium the keyboard lock gives all the keys to the game: the browser then frees the
  // pointer only when the player holds Escape down, and the game gets a short press.
  document.addEventListener('fullscreenchange', () => {
    if (document.fullscreenElement === game) {
      if (navigator.keyboard && navigator.keyboard.lock) {
        navigator.keyboard.lock().then(() => say('keyboard lock on'), (error) => say(`no keyboard lock: ${error.name}`));
      }
      say(`full screen ${window.innerWidth}x${window.innerHeight}`);
    } else {
      if (navigator.keyboard && navigator.keyboard.unlock) {
        navigator.keyboard.unlock();
      }
      say('full screen off');
    }
    window.dispatchEvent(new Event('resize'));
  });

  // The game draws at the full resolution of the screen: the CSS size of the canvas times the device pixel ratio. The
  // ratio changes when the browser zooms or the window goes to a screen of another scale. Then the page sends a resize
  // event: SDL takes the new ratio from it, and the game draws at the new size.
  const followPixelRatio = () => {
    matchMedia(`(resolution: ${window.devicePixelRatio}dppx)`).addEventListener('change', () => {
      say(`device pixel ratio ${window.devicePixelRatio}`);
      window.dispatchEvent(new Event('resize'));
      followPixelRatio();
    }, { once: true });
  };
  say(`device pixel ratio ${window.devicePixelRatio}`);
  followPixelRatio();

  // While the game has the pointer, the keys of the game do not do the browser's actions, such as Tab to the next
  // button or Alt to the menu. A key that writes a character keeps its action, because the game reads the text of
  // these keys for its text boxes. The browser does its own commands, such as Ctrl+W, before the page can stop them.
  window.addEventListener('keydown', (event) => {
    if (document.pointerLockElement !== canvas) {
      return;
    }
    const writes = event.key.length === 1 && !event.ctrlKey && !event.altKey && !event.metaKey;
    const developerTools = event.key === 'F12' || (event.ctrlKey && event.shiftKey && /^[IJC]$/i.test(event.key));
    if (!writes && !developerTools) {
      event.preventDefault();
    }
  }, true);

  globalThis.openblackInput = {
    allowLock: () => {
      lockAllowed = true;
      say('a click on the game takes the pointer');
    },
    freePointer: () => {
      if (document.pointerLockElement) {
        document.exitPointerLock();
      }
    },
    requestFullscreen,
  };
  tellGame();
}

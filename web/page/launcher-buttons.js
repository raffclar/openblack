// openblack web page: the mouse buttons that the game holds, the releases that the browser did not give, and the
// options of the pointer lock.
//
// The game gets a press and a release of each mouse button from the events of the page. The browser does not always
// give the release: the player can let go of the button in another window after Alt+Tab, or while the page is hidden.
// Then the game holds the button, and the drag of the land or of the hand does not stop. This file keeps the buttons
// that the game holds, and tells which buttons must get a release from the page.
'use strict';

// The game reads the left, the middle and the right button. The other buttons do nothing in the game.
const k_GameButtons = [0, 1, 2];

// The bit of each button in the "buttons" value of a mouse event. The middle and the right button have their bits in
// the other order.
const k_ButtonBits = [1, 4, 2];

// The buttons that the game holds, from the presses and the releases that it got
class HeldButtons {
  constructor() {
    this.held = new Set();
  }

  // A press of a button. Gives true when the game reads this button.
  press(button) {
    if (!k_GameButtons.includes(button)) {
      return false;
    }
    this.held.add(button);
    return true;
  }

  // A release of a button
  release(button) {
    this.held.delete(button);
  }

  // The buttons that the game holds, in the order of their numbers
  list() {
    return [...this.held].sort((a, b) => a - b);
  }

  // The held buttons that the "buttons" value of a mouse event shows as up. Their releases did not come to the page.
  // The value does not change the list: the page gives the releases, and these releases remove the buttons.
  lostReleases(buttons) {
    return this.list().filter((button) => (buttons & k_ButtonBits[button]) === 0);
  }

  // All the held buttons. The page gives their releases when it loses the focus, because the browser then gives the
  // releases to another window.
  allReleases() {
    return this.list();
  }
}

// The "buttons" value of a release of this button, when the other held buttons stay down
function buttonsAfterRelease(held, button) {
  return held.filter((other) => other !== button).reduce((bits, other) => bits | k_ButtonBits[other], 0);
}

// The options of the pointer lock requests. The page asks for the raw movements of the mouse (without the pointer
// speed and the acceleration of the system) where the browser has them.
// - Some browsers do not have the raw movements and refuse such a request with NotSupportedError. Then the page sends
//   a request without the option at once.
// - Firefox lets the page lock the pointer only while the page does the event of the click. The second request comes
//   after that event, thus Firefox can refuse it.
// Thus the page keeps the answer of the browser, and the requests after the first refusal do not ask for the raw
// movements. A click on the game then locks the pointer.
class PointerLockRequests {
  constructor() {
    // True or false after the first answer of the browser. Null until then.
    this.rawMovement = null;
  }

  // The options of the next request. Null when the request must not have options.
  options() {
    return this.rawMovement === false ? null : { unadjustedMovement: true };
  }

  // The browser locked the pointer after a request with these options
  locked(options) {
    if (options) {
      this.rawMovement = true;
    }
  }

  // The browser refused a request with these options. Gives true when the page must send a request without options.
  refused(options, errorName) {
    if (!options || errorName !== 'NotSupportedError') {
      return false;
    }
    this.rawMovement = false;
    return true;
  }

  // The browser gave no promise for a request: the browser is old and does not read the options
  noAnswer() {
    this.rawMovement = false;
  }
}

if (typeof module !== 'undefined' && module.exports) {
  module.exports = { HeldButtons, buttonsAfterRelease, PointerLockRequests, k_ButtonBits, k_GameButtons };
} else {
  globalThis.openblackButtons = { HeldButtons, buttonsAfterRelease, PointerLockRequests };
}

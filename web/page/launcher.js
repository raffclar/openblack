// openblack web page: it gets the user's Black & White folder, checks the install and starts the game.
//
// The page sends nothing to a server. It gets the game data in one of these ways:
// - the game files of the site (launcher-assets.js), for an account with the mark for them, with no folder picker,
// - the folder picker (Chrome, Edge), which reads the install in place and keeps the choice of the folder,
// - a file input or a dropped folder (all browsers, launcher-drop.js), which give local File objects,
// - an optional copy in the private storage of the site (OPFS), for browsers that cannot keep the choice of a folder.
'use strict';

const k_Database = 'openblack';
const k_HandleStore = 'handles';
const k_FolderKey = 'game-folder';
const k_CopyFolder = 'game-copy';
const k_CopyComplete = '.openblack-copy-complete';

// The top folders of the install that the game reads. The page gives no other folder to the game. A network game plays
// a land of the folder "Online Maps".
const k_GameFolders = new Set(['audio', 'data', 'scripts', 'plug ins', 'online maps']);

// The parts of an install that the game needs, without letter case. A name with a slash at the end is a folder.
const k_Needed = [
  'data/allmeshes.g3d', 'data/allanims.anm', 'data/landscape/', 'scripts/land1.txt',
  'audio/dialogue/', 'audio/music/', 'audio/sfx/',
];

const element = (id) => document.getElementById(id);

// The build writes the openblack commit that it comes from into version.txt next to the page: the full git commit hash,
// with "-dirty" when the source tree had changes, or "unknown". The page shows the short hash with a link to the
// commit, and gives the text of the file to the game, which shows it on its loading screen.
const k_VersionFile = 'version.txt';
const k_CommitAddress = 'https://github.com/raffclar/openblack/commit/';
const k_ShortHash = 7;

/** The build version in the text of the version file */
function parseVersion(text) {
  const match = /^([0-9a-f]{40})(-dirty)?$/i.exec((text ?? '').trim());
  if (!match) {
    return { file: text, text: 'unknown', short: 'unknown', address: null };
  }
  const hash = match[1].toLowerCase();
  const dirty = match[2] ? '-dirty' : '';
  return { file: text, text: hash + dirty, short: hash.slice(0, k_ShortHash) + dirty, address: k_CommitAddress + hash };
}

// A build with the developer tools puts developer-tools.txt next to the page. Only then does the page take its
// developer parameters: "args" (more arguments for the game) and "tool-file". The builds that players get do not have
// the file, thus their page ignores these parameters.
const k_DeveloperToolsFile = 'developer-tools.txt';
const developerTools = fetch(k_DeveloperToolsFile, { cache: 'no-cache' })
  .then((response) => response.ok)
  .catch(() => false);

const buildVersion = fetch(k_VersionFile, { cache: 'no-cache' })
  .then((response) => (response.ok ? response.text() : undefined))
  .catch(() => undefined)
  .then(parseVersion);

/** Show the build on the launcher and on the badge that the page shows while the game plays */
function showVersion(version) {
  for (const link of document.querySelectorAll('.build-link')) {
    link.textContent = version.short;
    link.title = `openblack build ${version.text}`;
    if (version.address) {
      link.href = version.address;
    } else {
      link.removeAttribute('href');
    }
  }
}
const logElement = element('log');

// The page keeps the last lines of the game log. It writes them into the log box only while the box is open, and at most
// once in each frame of the page. A change of the box text makes the browser lay out the page again. The page must not
// do that for each line, because the main thread of the page also shows the game's frames.
const k_LogLines = 20000;
const logLines = [];
// The trace of the game files that the game reads, with the page parameter recordAssetTrace (see startAssetTrace)
let assetTrace = null;
let logShown = 0;
let logUpdateDue = false;

function showLog() {
  logUpdateDue = false;
  if (!logElement.parentElement.open) {
    return;
  }
  if (logShown > logLines.length || logElement.textContent.length === 0) {
    logElement.textContent = logLines.join('\n');
  } else if (logShown < logLines.length) {
    logElement.append(logLines.slice(logShown).map((line) => '\n' + line).join(''));
  }
  logShown = logLines.length;
  logElement.scrollTop = logElement.scrollHeight;
}

// The checksum lines of a tool's run (--sim-checksums -), which the page keeps all of, for the cross-play check
const k_ChecksumTag = 'openblack-checksum ';
const checksumLines = [];

// The crash handler of the game writes this line before it writes its report to the private storage
const k_CrashReportTag = 'Crash report written to ';

function log(text) {
  if (text.startsWith(k_ChecksumTag)) {
    checksumLines.push(text.slice(k_ChecksumTag.length));
    return;
  }
  if (text.startsWith(k_CrashReportTag)) {
    gameCrashed(text.slice(k_CrashReportTag.length).split('/').pop());
  }
  logLines.push(text);
  assetTrace?.log(text);
  // The game writes the time of the land load when the land is ready. The page then gets the other files.
  if (siteFiles && !backgroundLandReady && k_AssetPhases[assetPhaseOfLog(text)] === 'land-soon') {
    backgroundLandReady = true;
    startBackgroundFiles();
  }
  prefetchLandOfLog(text);
  followMusicAlignment(text);
  if (logLines.length > 2 * k_LogLines) {
    logLines.splice(0, logLines.length - k_LogLines);
    // The box gets all its text again at the next update
    logShown = logLines.length + 1;
  }
  if (!logUpdateDue && logElement.parentElement.open) {
    logUpdateDue = true;
    requestAnimationFrame(showLog);
  }
}

/** All the lines of the game log that the page keeps, for the test scripts */
globalThis.openblackLogText = () => logLines.join('\n');
/** The checksum lines of the turns from a first line on, and the count of all of them, for the test scripts */
globalThis.openblackChecksums = (from = 0) => ({ count: checksumLines.length, lines: checksumLines.slice(from) });
logElement.parentElement.addEventListener('toggle', showLog);

// ------------------------------------------------------------------------------------------------ diagnostics

// The page writes its own lines for the diagnostics with this tag. The game writes the lines of its connection log with
// the tag "net: " (src/Online/ConnectionLog.h).
const k_PageTag = 'page: ';
const k_NetTag = 'net: ';
/** The most lines of the connection log in the report of "Copy diagnostics" */
const k_DiagnosticLines = 300;
/** The most other lines of the game log at the end of the report, for the context of a crash */
const k_DiagnosticTail = 40;

// What the page found out for the report: the renderer and its adapter, and the size of the canvas
const diagnostics = { renderer: 'not chosen', adapter: 'not known', canvas: 'not known' };

// The error and crash reports to Sentry (launcher-reports.js). The game starts and stops them with the option of the
// player. Until the game starts them, the page sends nothing.
//
// The reports read the build id of the module of the game once, after the page compiled the game.
let wasmBuildId;
const errorReports = new ErrorReports({
  loadSdk: () => loadSentryScript(document),
  logText: () => logLines.join('\n'),
  log: (text) => log(k_PageTag + text),
  buildId: () => {
    const module = wasmBuildId === undefined && globalThis.openblackWasmModule && globalThis.openblackWasmModule();
    if (module) {
      wasmBuildId = wasmModuleInfo(module).buildId || '';
    }
    return wasmBuildId || undefined;
  },
});
globalThis.openblackErrorReports = errorReports;

/** Write a line of the page to the game log, with the tag of the page. The line is also a breadcrumb of the reports. */
function pageLog(text) {
  log(k_PageTag + text);
  errorReports.breadcrumb('page', text);
}
globalThis.openblackPageLog = pageLog;

// The masks of the secrets in the texts of the diagnostics come from maskSecrets in launcher-reports.js

/** The text of the report of "Copy diagnostics": the build, the browser, the renderer and the last lines of the logs */
async function diagnosticsReport() {
  const version = await buildVersion;
  const memory = globalThis.Module && Module.HEAP8 ? `${Math.round(Module.HEAP8.length / (1024 * 1024))} MB` : 'not known';
  const net = logLines.filter((line) => line.includes(k_NetTag) || line.startsWith(k_PageTag)).slice(-k_DiagnosticLines);
  const header = [
    'openblack diagnostics (web)',
    `Time: ${new Date().toISOString()}`,
    `Build: ${version.text}`,
    `Browser: ${navigator.userAgent}`,
    `Renderer: ${diagnostics.renderer}`,
    `Adapter: ${diagnostics.adapter}`,
    `Canvas: ${diagnostics.canvas}`,
    `Page: ${document.visibilityState}, ${document.hasFocus() ? 'with' : 'without'} the focus`,
    `WebAssembly memory: ${memory}`,
    `Cross-origin isolated: ${globalThis.crossOriginIsolated ? 'yes' : 'no'}`,
    '',
    `The last ${net.length} lines of the connection log:`,
    ...net,
    '',
    `The last ${k_DiagnosticTail} lines of the game log:`,
    ...logLines.slice(-k_DiagnosticTail),
  ];
  return maskSecrets(header.join('\n'));
}

/** Put the report of "Copy diagnostics" on the clipboard. When the browser refuses the clipboard, the page gives a file. */
async function copyDiagnostics(button) {
  const report = await diagnosticsReport();
  let copied = false;
  try {
    await navigator.clipboard.writeText(report);
    copied = true;
  } catch (error) {
    // The clipboard needs the focus of the page: an older way works from the press of a button
    const area = document.createElement('textarea');
    area.value = report;
    area.setAttribute('readonly', '');
    area.style.position = 'fixed';
    area.style.opacity = '0';
    document.body.append(area);
    area.select();
    try {
      copied = document.execCommand('copy');
    } catch {
      copied = false;
    }
    area.remove();
  }
  if (!copied) {
    download(`openblack_diagnostics_${fileTime()}.txt`, report);
  }
  pageLog(copied ? `The diagnostics went to the clipboard (${report.length} characters)`
    : 'The browser refused the clipboard: the page gives the diagnostics as a file');
  if (button) {
    const label = button.textContent;
    button.textContent = copied ? 'Copied' : 'Saved as a file';
    setTimeout(() => { button.textContent = label; }, 2000);
  }
}
globalThis.openblackCopyDiagnostics = copyDiagnostics;

/** A button of a message box */
function messageButton(label, action) {
  const button = document.createElement('button');
  button.type = 'button';
  button.textContent = label;
  button.addEventListener('click', (event) => action(event.currentTarget));
  return button;
}

/** Close a message box. The keys go to the game again. */
function closeMessage(box) {
  box.remove();
  const canvas = element('canvas');
  if (document.body.classList.contains('playing') && canvas) {
    canvas.focus();
  }
}

// Escape closes the newest message box that tells of a stop of the game. While the game plays, Escape is a key of the
// game, thus Escape closes only a message of a game that stopped.
window.addEventListener('keydown', (event) => {
  if (event.key !== 'Escape') {
    return;
  }
  const stops = element('messages').querySelectorAll('.message.stop');
  if (stops.length > 0) {
    event.preventDefault();
    event.stopPropagation();
    closeMessage(stops[stops.length - 1]);
  }
}, true);

/**
 * Show a message on the page. The game calls this too, for an error that stops it. Each file gets a download link. The
 * player can close each message. A message of a stop of the game also has the buttons that copy the diagnostics and that
 * load the page again, and Escape closes it.
 */
function showMessage(title, text, files = [], { stop = false } = {}) {
  const box = document.createElement('div');
  box.className = stop ? 'message stop' : 'message';
  box.setAttribute('role', stop ? 'alertdialog' : 'status');
  const heading = document.createElement('strong');
  heading.textContent = title;
  box.append(heading, document.createTextNode(text));
  if (files.length > 0) {
    const list = document.createElement('ul');
    for (const file of files) {
      const link = document.createElement('a');
      link.href = URL.createObjectURL(file);
      link.download = file.name;
      link.textContent = `${file.name} (${new Date(file.lastModified).toLocaleString()})`;
      const item = document.createElement('li');
      item.append(link);
      list.append(item);
    }
    box.append(list);
  }
  const buttons = document.createElement('div');
  buttons.className = 'message-buttons';
  if (stop) {
    buttons.append(messageButton('Copy diagnostics', copyDiagnostics),
      messageButton('Reload the page', () => location.reload()));
  }
  buttons.append(messageButton(stop ? 'Close (Esc)' : 'Close', () => closeMessage(box)));
  box.append(buttons);
  element('messages').append(box);
  console.error(`openblack: ${title}: ${text}`);
}
globalThis.openblackShowMessage = showMessage;

// The end of a normal game run sends the browser to the homepage. A crash keeps its message and stays on the page.
let leftForHome = false;
// A developer run that stops at a game turn of its own choice stays on the page, so that its log shows the end
let staysAtEnd = false;
function leaveForHome(code) {
  if (leftForHome || !exitGoesHome(code, pageCrashKept, staysAtEnd)) {
    return;
  }
  leftForHome = true;
  log('The game ended: the browser goes to the homepage.');
  exitToHome(window);
}
// The game calls this when it ends with no error. The exit code of the program is zero then.
globalThis.openblackExitToHome = () => leaveForHome(0);

/** A debug file that the game wrote outside the Profiles folder (a screenshot, a saved mind) gets a download link */
globalThis.openblackOfferDownload = (name, bytes) => {
  const type = name.toLowerCase().endsWith('.png') ? 'image/png' : 'application/octet-stream';
  showMessage('The game wrote a file', 'Use the link to download it.', [new File([bytes], name, { type })]);
};

/** Give the text to the user as a file to download */
function download(name, text) {
  const link = document.createElement('a');
  link.href = URL.createObjectURL(new Blob([text], { type: 'text/plain' }));
  link.download = name;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 60000);
}

/** The time as the start of a file name, such as 2026-11-03_14-05-09 */
function fileTime(date = new Date()) {
  const two = (value) => String(value).padStart(2, '0');
  return `${date.getFullYear()}-${two(date.getMonth() + 1)}-${two(date.getDate())}_` +
    `${two(date.getHours())}-${two(date.getMinutes())}-${two(date.getSeconds())}`;
}

/** True when the game reads the file at this path, relative to the install folder. */
function isGameFile(path) {
  const parts = path.split('/');
  if (parts.at(-1).startsWith('.openblack')) {
    return false;
  }
  if (parts.length === 1) {
    return !/\.(exe|dll|sys|zip|ico)$/i.test(path);
  }
  return k_GameFolders.has(parts[0].toLowerCase());
}

/** The result of the install check: the missing parts and the version that the marker files show. */
function checkInstall(entries) {
  const paths = new Set(entries.map((entry) => entry.path.toLowerCase()));
  const has = (needed) => needed.endsWith('/')
    ? entries.some((entry) => entry.path.toLowerCase().startsWith(needed))
    : paths.has(needed);
  const missing = k_Needed.filter((needed) => !has(needed));
  const patches = [...paths]
    .map((path) => /^readme-patch-v(\d)(\d+)\.txt$/.exec(path))
    .filter(Boolean)
    .map((match) => `${match[1]}.${match[2]}`)
    .sort();
  let version = 'The version is not known: the install has no patch files.';
  if (paths.has('scripts/infoscriptmultiplayer2.txt')) {
    version = 'The install has patch 1.20 or later.';
  } else if (paths.has('scripts/infoscriptpatch2.txt')) {
    version = 'The install has patch 1.10 or later.';
  }
  if (patches.length > 0) {
    version += ` Its readme files name the patches ${patches.join(', ')}.`;
  }
  return { missing, version };
}

// ------------------------------------------------------------------------------------------------ the folder

/** The files of a folder handle (the folder picker or the copy in OPFS), with their paths relative to the folder. */
async function readHandle(folder, prefix = '', entries = []) {
  for await (const [name, handle] of folder.entries()) {
    const path = prefix + name;
    if (handle.kind === 'directory') {
      if (prefix !== '' || k_GameFolders.has(name.toLowerCase())) {
        await readHandle(handle, path + '/', entries);
      }
    } else if (isGameFile(path)) {
      entries.push({ path, file: await handle.getFile() });
    }
  }
  return entries;
}

/** The files of a file input, without the name of the folder that the user chose. */
function readFileList(files) {
  const entries = [];
  for (const file of files) {
    const path = (file.webkitRelativePath || file.name).split('/').slice(1).join('/');
    if (path !== '' && isGameFile(path)) {
      entries.push({ path, file });
    }
  }
  return entries;
}

// ------------------------------------------------------------------------------------------------ kept choices

function openDatabase() {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open(k_Database, 1);
    request.onupgradeneeded = () => request.result.createObjectStore(k_HandleStore);
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
}

// Write the folder handle to the database, or remove it when the handle is undefined. The page waits until the
// database completes the write, so that a reload at once still gets the choice.
async function keepHandle(handle) {
  try {
    const database = await openDatabase();
    await new Promise((resolve, reject) => {
      const transaction = database.transaction(k_HandleStore, 'readwrite');
      const store = transaction.objectStore(k_HandleStore);
      if (handle) {
        store.put(handle, k_FolderKey);
      } else {
        store.delete(k_FolderKey);
      }
      transaction.oncomplete = () => resolve();
      transaction.onerror = () => reject(transaction.error);
      transaction.onabort = () => reject(transaction.error);
    });
  } catch (error) {
    log(`The page cannot keep the choice of the folder: ${error}`);
  }
}

async function keptHandle() {
  try {
    const database = await openDatabase();
    return await new Promise((resolve) => {
      const request = database.transaction(k_HandleStore).objectStore(k_HandleStore).get(k_FolderKey);
      request.onsuccess = () => resolve(request.result);
      request.onerror = () => resolve(undefined);
    });
  } catch {
    return undefined;
  }
}

async function storageRoot() {
  try {
    return await navigator.storage.getDirectory();
  } catch {
    return undefined;
  }
}

// The game keeps its crash reports in this folder of the private storage of the site (src/Web/WebPlatform.cpp). The
// page also keeps a report there when the game stops on an error of the browser, such as a WebAssembly trap.
const k_CrashFolder = ['openblack', 'crashes'];
const k_CrashReportsShown = 5;
const k_CrashLogLines = 2000;

async function crashFolder(create = false) {
  let folder = await storageRoot();
  try {
    for (const name of k_CrashFolder) {
      folder = folder && await folder.getDirectoryHandle(name, { create });
    }
    return folder;
  } catch {
    return undefined;
  }
}

/** The crash reports that the private storage keeps, the newest first */
async function crashReports() {
  const folder = await crashFolder();
  const reports = [];
  if (!folder) {
    return reports;
  }
  try {
    for await (const [name, handle] of folder.entries()) {
      if (handle.kind === 'file' && name.endsWith('.txt')) {
        reports.push(await handle.getFile());
      }
    }
  } catch (error) {
    log(`The page cannot read the crash reports: ${error}`);
  }
  return reports.sort((a, b) => b.lastModified - a.lastModified).slice(0, k_CrashReportsShown);
}

/**
 * Show the crash reports that the private storage keeps, with links to download them. Gives the count shown. A stop of
 * the game shows them as a message of a stop.
 */
async function showCrashReports(title, text, stop = false) {
  const reports = await crashReports();
  if (reports.length > 0) {
    showMessage(title, text, reports, { stop });
  }
  return reports.length;
}

/** Keep a crash report of the page, with the reason and the last lines of the game log, in the private storage */
async function keepPageCrashReport(reason) {
  const version = await buildVersion;
  const text = [`openblack build ${version.text}`, `The game stopped: ${reason}`, `Browser: ${navigator.userAgent}`, '',
    'The last lines of the game log:', ...logLines.slice(-k_CrashLogLines)].join('\n');
  try {
    const folder = await crashFolder(true);
    const file = await folder.getFileHandle(`${fileTime()}_page.txt`, { create: true });
    const writable = await file.createWritable();
    await writable.write(text);
    await writable.close();
    return true;
  } catch (error) {
    log(`The page cannot keep the crash report in the private storage: ${error}`);
    return false;
  }
}

const k_CrashReportWaits = 40;
const k_CrashReportWaitMs = 250;

// The game crashed and its crash handler writes the report with this name: the page waits until the private storage
// has the report, then shows the reports. The crash handler stops the game without the exit of the page.
async function gameCrashed(name) {
  for (let wait = 0; wait < k_CrashReportWaits; ++wait) {
    const reports = await crashReports();
    if (reports.some((report) => report.name === name)) {
      showMessage('The game stopped after a crash',
        'The browser keeps the crash reports below. The "Save log" button gives the whole game log.', reports,
        { stop: true });
      return;
    }
    await new Promise((resolve) => setTimeout(resolve, k_CrashReportWaitMs));
  }
  showMessage('The game stopped after a crash',
    `The private storage of the browser does not have the report ${name}. The "Save log" button gives the game log.`, [],
    { stop: true });
}

// The time without a game frame, while the page shows its display frames, after which the page tells the player that
// the game does not answer. A load of a land or of a saved world draws its loading screen, so it counts frames too. The
// start-up screens count each frame that they draw, and each display frame that a logo still holds its picture.
const k_GameStallMs = 60000;
const k_GameStallCheckMs = 5000;

/** Tells the player one time when the game thread draws no frame for k_GameStallMs while the page is shown. */
function watchGameFrames(gameFrames, displayFrames) {
  let lastGame = Atomics.load(gameFrames, 0);
  let lastDisplay = Atomics.load(displayFrames, 0);
  let stalledMs = 0;
  const timer = setInterval(() => {
    const game = Atomics.load(gameFrames, 0);
    const display = Atomics.load(displayFrames, 0);
    // A page that is not shown gets no display frames, and the game waits for them: that is not a stop. A read that
    // waits for the site is not a stop either: the map of the game files shows its download.
    const stalled = game === lastGame && display !== lastDisplay && game > 0 && gameFileWaits.size === 0;
    stalledMs = stalled ? stalledMs + k_GameStallCheckMs : 0;
    lastGame = game;
    lastDisplay = display;
    if (stalledMs >= k_GameStallMs && !pageCrashKept) {
      clearInterval(timer);
      log(`The game drew no frame for ${k_GameStallMs / 1000} s: it does not answer.`);
      showMessage('The game does not answer',
        'The game drew no frame for one minute. Load the page again. The "Save log" button gives the game log.');
    }
  }, k_GameStallCheckMs);
}

// The game stopped on an error of the browser: the page keeps one report, then shows the reports
let pageCrashKept = false;
async function gameFailed(reason, error) {
  if (pageCrashKept) {
    return;
  }
  pageCrashKept = true;
  log(`The game stopped on an error: ${reason}`);
  errorReports.pageFailed(reason, error);
  const kept = await keepPageCrashReport(reason);
  if (!kept || (await showCrashReports('The game stopped on an error',
    'The browser keeps the crash reports below. The "Save log" button gives the whole game log.', true)) === 0) {
    showMessage('The game stopped on an error', `${reason} The "Save log" button gives the game log.`, [], { stop: true });
  }
}

// A new worker of a game thread could not load the program from the site. The game code has no error, so the page keeps
// no crash report. It tells the player to load the page again.
function gameThreadNotLoaded() {
  if (pageCrashKept) {
    return;
  }
  pageCrashKept = true;
  log(`The game stopped: ${k_ThreadLoadFailedText}`);
  errorReports.threadLoadFailed();
  showMessage('The game must load again',
    'A game thread could not start, because the browser could not load the files of the game from the site. ' +
    'The site possibly has a new version of the game, or the network stopped. Make sure that the network works, ' +
    'then load the page again.', [], { stop: true });
}

// The name of the copy in the private storage of the site as a source of the game files
const k_CopySource = 'the copy in this browser';

// The hold of this page on the lock of the copy (launcher-copy-lock.js): a promise of the function that lets it go
let copyHold = null;
function letCopyGo() {
  if (copyHold) {
    const hold = copyHold;
    copyHold = null;
    hold.then((letGo) => letGo());
  }
}

/**
 * Chooses the copy in the private storage of the site. While the page uses the copy, it holds the lock of the copy, so
 * that a page in another tab does not write the copy while the game reads it. When a page in another tab writes the
 * copy at this time, the page waits until that copy is complete, and then reads the folder again.
 */
async function useKeptCopy() {
  copyHold ??= holdCopyForReading(globalThis.navigator?.locks);
  await copyHold;
  const copy = await keptCopy();
  if (!copy) {
    letCopyGo();
    showMessage('The copy of the game data is not complete',
      'The copy in this browser is not complete. Choose the folder of the game again.');
    return;
  }
  await choose(await readHandle(copy), k_CopySource);
}

async function keptCopy() {
  const root = await storageRoot();
  if (!root) {
    return undefined;
  }
  try {
    const copy = await root.getDirectoryHandle(k_CopyFolder);
    await copy.getFileHandle(k_CopyComplete);
    return copy;
  } catch {
    return undefined;
  }
}

/**
 * Copy the files into the private storage of the site. A worker does the copy, as only workers write in place. When a
 * page in another tab plays from the copy, the page does not write the copy (launcher-copy-lock.js).
 */
async function copyToStorage(entries) {
  const progress = element('copy-progress');
  progress.hidden = false;
  const copy = await writeCopyAlone(globalThis.navigator?.locks, () => writeCopy(entries, progress));
  if (!copy.written) {
    progress.textContent = 'Another page of the game in this browser uses the copy of the game data, thus this page ' +
      'does not make the copy again. The game reads the folder that you chose.';
    log('The page did not make the copy again: another page of the game uses it.');
    return false;
  }
  return copy.result;
}

function writeCopy(entries, progress) {
  const total = entries.reduce((sum, entry) => sum + entry.file.size, 0);
  return new Promise((resolve) => {
    const worker = new Worker('copy-worker.js');
    worker.onmessage = (event) => {
      if (event.data.bytes !== undefined) {
        progress.textContent = `The page copies the game data into this browser: ${Math.floor(100 * event.data.bytes / total)}%`;
      } else {
        progress.textContent = event.data.error
          ? `The copy failed: ${event.data.error}. The game reads the folder that you chose.`
          : 'The copy of the game data is complete. The next visit can use it.';
        worker.terminate();
        resolve(!event.data.error);
      }
    };
    worker.postMessage({ entries, folder: k_CopyFolder, marker: k_CopyComplete });
  });
}

// ------------------------------------------------------------------------------------------------ the game files of the site

/** The number of bytes as megabytes, for the player */
function megabytes(bytes) {
  return `${Math.round(bytes / (1024 * 1024))} MB`;
}

/**
 * When the site gives the game files to the account, the page keeps them in this browser and chooses them, with no
 * folder picker. Gives false when the site refuses them or the page cannot get them: the player then chooses a folder.
 */
// The choice of the player to get all the game files before the start, which the browser keeps for the next visit
const k_DownloadAllKey = 'openblack.downloadAllGameFiles';

/** True when the player chose to get all the game files before the start. A browser with no storage gives false. */
function wantsAllGameFiles() {
  try {
    return localStorage.getItem(k_DownloadAllKey) === '1';
  } catch {
    return false;
  }
}

function keepAllGameFilesChoice(all) {
  try {
    localStorage.setItem(k_DownloadAllKey, all ? '1' : '0');
  } catch {
    // The browser keeps no storage for the page. The choice is only for this visit.
  }
}

// The store of the game files that the site streams, while the game plays them (see launcher-assets.js)
let siteFiles = null;

// The answer of the browser to the request to keep the private storage of the site. The page asks only one time.
let keptStorage = null;
function keepStorage() {
  if (keptStorage === null) {
    keptStorage = askToKeepStorage(globalThis.navigator?.storage).then((kept) => {
      log(`The browser keeps the game files and the saves when it needs space: ${kept === null ? 'cannot' : kept}`);
      return kept;
    });
  }
  return keptStorage;
}

// ------------------------------------------------------------------------------------------------ the background download

// The choice of the player to get the other game files in the background when the land is ready. It is on by default.
const k_BackgroundFilesKey = 'openblack.backgroundGameFiles';
// The time in milliseconds that the tab is hidden before the background download pauses
const k_BackgroundHiddenMs = 60000;
// True when the land is ready, and when the page put the other files in the background queue in this visit
let backgroundLandReady = false;
let backgroundStarted = false;
// The versions of the alignment music that the game can play now (musicAlignmentsOfLog). The alignment music banks
// of these versions go first in the background queue.
let musicAlignments = [];
// True when the tab was hidden for k_BackgroundHiddenMs or more, and is still hidden
let tabHiddenLong = false;

/** True when the player wants the background download. A browser with no storage gives true, the default. */
function wantsBackgroundFiles() {
  try {
    return localStorage.getItem(k_BackgroundFilesKey) !== '0';
  } catch {
    return true;
  }
}

function keepBackgroundFilesChoice(on) {
  try {
    localStorage.setItem(k_BackgroundFilesKey, on ? '1' : '0');
  } catch {
    // The browser keeps no storage for the page. The choice is only for this visit.
  }
}

/** The free space and the use of the storage of the site, or null when the browser does not tell them */
async function storageEstimate() {
  try {
    return await globalThis.navigator?.storage?.estimate?.() ?? null;
  } catch {
    return null;
  }
}

/**
 * The land is ready, or the player turned the background download on after that: the page puts the other game files in
 * the background queue of the store. The store gets them one at a time, when nothing else waits, while
 * assetBackgroundStop gives no reason to stop. The page queues nothing when the player turned the background download
 * off, or when the browser does not keep the storage, so that the map does not show files that never come.
 */
async function startBackgroundFiles() {
  const box = element('site-files-background');
  if (backgroundStarted || !backgroundLandReady || !siteFiles || !box.checked) {
    return;
  }
  backgroundStarted = true;
  const { store, blockSize } = siteFiles;
  const kept = await keepStorage();
  if (kept !== true) {
    log('The page does not get the other game files in the background: the browser does not keep the storage of ' +
      'the site.');
    return;
  }
  const items = planAssetBackground(store.files, {
    have: (sha256) => store.kept.has(sha256), alignments: musicAlignments,
  });
  const rest = assetItemBytes(store.files, items, blockSize);
  const free = assetFreeSpace(await storageEstimate());
  let shownReason;
  store.backgroundAllowed = () => {
    const reason = assetBackgroundStop({
      enabled: box.checked, kept, saveData: globalThis.navigator?.connection?.saveData === true,
      hidden: tabHiddenLong, full: store.full, free, rest,
    });
    if (reason !== shownReason) {
      shownReason = reason;
      log(reason === null
        ? `The page gets the other ${items.length} game files and blocks in the background (${megabytes(rest)}).`
        : `The page does not get the other game files in the background now: ${reason}.`);
    }
    return reason === null;
  };
  store.background(items);
  store.pump();
}

/**
 * A line of the game log tells that the music changed. When the alignment music of another alignment can play now, the
 * alignment music banks of that alignment go first in the background queue.
 */
function followMusicAlignment(text) {
  const alignments = musicAlignmentsOfLog(text);
  if (alignments === null || alignments.join() === musicAlignments.join()) {
    return;
  }
  musicAlignments = alignments;
  if (backgroundStarted && siteFiles) {
    const { store } = siteFiles;
    store.reorderBackground(planAssetBackground(store.files, {
      have: (sha256) => store.kept.has(sha256), alignments: musicAlignments,
    }));
  }
}

/** Pauses the background download when the tab is hidden for a long time, and continues it when the tab shows again */
function watchTabForBackground() {
  let timer = null;
  document.addEventListener('visibilitychange', () => {
    clearTimeout(timer);
    if (document.hidden) {
      timer = setTimeout(() => {
        tabHiddenLong = true;
      }, k_BackgroundHiddenMs);
    } else {
      tabHiddenLong = false;
      siteFiles?.store.pump();
    }
  });
}

// ------------------------------------------------------------------------------------------------ the map of the game files

// The states of the game files on the map (launcher-map.js), while the page and the game get them from the site
let assetMap = null;
// The time in milliseconds between two checks of the reads of the game that wait for the site
const k_AssetWaitCheckMs = 250;
// True when the page opens the map of the game files over the game while a read waits (watchGameFileWaits). The web
// client only (deviation 296). The small map in the strip above the game also shows the download.
const k_AssetWaitPanel = true;
// The time when the page asked for the program. An earlier answer for the program is the answer to the HEAD request.
let programAsked = Infinity;

/** The size of the program on the site, from the answer to a HEAD request, or 0 when the site does not give it */
async function programSize() {
  try {
    const response = await fetch('openblack.wasm', { method: 'HEAD', credentials: 'same-origin' });
    const size = Number(response.headers.get('Content-Length'));
    return response.ok && Number.isSafeInteger(size) && size > 0 ? size : 0;
  } catch {
    return 0;
  }
}

/** Shows the text of a square of the map, or the help when no square is under the pointer */
function showAssetCell(text) {
  const info = element('asset-map-info');
  if (!text) {
    info.textContent = 'Point at a square, or touch it, to see the part of the game, the file, its size and its state.';
    return;
  }
  const group = document.createElement('strong');
  group.textContent = text.group;
  const title = document.createElement('span');
  title.className = 'asset-map-title';
  title.textContent = text.title;
  info.replaceChildren(group, title, ...text.lines.map((line) => {
    const item = document.createElement('span');
    item.textContent = line;
    return item;
  }));
}

/** Writes the totals of the map in the legend, the figures under the map and the strip above the game */
function showAssetTotals(totals) {
  const set = (id, text) => {
    const target = element(id);
    if (target.textContent !== text) {
      target.textContent = text;
    }
  };
  for (const state of k_AssetMapStates) {
    set(`asset-state-${state}`, formatAssetBytes(totals.bytes[state]));
  }
  set('asset-total-present', `${formatAssetBytes(totals.bytes.present)} of ${formatAssetBytes(totals.total)}`);
  set('asset-total-received', formatAssetBytes(totals.received));
  set('asset-total-wire', formatAssetBytes(totals.wire));
  set('asset-total-remaining', formatAssetBytes(totals.remaining));
  set('asset-total-speed', totals.active > 0 ? `${formatAssetBytes(totals.speed)}/s` : '-');
  set('asset-total-left', totals.remaining === 0 ? 'Nothing waits' : formatAssetTime(totals.secondsLeft));
  set('asset-mini-text', totals.remaining === 0 ? 'Files' : `${formatAssetBytes(totals.remaining)} to get`);
}

/**
 * Shows the map of the game files of the list, and the program when the site gives its size. Gives the model that
 * takes the events of the downloads.
 */
function showAssetMap(index, programBytes) {
  const files = index.files.filter((file) => isGameFile(file.path));
  const extra = programBytes > 0 ? [{ group: 'program', path: 'openblack.wasm', size: programBytes, key: 'program' }] : [];
  const model = new AssetMapModel(buildAssetMap(files, { blockSize: index.blockSize, extra }));
  element('asset-map').hidden = false;
  showAssetCell(null);
  const big = new AssetMapView(element('asset-map-canvas'), model, { onHover: showAssetCell });
  const mini = new AssetMapView(element('asset-mini'), model, { labels: false });
  const program = (name) => name.endsWith('/openblack.wasm');
  watchAssetWire(model, (name) => name.includes('/assets/') || program(name), (entry) => {
    if (program(entry.name) && entry.startTime >= programAsked) {
      model.handle('done', 'program');
    }
  });
  startAssetMapLoop(model, [big, mini], showAssetTotals);
  return model;
}

async function useSiteGameFiles() {
  const fetchFile = (address, options) => fetch(address, options);
  const answer = await fetchAssetIndex(fetchFile);
  // The tiers of the game files give the order of the downloads. With no tiers, the page uses its rules.
  const tiers = answer.granted ? await fetchAssetTiers(fetchFile, log) : null;
  if (!answer.granted) {
    log(`The site gives no game files to this account (status ${answer.status}): ${answer.reason || 'no reason'}.`);
    return false;
  }
  const programBytes = programSize();
  const root = await storageRoot();
  if (!root) {
    log('The site gives the game files, but this browser has no private storage for them.');
    return false;
  }
  // The page asks before it keeps the game files, so that the browser does not remove them when it needs space. When
  // the browser does not promise it, the page tells the player how to keep the files.
  keepStorage().then((kept) => {
    element('site-files-keep').hidden = kept === true;
  });
  element('site-files-intro').hidden = false;
  element('site-files').hidden = false;
  assetMap = showAssetMap(answer.index, await programBytes);
  const progress = element('site-files-progress');
  let shown = '';
  let last = { bytes: 0, files: 0 };
  const show = (state) => {
    last = state;
    const percent = state.totalBytes === 0 ? 100 : Math.floor(100 * state.bytes / state.totalBytes);
    const text = state.totalFiles === 0
      ? 'This browser has all the game files already.'
      : `The page gets the game files from the site: ${percent}% (${megabytes(state.bytes)} of ` +
        `${megabytes(state.totalBytes)}, ${state.files} of ${state.totalFiles} files).`;
    if (text !== shown) {
      shown = text;
      progress.textContent = text;
    }
  };
  log(`The site gives ${answer.index.files.length} game files (${megabytes(answer.index.totalBytes)}).`);
  const allBox = element('site-files-all');
  allBox.checked = wantsAllGameFiles();
  // A player who chooses it after the start of the download gets the other files after the start files
  const getAll = () => siteFiles && allBox.checked && siteFiles.space.free >= siteFiles.space.rest &&
    siteFiles.store.prefetch(siteFiles.store.files.map((_, number) => number));
  allBox.addEventListener('change', () => {
    keepAllGameFilesChoice(allBox.checked);
    getAll();
  });
  const backgroundBox = element('site-files-background');
  backgroundBox.checked = wantsBackgroundFiles();
  backgroundBox.addEventListener('change', () => {
    keepBackgroundFilesChoice(backgroundBox.checked);
    startBackgroundFiles();
    siteFiles?.store.pump();
  });
  const spaceText = element('site-files-space');
  // The browser has no more space during play: the game takes the next files from memory
  const onFull = () => {
    spaceText.textContent = 'This browser has no more space for the game files. The game gets the next files from ' +
      'the site for this visit only, and the next visit downloads them again.';
    spaceText.hidden = false;
  };
  try {
    const { entries, store, blockSize, phases, all, space } = await streamAssets(answer.index, {
      fetchFile, digest: (algorithm, bytes) => crypto.subtle.digest(algorithm, bytes), root,
      wanted: isGameFile, progress: show, all: allBox.checked, startPhases: false, tiers, estimate: storageEstimate,
      share: (number, block, file) => globalThis.Module?.openblackWeb?.shareGameFile?.(number, block, file),
      log, watch: (event, key, detail) => assetMap.handle(event, key, detail), onFull,
    });
    siteFiles = { store, blockSize, phases, tiers, space };
    if (space.free < space.rest) {
      spaceText.textContent = `This browser has ${megabytes(space.free)} of free space for the game files, but the ` +
        `other files need ${megabytes(space.rest)}. The page gets each file only when the game reads it.`;
      spaceText.hidden = false;
    }
    getAll();
    log(`The page downloaded ${last.files} game files and blocks (${megabytes(last.bytes)}). The browser kept the ` +
      'other files.');
    progress.textContent = all
      ? 'This browser has all the game files. The next visit downloads only the files that change.'
      : 'This browser has the game files for the start. The page gets the other files while the game starts and ' +
        'plays, in the order that the game reads them.';
    await choose(entries, 'the site', { copyAllowed: false });
    return true;
  } catch (error) {
    element('site-files-intro').hidden = true;
    element('site-files').hidden = true;
    showMessage('The page cannot get the game files from the site',
      `${error.message || error}. Load the page again to continue the download, or choose your own folder.`);
    return false;
  }
}

// ------------------------------------------------------------------------------------------------ start

let chosen = null;
// The saved games and creatures on the site (launcher-cloud.js)
let cloudSaves = null;

// The game thread draws into an OffscreenCanvas. In the frames of its game loop, the thread gives control back to the
// browser after each frame, and the browser shows the game canvas. While it draws other frames, such as a loading
// screen, it does not give control back, so it sends each frame as an image, and the screen canvas shows it. The game
// canvas stays on top of the screen canvas, and takes the mouse and the keys. Without a picture it is not visible.
let screenContext = null;
function setPresent(present) {
  element('game').classList.toggle('canvas-present', present === 'canvas');
}

function showFrame(frame) {
  shownFrames += 1;
  const screen = element('screen');
  if (screen.width !== frame.width || screen.height !== frame.height) {
    screen.width = frame.width;
    screen.height = frame.height;
  }
  screenContext ??= screen.getContext('bitmaprenderer');
  screenContext.transferFromImageBitmap(frame);
}

async function choose(entries, source, { copyAllowed = source !== k_CopySource } = {}) {
  if (source !== k_CopySource) {
    letCopyGo();
  }
  chosen = entries;
  const check = checkInstall(entries);
  const list = element('check-list');
  list.replaceChildren();
  const line = (text, good) => {
    const item = document.createElement('li');
    item.textContent = text;
    item.className = good ? 'good' : 'bad';
    list.append(item);
  };
  line(`${entries.length} files of the game, from ${source}.`, entries.length > 0);
  for (const missing of check.missing) {
    line(`The folder does not have ${missing}`, false);
  }
  if (check.missing.length === 0) {
    line('The folder has all the parts of the game that the check looks for.', true);
  }
  element('check-version').textContent = check.version;
  element('check').hidden = false;
  setPlayEnabled(false);
  log(`The page has ${entries.length} files from ${source}. Missing: ${check.missing.join(', ') || 'none'}.`);
  if (check.missing.length === 0 && element('keep-copy').checked && copyAllowed) {
    await copyToStorage(entries);
  }
  setPlayEnabled(check.missing.length === 0);
  if (check.missing.length === 0 && new URLSearchParams(location.search).has('autoplay')) {
    start();
  }
  return check.missing.length === 0;
}

// The Play button starts the game as the desktop game starts. The Join Online Game button starts the game at the
// multiplayer front end. The page parameter "multiplayer" shows only the second button.
function setPlayEnabled(enabled) {
  element('play').disabled = !enabled;
  element('play-online').disabled = !enabled;
}

// The game draws with WebGPU, and with WebGL 2 when the browser has no WebGPU. The page asks the browser for a WebGPU
// adapter before the game starts. When it gets none, the game starts with WebGL 2 at once. The page parameter
// "renderer" (webgpu or webgl2) selects the renderer, and a renderer on the game's command line ("args") wins.
/** The adapter of WebGPU in a few words, from the information that the browser gives */
function describeGpuAdapter(adapter) {
  const info = adapter.info || {};
  const part = (value) => value || 'not given';
  return `WebGPU: vendor ${part(info.vendor)}, architecture ${part(info.architecture)}, device ${part(info.device)}, ` +
    `description ${part(info.description)}`;
}

/** The renderer of WebGL 2 in a few words. The browser gives the names of the GPU only with its debug extension. */
function describeWebGl() {
  try {
    const context = document.createElement('canvas').getContext('webgl2');
    if (!context) {
      return 'WebGL 2: no context';
    }
    const debug = context.getExtension('WEBGL_debug_renderer_info');
    const vendor = context.getParameter(debug ? debug.UNMASKED_VENDOR_WEBGL : context.VENDOR);
    const renderer = context.getParameter(debug ? debug.UNMASKED_RENDERER_WEBGL : context.RENDERER);
    const lose = context.getExtension('WEBGL_lose_context');
    if (lose) {
      lose.loseContext();
    }
    return `WebGL 2: vendor ${vendor}, renderer ${renderer}`;
  } catch (error) {
    return `WebGL 2: no information (${error})`;
  }
}

/** Find the adapter of the renderer for the diagnostics, and write it to the log */
async function describeAdapter(backend) {
  if (backend === 'WebGPU' && navigator.gpu) {
    try {
      const adapter = await navigator.gpu.requestAdapter({ powerPreference: 'high-performance' });
      diagnostics.adapter = adapter ? describeGpuAdapter(adapter) : 'WebGPU: no adapter';
    } catch (error) {
      diagnostics.adapter = `WebGPU: the adapter request failed (${error})`;
    }
  } else {
    diagnostics.adapter = describeWebGl();
  }
  pageLog(`Adapter: ${diagnostics.adapter}`);
}

/** Write the size of the game canvas to the log */
function logCanvasSize() {
  const canvas = element('canvas');
  const box = canvas.getBoundingClientRect();
  diagnostics.canvas = `${Math.round(box.width)} x ${Math.round(box.height)} CSS pixels, device pixel ratio ` +
    `${window.devicePixelRatio}, window ${window.innerWidth} x ${window.innerHeight}`;
  pageLog(`Canvas: ${diagnostics.canvas}`);
}

/** The page writes the changes of its size, of its visibility and of its life to the log, for the diagnostics */
function watchPage() {
  logCanvasSize();
  let resizeTimer;
  window.addEventListener('resize', () => {
    clearTimeout(resizeTimer);
    resizeTimer = setTimeout(logCanvasSize, 1000);
  });
  // A hidden tab gets few timers and display frames, thus the game sends no pings and the server can close the socket
  document.addEventListener('visibilitychange', () => pageLog(`The page is ${document.visibilityState}`));
  document.addEventListener('freeze', () => pageLog('The browser froze the page'));
  document.addEventListener('resume', () => pageLog('The browser resumed the page'));
  window.addEventListener('pagehide', () => pageLog('The page goes away'));
}

async function chooseRenderer(parameters, gameArguments) {
  if (gameArguments.some((argument) => argument === '-b' || argument.startsWith('--backend-type'))) {
    return { backend: undefined, reason: 'the game arguments select the renderer' };
  }
  const forced = (parameters.get('renderer') || '').toLowerCase();
  if (forced === 'webgl2' || forced === 'webgl') {
    return { backend: 'OpenGLES', reason: 'the page parameter selects WebGL 2' };
  }
  if (forced === 'webgpu') {
    return { backend: 'WebGPU', reason: 'the page parameter selects WebGPU' };
  }
  if (forced !== '') {
    log(`The page does not know the renderer "${forced}". Use webgpu or webgl2.`);
  }
  if (!navigator.gpu) {
    return { backend: 'OpenGLES', reason: 'the browser has no WebGPU' };
  }
  try {
    if (await navigator.gpu.requestAdapter({ powerPreference: 'high-performance' })) {
      return { backend: 'WebGPU', reason: 'the browser gives a WebGPU adapter' };
    }
  } catch (error) {
    log(`The WebGPU adapter request failed: ${error}`);
  }
  return { backend: 'OpenGLES', reason: 'the browser gives no WebGPU adapter' };
}

// A test script can give the game more files: each page parameter "tool-file" names a file on the page's own server.
// The game reads it at /game/tool-files/<name>, beside the game folder. For example the commands of a tool's run.
async function addToolFiles(parameters) {
  for (const name of parameters.getAll('tool-file')) {
    if (!/^[\w.-]+$/.test(name)) {
      log(`The page does not take the tool file "${name}": use letters, digits, ".", "-" and "_" only.`);
      continue;
    }
    const response = await fetch(name, { cache: 'no-store' });
    if (!response.ok) {
      log(`The page cannot get the tool file ${name}: ${response.status}`);
      continue;
    }
    const file = new File([await response.blob()], name);
    chosen = chosen.filter((entry) => entry.path !== `tool-files/${name}`);
    chosen.push({ file, path: `tool-files/${name}` });
    log(`The game gets the tool file ${name} at /game/tool-files/${name} (${file.size} bytes).`);
  }
}

/**
 * The folder for the game threads: the files of the chosen folder, or the files and the blocks that the page has of the
 * files that the site streams, with an empty place for each file that it does not have yet.
 */
function gameFolder(list) {
  if (!siteFiles) {
    return { list, files: chosen.map((entry) => entry.file) };
  }
  const { store, blockSize } = siteFiles;
  const inStore = (number) => number < store.files.length && chosen[number].path === store.files[number].path;
  return {
    list,
    blockSize,
    files: chosen.map((entry, number) => (inStore(number) ? store.fileOf(number) : entry.file)),
    blocks: chosen.map((entry, number) => (inStore(number) && store.files[number].blocks ? store.blocksOf(number) : null)),
  };
}

// The game files that a game thread read and the page got from the site, for the log
const obtainedGameFiles = new Set();

/**
 * Starts the trace of the game files that the game reads (launcher-asset-trace.js), for the tool
 * tools/web-asset-tiers. The value of the page parameter recordAssetTrace is the name of the scenario.
 * Nothing starts with no parameter. A button over the game saves the trace as a JSON file, and
 * globalThis.openblackAssetTrace.text() gives its text to a test tool.
 */
function startAssetTrace(parameters, files, version) {
  if (!parameters.has('recordAssetTrace')) {
    return undefined;
  }
  const scenario = parameters.get('recordAssetTrace') || 'unnamed';
  assetTrace = new AssetTraceRecorder(files, () => performance.now());
  const text = () => `${JSON.stringify(assetTrace.trace({ scenario, build: version?.text ?? '' }), null, 1)}\n`;
  const save = () => download(`asset-trace_${scenario}_${fileTime()}.json`, text());
  globalThis.openblackAssetTrace = { text, save, reads: () => assetTrace.reads.length, phase: () => assetTrace.phase };
  const button = document.createElement('button');
  button.type = 'button';
  button.textContent = 'Save the asset trace';
  button.id = 'asset-trace-save';
  Object.assign(button.style, { position: 'fixed', right: '16px', bottom: '16px', zIndex: '10' });
  button.addEventListener('click', (event) => {
    save();
    // The keys go to the game again, not to the button
    event.currentTarget.blur();
  });
  document.body.append(button);
  log(`The page records the trace of the game files for the scenario ${scenario}.`);
  return (file, offset, length) => assetTrace.read(file, offset, length);
}
// The reads of the game threads that wait for the site now, each with its start time and if it can stop the screen
const gameFileWaits = new Set();
// The number of frames that the game sent to the page as images, as its loading screens do
let shownFrames = 0;
// True while the page opened the map of the game files over the game for a read that waits
let assetPanelForWait = false;
// True when the player opened or closed the map while reads wait. The page then does not change the map until the
// waits end.
let assetPanelDismissed = false;
// Starts the phases of the start when the game runs (startAssetPhases)
let beginAssetPhases = () => {};
// The longest time in milliseconds from the start of the game to the downloads of its phases
const k_AssetPhasesLatestMs = 30000;

// The lower-case names of the lands and the maps whose files the page got for later in this visit (prefetchLandOfLog)
const prefetchedLands = new Set();

/**
 * The game starts to load a land or a map: the page gets the files that the tiers give for it, for later. The game
 * makes some maps, such as the map for 32 gods, and reads no file of such a map. Thus only the game log tells the page
 * which map loads.
 */
function prefetchLandOfLog(text) {
  const land = assetLandOfLog(text);
  if (land === null || !siteFiles?.tiers || prefetchedLands.has(land)) {
    return;
  }
  prefetchedLands.add(land);
  const { store, tiers } = siteFiles;
  store.prefetch(planAssetPrefetch(store.files, { land, have: (sha256) => store.kept.has(sha256), tiers }));
}

/**
 * A game thread reads bytes of a game file that the page does not have. The page gets them first, then the files that
 * the game will probably read next.
 */
async function obtainGameFile(number, offset, length) {
  const { store, tiers } = siteFiles;
  const file = store.files[number];
  if (!obtainedGameFiles.has(number)) {
    obtainedGameFiles.add(number);
    log(`The game reads ${file.path}, which the page gets from the site now.`);
  }
  beginAssetPhases();
  const wait = { since: performance.now(), holdsScreen: assetWaitHoldsScreen(file.path) };
  gameFileWaits.add(wait);
  try {
    await store.obtain(number, offset, length);
  } finally {
    gameFileWaits.delete(wait);
  }
  store.prefetch(planAssetPrefetch(store.files, { path: file.path, have: (sha256) => store.kept.has(sha256), tiers }));
}

/**
 * Starts the downloads of the phases of the start when the program of the game and its threads are ready, or at the
 * first read of the game that waits. Thus the program and the scripts of the game threads do not share the network with
 * the phases. A time limit starts them in any case.
 */
function startAssetPhases(files) {
  let started = false;
  beginAssetPhases = () => {
    if (!started) {
      started = true;
      files.store.queuePhases(files.phases);
    }
  };
  setTimeout(() => beginAssetPhases(), k_AssetPhasesLatestMs);
}

/** Opens or closes the map of the game files over the game */
function setAssetPanel(open) {
  document.body.classList.toggle('assets-open', open);
  element('assets-toggle').setAttribute('aria-expanded', String(open));
}

/**
 * While a read of the game waits for the site and the screen has no new frame, the game cannot draw its loading
 * screen. The page then shows the map of the game files over the game, and closes it again when the read ends or the
 * screen moves. A map that the player opened stays open.
 */
function watchGameFileWaits(gameFrames) {
  let lastFrames = -1;
  let stillSince = performance.now();
  setInterval(() => {
    const now = performance.now();
    const frames = Atomics.load(gameFrames, 0) + shownFrames;
    if (frames !== lastFrames) {
      lastFrames = frames;
      stillSince = now;
    }
    const oldest = Math.min(...[...gameFileWaits].filter((wait) => wait.holdsScreen).map((wait) => wait.since));
    const change = assetWaitPanelChange({
      open: document.body.classList.contains('assets-open'), forWait: assetPanelForWait,
      dismissed: assetPanelDismissed, waitedMs: now - oldest, stillMs: now - stillSince,
    });
    if (oldest === Infinity) {
      assetPanelDismissed = false;
    }
    if (change === 'open') {
      assetPanelForWait = true;
      setAssetPanel(true);
      log('A read of the game waits for the site: the page shows the map of the game files.');
    } else if (change === 'close') {
      assetPanelForWait = false;
      setAssetPanel(false);
      log('The read of the game has its bytes: the page closes the map of the game files.');
    }
  }, k_AssetWaitCheckMs);
}

async function start(online = false) {
  if (!chosen) {
    return;
  }
  // The page finds JSPI by its feature, not by the name of the browser
  if (typeof WebAssembly.Suspending !== 'function') {
    showMessage('The page cannot start the game',
      'This browser does not have JSPI (WebAssembly JavaScript Promise Integration), which the game needs. ' +
      'Use a browser with JSPI support. For Safari, use version 27 or later.');
    return;
  }
  setPlayEnabled(false);
  // The saved games and creatures from the site come back before the game starts, because the game reads its
  // profiles at the start. Then the game owns the Profiles folder, and the page only reads it.
  await waitForCloudRestore(cloudSaves);
  const storage = (await storageRoot()) !== undefined;
  if (storage) {
    // Ask the browser to keep the saves when it needs space
    keepStorage();
  }
  const parameters = new URLSearchParams(location.search);
  const developer = await developerTools;
  if (developer) {
    await addToolFiles(parameters);
    // A developer run can give its reports another environment, such as "lane-test", so that the tests do not mix
    // with the reports of the players
    if (parameters.get('sentry-environment')) {
      errorReports.environment = parameters.get('sentry-environment');
    }
  } else if (parameters.has('args') || parameters.has('tool-file')) {
    log('This build has no developer tools: the page ignores the parameters "args" and "tool-file".');
  }
  const list = chosen.map((entry, index) => `${index}\t${entry.size ?? entry.file.size}\t${entry.path}`).join('\n');
  // The page takes the arguments of a player from a list (launcher-arguments.js), and "args" in a developer build.
  // With no profile, the multiplayer front end asks for the new player's name first.
  const gameArguments = playerArguments(parameters, developer, online);
  staysAtEnd = developer && stopsAtChosenTurn(gameArguments);
  const renderer = await chooseRenderer(parameters, gameArguments);
  if (renderer.backend) {
    gameArguments.push('--backend-type', renderer.backend);
  }
  log(`The game gets the arguments: ${gameArguments.join(' ') || '(none)'}`);
  diagnostics.renderer = `${renderer.backend === 'OpenGLES' ? 'WebGL 2' : renderer.backend ?? 'from the game arguments'}, ` +
    `because ${renderer.reason}`;
  log(`Renderer: ${diagnostics.renderer}.`);
  describeAdapter(renderer.backend);
  const version = await buildVersion;
  const noteGameRead = startAssetTrace(parameters,
    chosen.map((entry) => ({ path: entry.path, size: entry.size ?? entry.file.size })), version);
  // The page stays at the end of a run that records the trace of the game files, so that the trace is not lost
  staysAtEnd ||= Boolean(noteGameRead);
  element('chooser').hidden = true;
  element('game').hidden = false;
  element('build-badge').hidden = false;
  if (assetMap) {
    // While the game plays, the map is a panel over the game, which the small map in the strip opens and closes
    document.body.append(element('asset-map'));
    element('assets-toggle').hidden = false;
  }
  document.body.classList.add('playing');
  watchPage();
  const canvas = element('canvas');
  canvas.addEventListener('contextmenu', (event) => event.preventDefault());
  // SDL takes the size of a window that the player can change from the size of the canvas on the page. The canvas fills
  // the page (page.css). A size on the command line gives the canvas that fixed size, for the tests.
  const size = (short, long) => {
    const at = gameArguments.findIndex((argument) => argument === short || argument === long);
    return at >= 0 && at + 1 < gameArguments.length ? Number(gameArguments[at + 1]) : undefined;
  };
  const width = size('-W', '--width');
  const height = size('-H', '--height');
  if (width && height) {
    canvas.style.width = `${width}px`;
    canvas.style.height = `${height}px`;
  }
  // The Join Online Game button over the game asks the game for the multiplayer front end. The game takes the request
  // at its next frame, also while a cut scene has the cinema bars in.
  const requests = new Int32Array(new SharedArrayBuffer(Int32Array.BYTES_PER_ELEMENT));
  element('join-online').addEventListener('click', (event) => {
    Atomics.store(requests, 0, 1);
    log('Join Online Game: the page asks the game for the multiplayer front end.');
    // The keys go to the game again, not to the button
    event.currentTarget.blur();
  });
  // The game thread starts each frame at a display frame of the page. The page counts its display frames in a shared
  // array and wakes the threads that wait for the count to change. The display frames of a worker thread do not always
  // follow the display (see the frame wait of the web platform code).
  const displayFrames = new Int32Array(new SharedArrayBuffer(Int32Array.BYTES_PER_ELEMENT));
  const countDisplayFrame = () => {
    Atomics.add(displayFrames, 0, 1);
    Atomics.notify(displayFrames, 0);
    requestAnimationFrame(countDisplayFrame);
  };
  requestAnimationFrame(countDisplayFrame);
  // A hidden tab gets no display frames. While the tab is hidden, a worker counts the display frames, and the game
  // draws nothing (deviation 305). The game threads read the shared value pageHidden: 1 while the tab is hidden.
  const pageHidden = new Int32Array(new SharedArrayBuffer(Int32Array.BYTES_PER_ELEMENT));
  const frameClock = new Worker('frame-clock-worker.js');
  const tellVisibility = () => {
    const hidden = document.visibilityState === 'hidden';
    Atomics.store(pageHidden, 0, hidden ? 1 : 0);
    frameClock.postMessage({ displayFrames, hidden });
  };
  document.addEventListener('visibilitychange', tellVisibility);
  tellVisibility();
  // The game thread counts its frames in a shared array. A game that draws no frame for a long time while the page
  // shows its display frames does not answer. The page then tells the player, so that the page does not only stop.
  const gameFrames = new Int32Array(new SharedArrayBuffer(Int32Array.BYTES_PER_ELEMENT));
  watchGameFrames(gameFrames, displayFrames);
  globalThis.Module = {
    canvas,
    arguments: gameArguments,
    print: log,
    printErr: log,
    onRuntimeInitialized: () => beginAssetPhases(),
    openblackWeb: {
      folder: gameFolder(list), storage, version: version.file, showFrame, setPresent, requests, displayFrames, gameFrames,
      pageHidden, obtainGameFile: siteFiles ? obtainGameFile : undefined, noteGameRead,
    },
    onExit: (code) => {
      log(`The game stopped with the code ${code}.`);
      leaveForHome(code);
    },
    onAbort: (reason) => gameFailed(String(reason), reason),
  };
  // An error on a game thread that the game does not catch, such as a WebAssembly trap, comes to the page as an error.
  // The page ignores the error of the size watch of the browser, which is harmless.
  window.addEventListener('error', (event) => {
    // A game thread error comes as an error event, which has the message of the error. A worker that cannot load the
    // program gives an event with no message. This occurs when the game starts a new thread and the browser cannot get
    // the files of the game, for example after the network stopped or after a new version of the site.
    if (isThreadLoadFailure(event.error)) {
      gameThreadNotLoaded();
      return;
    }
    const reason = (event.error && event.error.message) || event.message || String(event.error);
    if (!reason.includes('ResizeObserver')) {
      gameFailed(reason, event.error);
    }
  });
  // A promise of the page that failed with no code to take the error does not stop the game. It goes to the reports
  // as an error.
  window.addEventListener('unhandledrejection', (event) => {
    errorReports.pageError(event.reason);
  });
  const script = document.createElement('script');
  script.src = 'openblack.js';
  document.body.append(script);
  if (assetMap) {
    programAsked = performance.now();
    assetMap.handle('queued', 'program', 'now');
    assetMap.handle('started', 'program');
  }
  if (siteFiles && assetMap && k_AssetWaitPanel) {
    watchGameFileWaits(gameFrames);
  }
  if (siteFiles && siteFiles.phases) {
    startAssetPhases(siteFiles);
  }
  if (siteFiles) {
    watchTabForBackground();
  }
}

async function main() {
  buildVersion.then((version) => {
    showVersion(version);
    log(`openblack build ${version.text}`);
  });
  // While the game plays, the log is a panel over the game, which the badge opens and closes
  // The whole game log as a file, for a bug report
  element('log-save').addEventListener('click', (event) => {
    download(`openblack_log_${fileTime()}.txt`, logLines.join('\n'));
    // The keys go to the game again, not to the button
    event.currentTarget.blur();
  });
  // The report of the connection log for a bug report, also while the game plays
  element('copy-diagnostics').addEventListener('click', (event) => {
    const button = event.currentTarget;
    copyDiagnostics(button);
    // The keys go to the game again, not to the button
    button.blur();
  });
  element('assets-toggle').addEventListener('click', (event) => {
    // A map that the player opens or closes stays so
    assetPanelForWait = false;
    assetPanelDismissed = gameFileWaits.size > 0;
    const open = document.body.classList.toggle('assets-open');
    event.currentTarget.setAttribute('aria-expanded', String(open));
    // The keys go to the game again, not to the button
    event.currentTarget.blur();
  });
  element('log-toggle').addEventListener('click', (event) => {
    const open = document.body.classList.toggle('log-open');
    logElement.parentElement.open = open;
    // The keys go to the game again, not to the button
    event.currentTarget.blur();
  });

  if (!globalThis.crossOriginIsolated) {
    showMessage('The page cannot start the game',
      'The site does not send the headers that the game threads need (COOP and COEP).');
  }

  const pick = element('pick-folder');
  if ('showDirectoryPicker' in globalThis) {
    const again = element('use-last-folder');
    // The folder that the page keeps for the next visit
    let kept = await keptHandle();
    const showKept = () => {
      again.hidden = !kept;
      if (kept) {
        again.textContent = `Use the folder ${kept.name} again`;
      }
    };
    // The page keeps a folder only when the folder has all the parts of the game. Thus the next visit does not show
    // a wrong folder, and a wrong choice does not remove the last correct folder.
    const useFolder = async (folder) => {
      if (await choose(await readHandle(folder), `the folder ${folder.name}`)) {
        kept = folder;
        await keepHandle(folder);
        showKept();
      }
    };
    pick.addEventListener('click', async () => {
      try {
        await useFolder(await showDirectoryPicker({ id: 'black-and-white', mode: 'read' }));
      } catch (error) {
        if (error.name !== 'AbortError') {
          showMessage('The page cannot read the folder', String(error));
        }
      }
    });
    again.addEventListener('click', async () => {
      try {
        // The browser asks the player only when the permission of the last visit has stopped
        if ((await kept.requestPermission({ mode: 'read' })) !== 'granted') {
          showMessage('No permission', 'The browser did not give the page permission to read the folder.');
          return;
        }
        await useFolder(kept);
      } catch (error) {
        if (error.name === 'NotFoundError') {
          // The player moved or deleted the folder after the last visit
          showMessage('The folder is not there',
            `The page cannot find the folder ${kept.name}. Choose the folder again.`);
          kept = undefined;
          await keepHandle(undefined);
          showKept();
        } else {
          showMessage('The page cannot read the folder', String(error));
        }
      }
    });
    showKept();
  } else {
    pick.addEventListener('click', () => element('folder-input').click());
  }

  element('folder-input').addEventListener('change', (event) =>
    choose(readFileList(event.target.files), 'the file dialog'));

  const drop = element('drop-zone');
  listenForDrops(globalThis, drop, async (dropped) => {
    if (dropped.length === 0) {
      showMessage('The page cannot read the drop', 'Drop the Black & White folder, or the folders of the install.');
      return;
    }
    try {
      await choose(await readDroppedEntries(dropped, isGameFile, k_GameFolders), 'the dropped folder');
    } catch (error) {
      showMessage('The page cannot read the dropped folder', String(error));
    }
  });

  showCrashReports('Crash reports', 'The browser keeps these crash reports of earlier games.');

  if (await storageRoot()) {
    cloudSaves = startCloudSaves({ log });
  }

  if (await keptCopy()) {
    const useCopy = element('use-copy');
    useCopy.hidden = false;
    useCopy.addEventListener('click', useKeptCopy);
  }
  if (!(await storageRoot())) {
    element('keep-copy-label').hidden = true;
  }

  element('play').addEventListener('click', () => start(false));
  element('play-online').addEventListener('click', () => start(true));
  if (parameterIsOn(new URLSearchParams(location.search), 'multiplayer')) {
    element('play').hidden = true;
  }

  // An account with the mark for the game files gets them from the site. The other players choose their own folder.
  if (!(await useSiteGameFiles())) {
    for (const id of ['own-install-intro', 'own-install-privacy', 'sources']) {
      element(id).hidden = false;
    }
  }
}

main();

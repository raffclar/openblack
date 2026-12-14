// openblack web page: a folder that the user drops on the page. All the browsers give the dropped items as file system
// entries (webkitGetAsEntry), also Firefox and Safari.
//
// The user can drop the install folder, or the parts of the install folder (its folders and its files) that the user
// selects in the file manager. The page gets the paths relative to the install folder in the two cases.
'use strict';

// The file system entries of the dropped items. Call this function in the drop event, before the first wait: after
// the event, the list of the dropped items is empty.
function droppedEntries(dataTransfer) {
  if (!dataTransfer || !dataTransfer.items) {
    return [];
  }
  return [...dataTransfer.items]
    .filter((item) => item.kind === 'file' && typeof item.webkitGetAsEntry === 'function')
    .map((item) => item.webkitGetAsEntry())
    .filter(Boolean);
}

// True when the dropped entries are one folder and nothing more. Then that folder is the install folder. In the other
// cases, the dropped entries are the contents of the install folder.
function dropIsOneFolder(entries) {
  return entries.length === 1 && entries[0].isDirectory;
}

// All the entries of a folder. A browser gives the entries in parts (Chrome gives 100 at a time), and an empty part
// is the end.
async function folderEntries(folder) {
  const reader = folder.createReader();
  const all = [];
  for (;;) {
    const part = await new Promise((resolve, reject) => reader.readEntries(resolve, reject));
    if (part.length === 0) {
      return all;
    }
    all.push(...part);
  }
}

// Adds the game files of the entries to the list, with their paths relative to the install folder. The prefix is the
// path of the folder of the entries. At the top of the install, the page reads only the folders that the game reads.
async function readDroppedTree(entries, prefix, isGameFile, gameFolders, files) {
  for (const entry of entries) {
    const path = prefix + entry.name;
    if (entry.isDirectory) {
      if (prefix !== '' || gameFolders.has(entry.name.toLowerCase())) {
        await readDroppedTree(await folderEntries(entry), path + '/', isGameFile, gameFolders, files);
      }
    } else if (entry.isFile && isGameFile(path)) {
      files.push({ path, file: await new Promise((resolve, reject) => entry.file(resolve, reject)) });
    }
  }
  return files;
}

// The game files of the dropped entries, as a list of { path, file }. The path is relative to the install folder.
async function readDroppedEntries(entries, isGameFile, gameFolders) {
  const top = dropIsOneFolder(entries) ? await folderEntries(entries[0]) : entries;
  return readDroppedTree(top, '', isGameFile, gameFolders, []);
}

// Makes the drop zone take the dropped items, and gives them to onDrop. A drop out of the drop zone does nothing: if
// not, the browser opens the dropped item in place of the page.
function listenForDrops(win, zone, onDrop) {
  const inZone = (event) => zone.contains(event.target);
  for (const type of ['dragover', 'drop']) {
    win.addEventListener(type, (event) => {
      if (!inZone(event)) {
        event.preventDefault();
        if (event.dataTransfer) {
          event.dataTransfer.dropEffect = 'none';
        }
      }
    });
  }
  zone.addEventListener('dragover', (event) => {
    event.preventDefault();
    if (event.dataTransfer) {
      event.dataTransfer.dropEffect = 'copy';
    }
    zone.classList.add('active');
  });
  zone.addEventListener('dragleave', () => zone.classList.remove('active'));
  zone.addEventListener('drop', (event) => {
    event.preventDefault();
    zone.classList.remove('active');
    onDrop(droppedEntries(event.dataTransfer));
  });
}

if (typeof module !== 'undefined') {
  module.exports = { droppedEntries, dropIsOneFolder, folderEntries, readDroppedEntries, listenForDrops };
}

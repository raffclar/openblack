// ******************************************************************************
// Copyright (c) 2018-2026 openblack developers
//
// For a complete list of all authors, please refer to contributors.md
// Interested in contributing? Visit https://github.com/openblack/openblack
//
// openblack is licensed under the GNU General Public License version 3.
// ******************************************************************************
// Test page: compiles each WGSL shader of shaders.json (made by wgsl-shaders.py) on the WebGPU device of this browser,
// and writes one line for each shader: "ok <name>" or "FAIL <name>: <the messages of the compiler>". The last line is
// "DONE <count> shaders, <count> fail". A test script reads the lines as it reads the game log of the game page.
'use strict';

const lines = [];
globalThis.openblackLogText = () => lines.join('\n');

async function compileAll() {
  const shaders = await (await fetch('shaders.json')).json();
  const adapter = await navigator.gpu.requestAdapter();
  const device = await adapter.requestDevice();
  device.addEventListener('uncapturederror', (event) => lines.push(`UNCAPTURED ${event.error.message}`));
  let count = 0;
  let failed = 0;
  for (const [name, code] of Object.entries(shaders)) {
    count += 1;
    device.pushErrorScope('validation');
    const module = device.createShaderModule({ code, label: name });
    const info = await module.getCompilationInfo();
    const error = await device.popErrorScope();
    const errors = info.messages.filter((message) => message.type === 'error');
    if (errors.length > 0 || error) {
      failed += 1;
      const text = errors.map((message) => `${message.lineNum}:${message.linePos} ${message.message}`).join(' / ');
      lines.push(`FAIL ${name}: ${text} ${error ? error.message : ''}`);
    } else {
      lines.push(`ok ${name}`);
    }
  }
  lines.push(`DONE ${count} shaders, ${failed} fail`);
}

compileAll().catch((error) => lines.push(`DONE with an error: ${error}`));

// Runs a wasm module that primec emitted (the WASI profile: it exports `main` and `memory`, no `_start`) under node's
// WASI host and exits with the program's exit code; scripts/checks/differential_opt_check.py --wasm uses it where
// wasmtime is absent. Usage: node run_wasm_node.js <module.wasm>
const { WASI } = require('node:wasi');
const fs = require('fs');

// The programs open files by the absolute paths their tests build, but WASI paths are relative to a preopened
// directory. Node's WASI host (uvwasi) given an absolute path in a path_open call faults with SIGTRAP in about one run
// in three (reproduced with a module that only supplies its memory, at node v24.2.0 and with any preopen), so an
// absolute path goes to the preopen of `/` as the path without its leading slashes, which is what a WASI libc does.
const RootFd = 4;  // preopens are numbered from 3 in object order: '.' is 3, '/' is 4

function relativeToRoot(imports, getMemory) {
  const pathOpen = imports.wasi_snapshot_preview1.path_open;
  imports.wasi_snapshot_preview1.path_open = (fd, dirflags, pathPtr, pathLen, ...rest) => {
    const bytes = new Uint8Array(getMemory().buffer, pathPtr, pathLen);
    if (pathLen > 0 && bytes[0] === 0x2f) {
      let skip = 0;
      while (skip < pathLen && bytes[skip] === 0x2f) {
        skip++;
      }
      return pathOpen(RootFd, dirflags, pathPtr + skip, pathLen - skip, ...rest);
    }
    return pathOpen(fd, dirflags, pathPtr, pathLen, ...rest);
  };
  return imports;
}

(async () => {
  const wasi = new WASI({ version: 'preview1', args: ['program'], env: {}, preopens: { '.': '.', '/': '/' },
                          returnOnExit: true });
  const module = await WebAssembly.compile(fs.readFileSync(process.argv[2]));
  let memory = null;
  const imports = relativeToRoot(wasi.getImportObject(), () => memory);
  const instance = await WebAssembly.instantiate(module, imports);
  memory = instance.exports.memory;
  let code;
  if (instance.exports._start) {
    code = wasi.start(instance);
  } else {
    if (instance.exports.memory) {
      wasi.initialize(instance);  // a module that never touches memory exports none and calls no WASI function
    }
    code = instance.exports.main();
  }
  process.exit(Number(code) & 0xff);
})().catch((error) => {
  process.stderr.write('wasm trap: ' + error.message + '\n');
  process.exit(134);
});

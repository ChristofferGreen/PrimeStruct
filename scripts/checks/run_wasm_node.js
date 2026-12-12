// Runs a wasm module that primec emitted (the WASI profile: it exports `main` and `memory`, no `_start`) under node's
// WASI host and exits with the program's exit code; scripts/checks/differential_opt_check.py --wasm uses it where
// wasmtime is absent. Usage: node run_wasm_node.js <module.wasm>
const { WASI } = require('node:wasi');
const fs = require('fs');

(async () => {
  const wasi = new WASI({ version: 'preview1', args: ['program'], env: {}, preopens: { '.': '.' }, returnOnExit: true });
  const module = await WebAssembly.compile(fs.readFileSync(process.argv[2]));
  const instance = await WebAssembly.instantiate(module, wasi.getImportObject());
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

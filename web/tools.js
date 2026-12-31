// The compiler in a worker of its own: GCC and binutils, built for the browser (web/src/toolchain.sh). One call, one program: { tool, args, files, out } gives the file it makes.
onmessage = async ({ data: { tool, args, files, out } }) => {
  const said = [];
  try {
    const r = await fetch(`toolchain/${tool}.wasm.gz`); if (!r.ok) throw Error(`the compiler could not be loaded (${r.status})`);
    let b = new Uint8Array(await r.arrayBuffer());
    if (b[0] === 0x1F) b = new Uint8Array(await new Response(new Blob([b]).stream().pipeThrough(new DecompressionStream("gzip"))).arrayBuffer());      // some servers unpack it themselves
    importScripts(`toolchain/${tool}.js`);
    const at = URL.createObjectURL(new Blob([b], { type: "application/wasm" })); b = undefined;
    const m = await Tool({ locateFile: () => at, noInitialRun: true, print: t => said.push(t), printErr: t => said.push(t) });
    m.FS.mkdirTree("/work/gen"); m.FS.chdir("/work");
    for (const [n, d] of Object.entries(files)) { m.FS.mkdirTree("/work/" + n.split("/").slice(0, -1).join("/")); m.FS.writeFile("/work/" + n, d); }
    const code = m.callMain(args); if (code) throw Error(`${tool} stopped with ${code}`);
    postMessage({ value: m.FS.readFile("/work/" + out) });
  } catch (e) { postMessage({ error: `${tool}: ${e && e.message || e}\n${said.slice(-12).join("\n")}` }); }
};

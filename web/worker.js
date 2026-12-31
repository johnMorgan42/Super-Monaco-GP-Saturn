// Python in a worker: checks the ROM set, translates the arcade's programs, packs its pictures and puts the disc together (builder.py, romset.py).
importScripts("pyodide/pyodide.js", "tools/small.js");
let py, page;
const FILES = { "": ["builder.py", "romset.py", "recipe.json"], translate: ["build", "fd1094", "listing", "names", "trace", "m68k2c", "walk", "z80c"], convert: ["conv", "lz2", "pack7", "addsnd", "decode_tracks"] };
const get = async url => { const r = await fetch(url); if (!r.ok) throw Error(`${url} could not be loaded (${r.status})`); return new Uint8Array(await r.arrayBuffer()); };

async function start() {
  const small = await Small({ locateFile: f => new URL("tools/" + f, location.href).href }), at = small._malloc(65536), out = small._malloc(262144), order = small._malloc(9600);
  const lend = b => { if (b.length > 65536) throw Error("too long"); small.HEAPU8.set(b, at); return b.length; };
  self.dis68 = (b, a) => { const n = lend(b); return small.UTF8ToString(small._dis68(at, n, a)); };
  self.disz80 = b => { lend(b); return small.UTF8ToString(small._disz80(at)); };
  self.lz2_order = l => small.HEAP32.set(l, order >> 2);
  self.lz2 = b => { const n = small._lz2(at, lend(b), order, out); return small.HEAPU8.slice(out, out + n); };
  py = await loadPyodide({ indexURL: new URL("pyodide/", location.href).href }); await py.loadPackage("numpy");
  const all = []; py.FS.mkdirTree("/repo/src");
  for (const [d, names] of Object.entries(FILES)) { py.FS.mkdirTree("/repo/" + d); for (const n of names) { const f = d ? `${d}/${n}.py` : n; all.push(get("../" + f).then(b => py.FS.writeFile("/repo/" + f, b))); } }
  all.push(get("page.py").then(b => py.FS.writeFile("/repo/page.py", b))); await Promise.all(all);
  page = py.runPython("import sys; sys.path.insert(0, '/repo'); import page; page");
}
const files = names => Object.fromEntries(names.map(n => [n, py.FS.readFile("/work/" + n)]));
const list = d => py.FS.readdir(d).filter(n => n !== "." && n !== "..");
const actions = {
  start,
  look({ given }) {                                         // [[name, bytes]]
    const d = "/given"; py.FS.mkdirTree(d); for (const n of list(d)) py.FS.unlink(`${d}/${n}`);
    given.forEach(([n, b], i) => py.FS.writeFile(`${d}/${py.FS.analyzePath(`${d}/${n}`).exists ? i + "-" : ""}${n.replace(/\//g, "_")}`, b));
    const r = JSON.parse(page.look(d)); if (!r.missing.length) r.roms = files(list("/work/rom").map(n => "rom/" + n)); return r;
  },
  put({ files }) { for (const d of ["rom", "gen"]) py.FS.mkdirTree("/work/" + d); for (const [n, b] of Object.entries(files)) py.FS.writeFile("/work/" + n, b); },
  code() { page.builder.code(); return files(["gen/player.c", "gen/sub.c", "gen/snd.c"]); },
  data() { page.builder.data(); return files(["gen/data.h", "gen/data.s", "gen/rec.bin", "gen/pie.bin", "gen/DATA.BIN"]); },
  flat({ name, elf }) { page.builder.flat(name, py.toPy(elf).tobytes()); return files([name]); },
  disc({ blobs }) {
    py.FS.mkdirTree("/blobs"); for (const [n, b] of Object.entries(blobs)) py.FS.writeFile(`/blobs/${n}.bin`, b);
    const sums = JSON.parse(page.disc("/blobs")), out = {}; for (const n of list("/work/out")) out[n] = py.FS.readFile("/work/out/" + n); return { sums, files: out };
  },
};
let queue = Promise.resolve();
onmessage = ({ data: { id, action, args } }) => {
  queue = queue.then(async () => { try { postMessage({ id, value: (await actions[action](args || {})) ?? null }); } catch (e) { postMessage({ id, error: String(e && e.message || e) }); } });
};

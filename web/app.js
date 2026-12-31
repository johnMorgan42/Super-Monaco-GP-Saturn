// The page itself: has the ROM set checked, sends the work to a few workers and offers the disc.
const $ = id => document.getElementById(id), here = new URL(".", import.meta.url), recipe = await (await fetch(new URL("../recipe.json", here))).json();
const BLOBS = "https://raw.githubusercontent.com/yaul-org/libyaul/e509124d99ac36bda2ea4149b817cecd19068277/libyaul/ip/blobs";
const SUMS = { sys_sec: "316019692b31281100ff78848f43115768dc42b7", sys_arej: "7623666efbf7d361b4fabde9814259551f10a768", sys_aret: "1b36e8adb032618c608491904d4d1ec903125e80",
  sys_areu: "34a2b70e4dd7e5616f24ae8ef0fd70227c8b28c1", sys_aree: "f0a0951a32c83b0d9f2e7a5ae96c3bf97de637a7", sys_init: "385768e091339f55e120dff5f79e545d67b77321" };
const STOPPED = "a part of the page stopped, perhaps for lack of memory";
let roms, first, busy = false; const kept = [];
$("version").textContent = `This page builds ${recipe.name}.`;

class Helper {                                              // Python in a worker (worker.js)
  constructor() {
    this.waiting = new Map(); this.id = 0; this.worker = new Worker(new URL("worker.js", here));
    this.worker.onmessage = ({ data: { id, value, error } }) => { const [yes, no] = this.waiting.get(id); this.waiting.delete(id); error === undefined ? yes(value) : no(Error(error)); };
    this.worker.onerror = e => { this.waiting.forEach(([, no]) => no(Error(e.message || STOPPED))); this.waiting.clear(); };
    this.ready = this.ask("start"); this.ready.catch(() => {});
  }
  ask(action, args) { return new Promise((yes, no) => { this.waiting.set(++this.id, [yes, no]); this.worker.postMessage({ id: this.id, action, args }); }); }
}
const tools = new Set();
function run(tool, args, files, out) {                      // one call of the compiler, assembler or linker, in a worker of its own (tools.js)
  return new Promise((yes, no) => {
    const w = new Worker(new URL("tools.js", here)), end = f => x => { w.terminate(); tools.delete(w); f(x); }; tools.add(w);
    w.onmessage = ({ data }) => data.error === undefined ? end(yes)(data.value) : end(no)(Error(data.error)); w.onerror = e => end(no)(Error(e.message || STOPPED)); w.postMessage({ tool, args, files, out });
  });
}
const get = async f => { const r = await fetch(new URL(f, here)); if (!r.ok) throw Error(`${f} could not be loaded (${r.status})`); return new Uint8Array(await r.arrayBuffer()); };
function note(text, bad) { $("note").textContent = text; $("note").classList.toggle("bad", !!bad); }

// ---- the ROM set
let adding = Promise.resolve();
function add(files) { const list = [...files]; adding = adding.then(() => look(list)).catch(e => note(`Something went wrong: ${e.message}`, true)); }
async function look(list) {
  if (!list.length || busy) return;
  note("Checking your files…"); $("build").disabled = true; first ??= new Helper(); try { await first.ready; } catch (e) { first = undefined; throw e; }
  const big = list.filter(f => f.size >= 32e6); for (const f of list) if (f.size < 32e6) kept.push([f.name, new Uint8Array(await f.arrayBuffer())]);
  const r = await first.ask("look", { given: kept });
  if (r.roms) { roms = r.roms; kept.length = 0; $("build").disabled = false; return note("Your ROM set is right: World, Rev B, complete. You can build the disc now."); }
  if (kept.length > 60) kept.length = 0;
  roms = undefined; note([...big.map(f => `${f.name} is too big to be this game.`), ...r.wrong].join("\n"), true);
}
$("files").onchange = e => { add(e.target.files); e.target.value = ""; };
addEventListener("dragover", e => { e.preventDefault(); $("drop").classList.add("over"); });
addEventListener("dragleave", e => { if (!e.relatedTarget) $("drop").classList.remove("over"); });
addEventListener("drop", e => { e.preventDefault(); $("drop").classList.remove("over"); add(e.dataTransfer.files); });
addEventListener("beforeunload", e => { if (busy) e.preventDefault(); });

// ---- the disc
async function bootPieces() {                               // every Saturn disc starts with these. They are not kept on this site
  const out = {};
  await Promise.all(Object.entries(SUMS).map(async ([n, sum]) => {
    const r = await fetch(`${BLOBS}/${n}.bin`); if (!r.ok) throw Error("The boot header could not be loaded from GitHub. Please try again later.");
    const b = await r.arrayBuffer(), have = [...new Uint8Array(await crypto.subtle.digest("SHA-1", b))].map(x => x.toString(16).padStart(2, "0")).join("");
    if (have !== sum) throw Error("The boot header is not what was expected."); out[n] = new Uint8Array(b);
  }));
  return out;
}

async function make(progress) {
  const total = 100, doing = new Set(); let done = 0;
  const step = async (name, weight, f) => { doing.add(name); progress(done / total, [...doing].join(", ")); const v = await f(); doing.delete(name); done += weight; progress(done / total, [...doing].join(", ")); return v; };
  if (!first) { first = new Helper(); await first.ready; await first.ask("put", { files: roms }); }      // a build before this one failed
  const second = new Helper(), blobs = bootPieces(); blobs.catch(() => {});
  try {
    const sources = Object.fromEntries(await Promise.all(recipe.sources.map(async n => [n, await get("../" + n)])));
    const code = step("translating the arcade's program", 20, () => first.ask("code"));
    const data = step("converting the pictures and sound", 20, async () => { await second.ready; await second.ask("put", { files: roms }); return second.ask("data"); });
    async function program(p, inputs) {
      const flags = recipe[p.cpu].split(" "), asm = p.cpu === "sh" ? ["-big", "--isa=sh2"] : ["-mcpu=68000"], weight = p.cpu === "sh" ? 45 : 10;
      const one = async part => {
        let [src, more] = Array.isArray(part) ? part : [part], base = src.split("/").pop().replace(/\.\w+$/, ""), files = { ...sources, ...await inputs(src) };
        if (more !== undefined) files = { [src = `gen/${base}.s`]: await run(`${p.cpu}-cc1`, ["-quiet", ...flags, ...more.split(" ").filter(Boolean), "-o", src, Array.isArray(part) ? part[0] : src], files, src) };
        return [`gen/${base}.o`, await run(`${p.cpu}-as`, [...asm, "-o", `gen/${base}.o`, src], files, `gen/${base}.o`)];
      };
      return step(p.cpu === "sh" ? "compiling the game" : "compiling the sound program", weight, async () => {
        const parts = await Promise.all(p.parts.map(one)), names = parts.map(([n]) => n.slice(4)), lib = `${p.cpu}-libgcc.a`;
        // the linker script names the objects without a folder
        const files = { ...Object.fromEntries(parts.map(([n, b]) => [n.slice(4), b])), script: sources[p.script], [lib]: await get(`toolchain/${lib}`) };
        const elf = await run(`${p.cpu}-ld`, ["-T", "script", "-o", "out.elf", ...names, lib], files, "out.elf");
        await second.ready; return second.ask("flat", { name: p.out, elf });
      });
    }
    const [soundProgram, gameProgram] = recipe.programs, only = (o, ...n) => Object.fromEntries(n.map(k => [k, o[k]]));
    const sound = program(soundProgram, async src => src === "gen/snd.c" ? only(await code, src) : {});
    const game = program(gameProgram, async src => src.endsWith("player.c") || src.endsWith("sub.c") ? only(await code, src)
      : src === "gen/data.s" ? { ...only(await data, "gen/data.s", "gen/rec.bin", "gen/pie.bin"), ...await sound } : src === "src/main.c" ? only(await data, "gen/data.h") : {});
    await Promise.all([code, data, sound, game]);
    return await step("writing the disc", 5, async () => second.ask("disc", { blobs: await blobs }));
  } finally { second.worker.terminate(); tools.forEach(w => w.terminate()); tools.clear(); }
}

$("build").onclick = async () => {
  if (!roms) return; busy = true; $("build").hidden = true; $("working").hidden = false; $("ready").hidden = true; note(""); const began = Date.now(); let at = 0, text = "getting ready";
  const show = () => { const s = Math.round((Date.now() - began) / 1000); $("bar").value = at; $("doing").textContent = `${Math.floor(at * 100)}% after ${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}. Now ${text}.`; };
  const clock = setInterval(show, 1000); show();
  try {
    const { files, sums } = await make((a, t) => { at = a; if (t) text = t; show(); }), f = recipe.file, link = (id, n, type) => { $(id).href = URL.createObjectURL(new Blob([files[n]], { type })); $(id).download = n; if (id !== "zip") $(id).textContent = n; };
    link("zip", `${f}.zip`, "application/zip"); link("bin", `${f}.bin`, "application/octet-stream"); link("cue", `${f}.cue`, "text/plain");
    const same = sums.disc === recipe.disc; $("same").textContent = same ? "It is exactly the same as the original of this version, byte for byte." : "It differs from the original of this version. It may still work, but please report this."; $("same").classList.toggle("other", !same);
    $("ready").hidden = false; $("ready").scrollIntoView({ block: "nearest" });
  } catch (e) {
    console.error(e); first = undefined; const s = e.message;                    // start afresh next time
    note((/memory|allocation|RangeError/i.test(s) ? "Your browser ran out of memory. Close other tabs and programs and try again.\n" : "Sorry, the disc could not be built. You can try again, or report this:\n") + (s.length > 700 ? `${s.slice(0, 200)} … ${s.slice(-450)}` : s), true); $("build").hidden = false;
  } finally { clearInterval(clock); $("working").hidden = true; $("build").hidden = false; busy = false; }
};

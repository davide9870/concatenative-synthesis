// Prova di cs-taratura.js senza Max: imita gli oggetti di Max che lo script usa.
// Verifica la logica (attese, CSV, esiti), non il comportamento vero di Max o SKataRT.
// Uso: node tools/calibration/test_patch.js
"use strict";
const fs = require("fs"), os = require("os"), path = require("path"), vm = require("vm"), assert = require("assert");
const SRC = path.join(__dirname, "../../reference/calibration");

// Gli oggetti citati dallo script e i collegamenti devono esistere nelle patch.
function checkPatch(name) {
    const p = JSON.parse(fs.readFileSync(path.join(SRC, "max", name), "utf8")).patcher;
    const boxes = Object.fromEntries(p.boxes.map((b) => [b.box.id, b.box]));
    for (const { patchline: l } of p.lines) {
        assert(l.source[1] < boxes[l.source[0]].numoutlets, name + ": uscita inesistente");
        assert(l.destination[1] < boxes[l.destination[0]].numinlets, name + ": ingresso inesistente");
    }
    return new Set(p.boxes.map((b) => b.box.varname).filter(Boolean));
}

function wavFile(amp, seconds) {
    const n = Math.round(44100 * seconds), b = Buffer.alloc(44 + 2 * n);
    b.write("RIFF", 0); b.writeUInt32LE(36 + 2 * n, 4); b.write("WAVEfmt ", 8); b.writeUInt32LE(16, 16);
    b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22); b.writeUInt32LE(44100, 24); b.writeUInt32LE(88200, 28);
    b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write("data", 36); b.writeUInt32LE(2 * n, 40);
    for (let i = 0; i < n; i++) b.writeInt16LE(Math.round(amp * 32767 * Math.sin(i * 0.0627)), 44 + 2 * i);
    return b;
}

function run(command, opt, ...args) {
    const home = fs.mkdtempSync(path.join(os.tmpdir(), "cs-"));
    const root = path.join(home, "Users/prova/concatenative-synthesis/reference/calibration");
    fs.cpSync(SRC, root, { recursive: true });
    fs.rmSync(path.join(root, "risultati"), { recursive: true, force: true });
    if (!opt.noFolder) fs.mkdirSync(path.join(root, "risultati"));
    fs.rmSync(path.join(root, "max/SKataRT.amxd"), { force: true });
    const dev = opt.sibling ? path.join(home, "Users/prova/261221-skatart_clone/SKataRT.amxd") : path.join(root, "max/SKataRT.amxd");
    if (!opt.noDevice) {
        fs.mkdirSync(path.dirname(dev), { recursive: true });
        fs.writeFileSync(dev, "");
        fs.truncateSync(dev, opt.wrongDevice ? 1000 : 107685642);
    }
    let loaded = null;
    if (opt.mubu) {
        const pack = path.join(home, "Users/prova/Documents/Max 9/Packages/MuBu For Max");
        fs.mkdirSync(pack, { recursive: true });
        fs.writeFileSync(path.join(pack, "package-info.json"), JSON.stringify({ version: opt.mubu }));
    }

    const names = checkPatch("cs-taratura.maxpat");
    checkPatch("cs-mubu.maxpat");
    const screen = {}, queue = [];
    let clock = 0, task = null, amp = 0, recPath = null;
    const params = { ControlMode: 0, TrigMode: 0, EnvAttack: 50, ChopSegmentDuration: 250, OnsetPreset: 0,
        OnsetOnsetThreshold: 5, OnsetOffsetThreshold: -70, OnsetMedianFilterSize: 5, OnsetMinimumOnsetInterval: 50,
        OnsetDurationThreshold: 0, OnsetMaximumSegmentDuration: 10000, OnsetMarkStartOfBuffer: 1,
        OnsetDetectionCalculationMode: 0 };
    let columns = 8;

    const box = (name) => {
        assert(names.has(name), "oggetto assente dalla patch: " + name);
        return { name, message(...m) {
            if (name === "ampiezza") amp = m[1];
            if (name === "dspOn" && !opt.noDsp) queue.push(() => g.dsp(1));
            if (name === "dspOff") queue.push(() => g.dsp(0));
            if (name === "registra" && m[0] === "open") recPath = m[1];
            if (name === "registra" && m[0] === "int" && m[1] === 0 && !opt.noAudioWrite && !opt.noFolder) fs.writeFileSync(recPath, wavFile(amp, 1));
            if (m[0] === "set") screen[name] = m[1];
        } };
    };
    class MaxFile {
        constructor(p, access) {
            this.p = p; this.w = access === "write"; this.position = 0;
            this.isopen = this.w ? fs.existsSync(path.dirname(p)) && !opt.noDataWrite : fs.existsSync(p);
            this.b = this.isopen && fs.existsSync(p) && !p.endsWith(".amxd") ? fs.readFileSync(p) : Buffer.alloc(0);
        }
        get eof() { return this.p.endsWith(".amxd") ? fs.statSync(this.p).size : this.b.length; }
        set eof(n) { this.b = this.b.subarray(0, n); }
        take(n) { const r = this.b.subarray(this.position, this.position + n); this.position += r.length; return r; }
        readstring(n) { return this.take(n).toString("latin1"); }
        readbytes(n) { return [...this.take(n)]; }
        writestring(s) { this.b = Buffer.concat([this.b, Buffer.from(s)]); }
        close() { if (this.w && this.isopen) fs.writeFileSync(this.p, this.b); }
    }
    class MaxFolder {
        constructor(p) { this.l = fs.existsSync(p) ? fs.readdirSync(p) : []; this.i = 0; }
        get end() { return this.i >= this.l.length; }
        get filename() { return this.l[this.i]; }
        next() { this.i++; }
        close() {}
    }
    const g = {
        patcher: { filepath: path.join(root, "max/cs-taratura.maxpat"), getnamed: box, remove() {}, connect() {},
            newdefault: (x, y, ...a) => { if (a[0] === "amxd~") loaded = a[1]; return { a }; } },
        max: { version: "900", os: "macintosh" }, File: MaxFile, Folder: MaxFolder, post() {},
        arrayfromargs: (a) => [...a],
        Date: class { getTime() { return clock; } toString() { return "data"; } },
        Task: class { constructor(f) { this.f = f; } repeat() { task = this; } cancel() { task = null; } },
        outlet(n, ...a) {
            queue.push(() => {
                if (n === 0) {
                    if (opt.deadDevice) return;
                    if (a[0] === "getparams") Object.keys(params).forEach((k) => g.daDevice("info", "param", k));
                    else if (a[0] === "getvalue") g.daDevice("value", a[1], params[a[1]]);
                    else if (a[0] in params) params[a[0]] = a[1];
                    if (a[0] === "OnsetPreset" && a[1] === 2) params.OnsetOnsetThreshold = 3;
                } else if (!opt.noMubu) {
                    if (a[1] === "addtrack" && a[2] === "audio") columns = 7;
                    if (a[1] === "addtrack" && a[2] === 100) columns = 8;
                    if (a[1] === "readappend") { assert(fs.existsSync(a[2])); g.daMubu("read", 1); }
                    if (a[1] === "bang") g.daProcess("alldone");
                    if (a[1] === "track") {
                        for (let i = 1; i <= 3; i++) { g.daMubu("index", i); g.daMubu(...Array.from({ length: columns + 1 }, (_, c) => i * 100 + c)); }
                        g.daMubu("dumpdone");
                    }
                }
            });
        },
    };
    g.this = g;
    vm.createContext(g);
    vm.runInContext(fs.readFileSync(path.join(SRC, "max/cs-taratura.js"), "utf8"), g);
    if (opt.crashed) {
        fs.writeFileSync(path.join(root, "risultati/passi.txt"), "auto-test \ncreo gli oggetti MuBu\n");
        g.avvio();
        assert.match(screen.esito, /interrotta durante: creo gli oggetti MuBu/);
    }
    g[command](...args);
    for (let i = 0; i < 1e6 && task; i++) {
        while (queue.length) queue.shift()();
        clock += 50;
        if (task) task.f();
    }
    assert.strictEqual(task, null, "lo script non si è fermato");
    const dir = path.join(root, "risultati");
    const files = fs.existsSync(dir) ? Object.fromEntries(fs.readdirSync(dir).map((f) => [f, fs.readFileSync(path.join(dir, f), "latin1")])) : {};
    fs.rmSync(home, { recursive: true });
    return { screen, files, loaded, dev };
}

let r = run("autotest", {});
assert.match(r.screen.esito, /^TUTTO OK/);
for (let i = 1; i <= 5; i++) assert.match(r.screen["riga" + i], /: OK/);
assert(r.files["autotest-esito.txt"].includes("amxd~ > info param EnvAttack"));
assert.strictEqual(r.loaded, "SKataRT.amxd");
r = run("autotest", { sibling: true });
assert.match(r.screen.esito, /^TUTTO OK/);
assert.strictEqual(r.loaded, r.dev);
for (const [part, lines] of [["file", [1, 2]], ["skatart", [3, 4]], ["mubu", [5]]]) {
    r = run("autotest", {}, part);
    assert.match(r.screen.esito, /^Parte .* OK/);
    for (let i = 1; i <= 5; i++) assert.strictEqual(/: OK/.test(r.screen["riga" + i]), lines.includes(i));
    assert(r.files["passi.txt"].endsWith("fine\n"));
}
assert.match(run("autotest", { mubu: "1.10.18" }).screen.esito, /^TUTTO OK/);
r = run("autotest", { mubu: "1.10.11" });
assert.match(r.screen.riga3, /ERRORE.*incompatibile/);
assert.strictEqual(r.loaded, null);
r = run("autotest", { crashed: true });
assert(r.files["passi-crash.txt"].includes("creo gli oggetti MuBu"));

const cases = [
    [{ noFolder: true }, 1], [{ noDataWrite: true }, 1], [{ noAudioWrite: true }, 2], [{ noDsp: true }, 2],
    [{ noDevice: true }, 3], [{ wrongDevice: true }, 3], [{ deadDevice: true }, 3], [{ noMubu: true }, 5],
];
for (const [opt, line] of cases) {
    r = run("autotest", opt);
    assert.match(r.screen["riga" + line], /ERRORE/, JSON.stringify(opt));
    assert.match(r.screen.esito, /non riusciti/);
}

r = run("taratura", {});
assert.match(r.screen.esito, /30 analisi su 30/);
assert.strictEqual(r.files["01-note__chop.csv"].split("\n")[0].split(",").length, 10);
assert.strictEqual(r.files["01-note__chop.csv"].split("\n")[1].split(",").length, 10);
assert.strictEqual(r.files["01-note__frame.csv"].split("\n")[1].split(",").length, 9);
assert.deepStrictEqual(r.files["onset-preset.csv"].trim().split("\n").map((l) => l.split(",").slice(0, 2).join()),
    ["preset,OnsetOnsetThreshold", "Melodic,7", "Harmonic,7", "Rhythmic,3"]);
r = run("taratura", { noDevice: true });
assert.match(r.screen.esito, /30 analisi su 30.*OnsetPreset non letto/);
console.log("ok: auto-test, " + cases.length + " guasti simulati, taratura");

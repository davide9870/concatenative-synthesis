// Taratura contro SKataRT 1.8.1: auto-test e misura dei descrittori (§7.1 del prompt).
// Gira nell'oggetto [js] di Max (ES5: niente let/const, arrow function o template string).
//
// SKataRT e MuBu/PiPo si usano solo come strumenti di misura: vengono caricati da Max,
// qui non c'è codice loro.

autowatch = 0;
inlets = 1; // comandi dei pulsanti e risposte, distinte da un [prepend daXxx]
outlets = 2; // 0 verso amxd~, 1 verso cs-mubu (tutti e due passano per deferlow)

var patch = this.patcher;
var DEVICE = "SKataRT.amxd";
var DEVICE_BYTES = 107685642; // dimensione della 1.8.1 di riferimento
var DEVICE_FOLDER = "261221-skatart_clone"; // cartella di Davide, accanto al repo
var KNOWN_PARAMS = ["ControlMode", "TrigMode", "EnvAttack", "ChopSegmentDuration", "OnsetPreset"];
var SEGMENT_COLUMNS = ["Duration", "FrequencyMean", "EnergyMean", "PeriodicityMean",
                       "AC1Mean", "LoudnessMean", "CentroidMean", "SpreadMean"];
var FRAME_COLUMNS = ["Frequency", "Energy", "Periodicity", "AC1", "Loudness", "Centroid", "Spread"];
var MODES = ["none", "chop", "gate", "onset", "frame"];
var ONSET_PARAMS = ["OnsetOnsetThreshold", "OnsetOffsetThreshold", "OnsetMedianFilterSize",
                    "OnsetMinimumOnsetInterval", "OnsetDurationThreshold",
                    "OnsetMaximumSegmentDuration", "OnsetMarkStartOfBuffer",
                    "OnsetDetectionCalculationMode"];

var devicePath = "";
var device = null;
var mubuBox = null;
var running = false;
var logLines = [];
var results = [];
var dspOn = 0;
var sampleRate = 0;

// ---------------------------------------------------------------- attese

// Una sola attesa alla volta: quando cond() è vera si chiama ok, allo scadere del tempo fail.
var pending = null;
var ticker = new Task(tick, this);
ticker.interval = 50;

function now() { return new Date().getTime(); }

function waitFor(cond, ms, ok, fail) {
    pending = { cond: cond, end: now() + ms, ok: ok, fail: fail };
}

function after(ms, f) {
    waitFor(function () { return false; }, ms, f, f);
}

function tick() {
    if (!pending) return;
    var p = pending, next = null;
    if (p.cond()) next = p.ok;
    else if (now() >= p.end) next = p.fail;
    if (!next) return;
    pending = null;
    try {
        next();
    } catch (e) {
        log("ERRORE nello script: " + e);
        ui("esito", "Errore nello script (vedi la console di Max): " + e, "ko");
        stop();
    }
}
tick.local = 1;

function start() {
    running = true;
    ticker.repeat();
}

function stop() {
    step("fine");
    running = false;
    pending = null;
    ticker.cancel();
}

// ---------------------------------------------------------------- file e interfaccia

function baseDir() { // .../reference/calibration/
    var p = patch.filepath.split("/");
    p.pop(); // nome della patch
    p.pop(); // max
    return p.join("/") + "/";
}
baseDir.local = 1;

function outPath(name) { return baseDir() + "risultati/" + name; }
outPath.local = 1;

function exists(path) {
    var f = new File(path, "read");
    var ok = f.isopen;
    f.close();
    return ok;
}
exists.local = 1;

function writeText(path, lines) {
    var f = new File(path, "write");
    if (!f.isopen) return false;
    f.eof = 0;
    for (var i = 0; i < lines.length; i++) f.writestring(lines[i] + "\n");
    f.close();
    return true;
}
writeText.local = 1;

function readText(path) {
    var f = new File(path, "read");
    if (!f.isopen) return null;
    var s = f.readstring(f.eof);
    f.close();
    return s;
}
readText.local = 1;

function log(s) {
    if (logLines.length < 5000) logLines.push(s);
}
log.local = 1;

// Diario dei passi, scritto su disco PRIMA di eseguirli: se Max si chiude, l'ultima riga di
// risultati/passi.txt dice durante quale operazione.
var steps = [];

function step(s) {
    steps.push(s);
    log("passo: " + s);
    writeText(outPath("passi.txt"), steps);
}
step.local = 1;

function avvio() {
    var old = readText(outPath("passi.txt"));
    if (!old) return;
    var lines = old.replace(/\s+$/, "").split("\n"), last = lines[lines.length - 1];
    if (last === "fine") return;
    writeText(outPath("passi-crash.txt"), lines);
    ui("esito", "L'ultima prova si è interrotta durante: " + last, "ko");
}

var COLORS = { ok: [0.2, 0.8, 0.3, 1], ko: [1, 0.35, 0.3, 1], run: [1, 0.7, 0.2, 1], off: [0.7, 0.7, 0.7, 1] };

function ui(name, text, state) {
    var box = patch.getnamed(name);
    var c = COLORS[state];
    box.message("set", text);
    box.message("textcolor", c[0], c[1], c[2], c[3]);
}
ui.local = 1;

function result(n, title, state, detail) {
    var word = { ok: "OK", ko: "ERRORE", run: "...", off: "NON PROVATO" }[state];
    ui("riga" + n, n + ". " + title + ": " + word + (detail ? " - " + detail : ""), state);
    if (state === "run") return;
    results.push({ n: n, title: title, state: state, detail: detail });
    log("[" + word + "] " + title + (detail ? " - " + detail : ""));
    post("cs-taratura: " + title + ": " + word + (detail ? " - " + detail : "") + "\n");
}
result.local = 1;

// ---------------------------------------------------------------- messaggi in arrivo

var deviceMessages = [];
var rows = [];
var rowIndex = 0;
var dumpDone = false;
var processDone = false;
var readDone = false;
var mubuError = "";
var mubuLogBudget = 0;

function daDevice() {
    var a = arrayfromargs(arguments);
    deviceMessages.push(a);
    log("amxd~ > " + a.join(" "));
}

function daMubu() {
    var a = arrayfromargs(arguments);
    if (mubuLogBudget > 0) {
        mubuLogBudget--;
        log("mubu > " + a.join(" "));
    }
    if (a[0] === "index") rowIndex = a[1];
    else if (a[0] === "dumpdone") dumpDone = true;
    else if (a[0] === "read" || a[0] === "readtrack" || a[0] === "readappend") readDone = true;
    else if (a[0] === "fileerror") mubuError = a.join(" ");
    else if (typeof a[0] === "number" && a.length > 1) rows.push([rowIndex].concat(a));
}

function daProcess() {
    var a = arrayfromargs(arguments);
    if (a[0] === "alldone") processDone = true;
    else log("mubu.process > " + a.join(" "));
}

function dsp(v) { dspOn = v; }
function sr(v) { sampleRate = v; }

// Il percorso scelto a mano con "Scegli SKataRT.amxd".
function scegli(path) {
    devicePath = path;
    ui("esito", "Scelto " + path + ". Ora premi Auto-test.", "off");
}

function apri() {
    if (device) outlet(0, "open");
    else ui("esito", "SKataRT non è ancora caricato: premi prima Auto-test.", "off");
}

// ---------------------------------------------------------------- caricamento di SKataRT e MuBu

// Un pacchetto MuBu più vecchio di quello dentro SKataRT fa chiudere Max: il device carica i
// moduli pipo 1.10.18 e il mubu del pacchetto (visto con la 1.10.11) legge un puntatore nullo.
function oldMubuPackage() {
    var home = baseDir().match(/^(.*\/Users)\/[^\/]+/);
    if (!home) return "";
    var roots = [home[0] + "/Documents/Max 9/Packages/", home[0] + "/Documents/Max 8/Packages/",
                 home[1] + "/Shared/Max 9/Packages/", home[1] + "/Shared/Max 8/Packages/"];
    for (var i = 0; i < roots.length; i++) {
        var d = new Folder(roots[i]);
        while (!d.end) {
            var name = d.filename;
            d.next();
            if (!/mubu/i.test(name)) continue;
            var info = readText(roots[i] + name + "/package-info.json");
            var v = info && info.match(/"version"\s*:\s*"(\d+)\.(\d+)\.(\d+)/);
            log("pacchetto MuBu: " + roots[i] + name + ", versione " + (v ? v.slice(1).join(".") : "sconosciuta"));
            if (!v || (v[1] * 1000 + v[2] * 1) * 1000 + v[3] * 1 < 1010018) {
                d.close();
                return "il pacchetto " + name + " " + (v ? v.slice(1).join(".") : "") + " è incompatibile con SKataRT (1.10.18) e fa chiudere Max: vedi LEGGIMI";
            }
        }
        d.close();
    }
    return "";
}
oldMubuPackage.local = 1;

function loadDevice(ok, fail) {
    var conflict = oldMubuPackage();
    if (conflict) { fail(conflict); return; }
    if (device) { patch.remove(device); device = null; }
    var path = devicePath || findDevice();
    if (!path) {
        fail("non trovo " + DEVICE + ": premi Scegli e indicalo");
        return;
    }
    var f = new File(path, "read");
    var opened = f.isopen, bytes = opened ? f.eof : 0;
    f.close();
    if (!opened) {
        fail("non riesco ad aprire " + path);
        return;
    }
    var note = path + (bytes === DEVICE_BYTES ? "" : " (ATTENZIONE: " + bytes + " byte, la 1.8.1 di riferimento ne ha " + DEVICE_BYTES + ")");
    log("SKataRT: " + note);
    // Accanto alla patch basta il nome, che Max cerca nella cartella della patch.
    if (path === baseDir() + "max/" + DEVICE) path = DEVICE;
    deviceMessages = [];
    step("creo amxd~ con " + path);
    device = patch.newdefault(40, 760, "amxd~", path);
    patch.connect(patch.getnamed("versoDevice"), 0, device, 0);
    // Le risposte sui parametri escono dalla quarta uscita (manuale di amxd~).
    patch.connect(device, 3, patch.getnamed("daDevice"), 0);

    var tries = 0;
    var ask = function () {
        deviceMessages = [];
        step("chiedo i parametri a SKataRT");
        outlet(0, "getparams");
        after(1000, function () {
            var found = 0;
            for (var k = 0; k < KNOWN_PARAMS.length; k++)
                if (mentions(KNOWN_PARAMS[k])) found++;
            tries++;
            if (found === KNOWN_PARAMS.length) ok(note);
            else if (tries < 30) ask();
            else fail(deviceMessages.length ? "il device risponde, ma mancano dei parametri (" + found + " su " + KNOWN_PARAMS.length + ")"
                                            : "il device non risponde dopo 30 s (" + note + ")" +
                                              (path === DEVICE ? "" : ". Prova a copiarlo accanto alla patch"));
        });
    };
    after(3000, ask);
}
loadDevice.local = 1;

// Cerca SKataRT.amxd accanto alla patch, poi risalendo le cartelle e in DEVICE_FOLDER.
function findDevice() {
    var parts = (baseDir() + "max").split("/");
    for (var up = 0; up < 6 && parts.length > 1; up++) {
        var dir = parts.join("/") + "/";
        if (exists(dir + DEVICE)) return dir + DEVICE;
        if (exists(dir + DEVICE_FOLDER + "/" + DEVICE)) return dir + DEVICE_FOLDER + "/" + DEVICE;
        parts.pop();
    }
    return "";
}
findDevice.local = 1;

function mentions(name) {
    for (var i = 0; i < deviceMessages.length; i++)
        for (var j = 0; j < deviceMessages[i].length; j++)
            if (String(deviceMessages[i][j]) === name) return true;
    return false;
}
mentions.local = 1;

// Legge un parametro: valore = ultimo numero della risposta che contiene il nome.
function getValue(name, done) {
    deviceMessages = [];
    step("leggo " + name);
    outlet(0, "getvalue", name);
    var value = null;
    waitFor(function () {
        for (var i = 0; i < deviceMessages.length; i++) {
            var m = deviceMessages[i], at = -1;
            for (var j = 0; j < m.length; j++) if (String(m[j]) === name) at = j;
            if (at < 0) continue;
            for (var k = m.length - 1; k > at; k--)
                if (typeof m[k] === "number") { value = m[k]; return true; }
        }
        return false;
    }, 1500, function () { done(value); }, function () { done(null); });
}
getValue.local = 1;

// cs-mubu si crea solo dopo SKataRT: se il pacchetto MuBu non è installato, Max può ancora
// trovare gli oggetti già caricati dal device.
function loadMubu() {
    if (mubuBox) patch.remove(mubuBox);
    step("creo gli oggetti MuBu");
    mubuBox = patch.newdefault(240, 760, "cs-mubu");
    patch.connect(patch.getnamed("versoMubu"), 0, mubuBox, 0);
    patch.connect(mubuBox, 0, patch.getnamed("daMubu"), 0);
    patch.connect(mubuBox, 1, patch.getnamed("daProcess"), 0);
}
loadMubu.local = 1;

// Analizza un file con una delle modalità di MODES e passa le righe [indice, tempo, colonne...].
function analyze(path, mode, ok, fail) {
    rows = [];
    dumpDone = processDone = readDone = false;
    mubuError = "";
    mubuLogBudget = 12;
    log("analisi " + mode + ": " + path);
    step("MuBu legge " + path);
    outlet(1, "mubu", "clearall");
    outlet(1, "mubu", "addtrack", "audio");
    if (mode !== "frame")
        outlet(1, "mubu", "addtrack", 100, 8, "@name", "descr", "@timetagged", 1);
    outlet(1, "mubu", "readappend", path, "@name", "audio");

    var process = function () {
        if (mubuError) { fail(mubuError); return; }
        after(300, function () {
            step("MuBu analizza, " + mode);
            outlet(1, mode, "bang");
            waitFor(function () { return processDone; }, 60000, dump, function () {
                fail("mubu.process non ha finito entro 60 s");
            });
        });
    };
    var dump = function () {
        rows = [];
        step("MuBu restituisce i segmenti");
        outlet(1, "mubu", "buffer", 1);
        outlet(1, "mubu", "track", 2, "dump");
        var done = function () {
            if (rows.length) ok(rows);
            else fail("nessuna riga nel track dei descrittori");
        };
        waitFor(function () { return dumpDone; }, 5000, done, done);
    };
    // Se mubu non annuncia la fine della lettura si procede comunque dopo 2 s.
    waitFor(function () { return readDone || mubuError; }, 2000, process, process);
}
analyze.local = 1;

// ---------------------------------------------------------------- 1. auto-test

// Senza argomenti fa tutto; "file", "skatart" o "mubu" fanno solo quella parte.
var part = "";

function autotest(which) {
    if (running) return;
    part = which || "";
    steps = ["auto-test " + part];
    logLines = ["Auto-test " + new Date(), "Max " + max.version + " (" + max.os + ")", "Cartella " + baseDir()];
    results = [];
    for (var i = 1; i <= 5; i++) ui("riga" + i, i + ". ...", "off");
    ui("esito", "Auto-test in corso (fino a un minuto)...", "run");
    start();
    if (part === "skatart") testDevice();
    else if (part === "mubu") testMubu();
    else testData();
}

function testData() {
    var token = "prova," + Math.floor(Math.random() * 1000000000);
    var path = outPath("autotest-dati.csv");
    var title = "Scrittura dei dati";
    if (!writeText(path, ["chiave,valore", token])) {
        result(1, title, "ko", "Max non apre in scrittura " + path);
    } else {
        var back = readText(path);
        if (back !== null && back.indexOf(token) >= 0) result(1, title, "ok", "risultati/autotest-dati.csv");
        else result(1, title, "ko", "il file c'è ma il contenuto non è quello scritto");
    }
    testAudio();
}
testData.local = 1;

function testAudio() {
    var title = "Scrittura dell'audio";
    var path = outPath("autotest-audio.wav");
    var wasOn = dspOn;
    // Ampiezza diversa a ogni prova: così un file rimasto da prima non passa per buono.
    var amp = 0.2 + Math.floor(Math.random() * 300) / 1000;
    result(2, title, "run");
    patch.getnamed("ampiezza").message("float", amp);
    step("accendo l'audio");
    patch.getnamed("dspOn").message("bang");

    var finish = function () {
        if (!wasOn) patch.getnamed("dspOff").message("bang");
        if (part === "file") endAutotest();
        else testDevice();
    };
    waitFor(function () { return dspOn; }, 4000, function () {
        var rec = patch.getnamed("registra");
        step("registro l'audio di prova");
        rec.message("open", path);
        after(300, function () {
            rec.message("int", 1);
            after(1000, function () {
                rec.message("int", 0);
                after(700, function () {
                    var w = readWav(path);
                    if (w.error) result(2, title, "ko", w.error);
                    else if (w.seconds < 0.5) result(2, title, "ko", "file troppo corto (" + w.seconds.toFixed(2) + " s)");
                    else if (Math.abs(w.peak - amp) > 0.02) result(2, title, "ko", "picco " + w.peak.toFixed(3) + " invece di " + amp.toFixed(3));
                    else result(2, title, "ok", w.seconds.toFixed(2) + " s a " + w.rate + " Hz");
                    finish();
                });
            });
        });
    }, function () {
        result(2, title, "ko", "l'audio di Max non si accende: scegli un driver in Options > Audio Status");
        finish();
    });
}
testAudio.local = 1;

function testDevice() {
    result(3, "SKataRT si carica", "run");
    loadDevice(function (note) {
        result(3, "SKataRT si carica", note.indexOf("ATTENZIONE") < 0 ? "ok" : "ko", note);
        testParameter();
    }, function (why) {
        result(3, "SKataRT si carica", "ko", why);
        result(4, "SKataRT risponde ai comandi", "off", "dipende dal punto 3");
        afterDevice();
    });
}
testDevice.local = 1;

function testParameter() {
    var title = "SKataRT risponde ai comandi";
    result(4, title, "run");
    getValue("EnvAttack", function (before) {
        var target = before === 120 ? 90 : 120;
        step("imposto EnvAttack");
        outlet(0, "EnvAttack", target);
        after(300, function () {
            getValue("EnvAttack", function (v) {
                if (v !== null && Math.abs(v - target) < 1) result(4, title, "ok", "EnvAttack " + before + " > " + v + " ms");
                else result(4, title, "ko", "EnvAttack impostato a " + target + ", letto " + v);
                if (before !== null) outlet(0, "EnvAttack", before);
                afterDevice();
            });
        });
    });
}
testParameter.local = 1;

function afterDevice() {
    if (part === "skatart") endAutotest();
    else testMubu();
}
afterDevice.local = 1;

function testMubu() {
    var title = "Analisi MuBu/PiPo";
    result(5, title, "run");
    loadMubu();
    after(1000, function () {
        analyze(baseDir() + "suoni/01-note.wav", "chop", function (r) {
            if (r[0].length === 2 + SEGMENT_COLUMNS.length) result(5, title, "ok", r.length + " segmenti da 01-note.wav");
            else result(5, title, "ko", "righe di " + r[0].length + " valori invece di " + (2 + SEGMENT_COLUMNS.length));
            endAutotest();
        }, function (why) {
            result(5, title, "ko", why + ". Se la console dice \"mubu: No such object\", vedi LEGGIMI");
            endAutotest();
        });
    });
}
testMubu.local = 1;

function endAutotest() {
    var bad = 0;
    for (var i = 0; i < results.length; i++) if (results[i].state !== "ok") bad++;
    var esito = bad ? bad + " controlli su " + results.length + " non riusciti" : part ? "Parte \"" + part + "\" OK"
                    : "TUTTO OK: la patch è pronta per la taratura";
    log(esito);
    var saved = writeText(outPath("autotest-esito.txt"), logLines);
    if (!saved) post("cs-taratura: esito non salvato, copia le righe qui sopra\n");
    ui("esito", esito + (saved ? "" : ". Esito non salvato: fai uno screenshot"), bad ? "ko" : "ok");
    stop();
}
endAutotest.local = 1;

// Legge durata e picco di un WAV PCM a 16/24/32 bit o float a 32 bit.
function readWav(path) {
    var f = new File(path, "read");
    if (!f.isopen) return { error: "il file audio non è stato creato" };
    f.byteorder = "little";
    var size = f.eof;
    var id = f.readstring(4);
    if (size < 44 || id !== "RIFF") { f.close(); return { error: "file audio vuoto o non WAV (" + size + " byte)" }; }
    var pos = 12, format = 0, channels = 0, rate = 0, bits = 0;
    while (pos + 8 <= size) {
        f.position = pos;
        id = f.readstring(4);
        var b = f.readbytes(4);
        var len = b[0] + 256 * (b[1] + 256 * (b[2] + 256 * b[3]));
        if (id === "fmt ") {
            b = f.readbytes(16);
            format = b[0] + 256 * b[1];
            channels = b[2] + 256 * b[3];
            rate = b[4] + 256 * (b[5] + 256 * b[6]);
            bits = b[14] + 256 * b[15];
            if (format === 65534) { // WAVE_FORMAT_EXTENSIBLE: il formato vero è nel GUID
                b = f.readbytes(10);
                format = b[8] + 256 * b[9];
            }
        } else if (id === "data") {
            if (!channels || !bits) { f.close(); return { error: "intestazione WAV non valida" }; }
            len = Math.min(len, size - pos - 8);
            var bytes = bits / 8, left = Math.floor(len / bytes), peak = 0;
            while (left > 0) {
                var n = Math.min(left, 1024), i, v;
                if (format === 3 && bits === 32) {
                    var x = f.readfloat32(n);
                    for (i = 0; i < n; i++) peak = Math.max(peak, Math.abs(x[i]));
                } else {
                    var d = f.readbytes(n * bytes);
                    for (i = 0; i < n; i++) {
                        // Bastano i due byte più significativi.
                        v = d[i * bytes + bytes - 2] + 256 * d[i * bytes + bytes - 1];
                        if (v >= 32768) v -= 65536;
                        peak = Math.max(peak, Math.abs(v) / 32768);
                    }
                }
                left -= n;
            }
            f.close();
            return { seconds: len / bytes / channels / rate, rate: rate, peak: peak };
        }
        pos += 8 + len + (len % 2);
    }
    f.close();
    return { error: "WAV senza dati audio" };
}
readWav.local = 1;

// ---------------------------------------------------------------- 2. taratura dei descrittori

function taratura() {
    if (running) return;
    steps = ["taratura"];
    logLines = ["Taratura " + new Date(), "Max " + max.version + " (" + max.os + ")", "Frequenza di Max " + sampleRate];
    var files = soundFiles();
    if (!files.length) {
        ui("esito", "Nessun suono in " + baseDir() + "suoni", "ko");
        return;
    }
    var jobs = [];
    for (var i = 0; i < files.length; i++)
        for (var m = 0; m < MODES.length; m++) jobs.push({ file: files[i], mode: MODES[m] });

    start();
    var failed = 0;
    var next = function (k) {
        if (k === jobs.length) { onsetPresets(jobs.length, failed); return; }
        var job = jobs[k];
        ui("esito", "Taratura " + (k + 1) + "/" + jobs.length + ": " + job.file + ", " + job.mode, "run");
        analyze(baseDir() + "suoni/" + job.file, job.mode, function (r) {
            if (!writeRows(job, r)) { failed++; log("ERRORE: CSV non scritto"); }
            next(k + 1);
        }, function (why) {
            failed++;
            log("ERRORE " + job.file + " " + job.mode + ": " + why);
            next(k + 1);
        });
    };
    // Come nell'auto-test: SKataRT prima di MuBu.
    var begin = function () {
        loadMubu();
        after(1000, function () { next(0); });
    };
    if (device) begin();
    else {
        ui("esito", "Carico SKataRT...", "run");
        loadDevice(begin, function (why) {
            log("ERRORE SKataRT: " + why);
            if (device) { patch.remove(device); device = null; }
            begin();
        });
    }
}

function soundFiles() {
    var names = [];
    var d = new Folder(baseDir() + "suoni");
    while (!d.end) {
        if (/\.(wav|aif|aiff)$/i.test(d.filename)) names.push(d.filename);
        d.next();
    }
    d.close();
    return names.sort();
}
soundFiles.local = 1;

function writeRows(job, r) {
    var names = job.mode === "frame" ? FRAME_COLUMNS : SEGMENT_COLUMNS;
    var lines = ["index,timeMs," + names.join(",")];
    for (var i = 0; i < r.length; i++) lines.push(r[i].join(","));
    var base = job.file.replace(/\.[^.]*$/, "");
    return writeText(outPath(base + "__" + job.mode + ".csv"), lines);
}
writeRows.local = 1;

// Valori dei tre OnsetPreset (§2.2). Prima di ogni preset si mettono due valori riconoscibili:
// se restano, il menu non ha effetto.
function onsetPresets(total, failed) {
    if (!device) { endCalibration(total, failed, "OnsetPreset non letto (SKataRT assente)"); return; }
    var lines = ["preset," + ONSET_PARAMS.join(",")];
    var names = ["Melodic", "Harmonic", "Rhythmic"];
    var missing = 0;
    var preset = function (p) {
        if (p === names.length) {
            var ok = writeText(outPath("onset-preset.csv"), lines);
            endCalibration(total, failed, !ok ? "onset-preset.csv non scritto"
                                              : missing ? "OnsetPreset: " + missing + " valori non letti" : "");
            return;
        }
        ui("esito", "OnsetPreset: " + names[p], "run");
        // Si passa da un altro preset, perché il menu scatta solo quando cambia.
        step("imposto OnsetPreset " + names[p]);
        outlet(0, "OnsetPreset", (p + 1) % names.length);
        after(300, function () {
            outlet(0, "OnsetOnsetThreshold", 7);
            outlet(0, "OnsetMedianFilterSize", 9);
            after(300, function () {
                outlet(0, "OnsetPreset", p);
                after(500, function () { read(p, 0, [names[p]]); });
            });
        });
    };
    var read = function (p, k, row) {
        if (k === ONSET_PARAMS.length) {
            lines.push(row.join(","));
            preset(p + 1);
            return;
        }
        getValue(ONSET_PARAMS[k], function (v) {
            if (v === null) missing++;
            read(p, k + 1, row.concat([v === null ? "" : v]));
        });
    };
    preset(0);
}
onsetPresets.local = 1;

function endCalibration(total, failed, note) {
    var esito = (total - failed) + " analisi su " + total + " scritte in risultati/" + (note ? ". " + note : "");
    log(esito);
    var saved = writeText(outPath("taratura-log.txt"), logLines);
    ui("esito", "Taratura finita: " + esito, failed || note || !saved ? "ko" : "ok");
    stop();
}
endCalibration.local = 1;

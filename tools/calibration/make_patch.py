#!/usr/bin/env python3
"""Genera le patch Max di taratura in reference/calibration/max/.

La licenza demo di Max non salva le patch: le modifiche si fanno qui e si rigenera.
Uso: python3 tools/calibration/make_patch.py
"""

import json
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "reference/calibration/max"


class Patch:
    def __init__(self, rect, presentation=False):
        self.boxes, self.lines, self.rect, self.presentation = [], [], rect, presentation

    def add(self, maxclass, rect, inlets, outlets, pres=None, **attrs):
        bid = f"obj-{len(self.boxes) + 1}"
        box = {"id": bid, "maxclass": maxclass, "numinlets": inlets, "numoutlets": len(outlets),
               "outlettype": outlets, "patching_rect": rect, **attrs}
        if pres:
            box |= {"presentation": 1, "presentation_rect": pres}
        self.boxes.append({"box": box})
        return bid

    def obj(self, text, x, y, inlets, outlets, **attrs):
        return self.add("newobj", [x, y, max(60, 7 * len(text)), 22], inlets, outlets, text=text, **attrs)

    def msg(self, text, x, y, **attrs):
        return self.add("message", [x, y, max(40, 7 * len(text)), 22], 2, [""], text=text, **attrs)

    def wire(self, src, outlet, dst, inlet=0):
        self.lines.append({"patchline": {"source": [src, outlet], "destination": [dst, inlet]}})

    def save(self, name):
        doc = {"patcher": {
            "fileversion": 1,
            "appversion": {"major": 8, "minor": 6, "revision": 5, "architecture": "x64", "modernui": 1},
            "classnamespace": "box", "rect": self.rect, "bglocked": 0,
            "openinpresentation": int(self.presentation), "default_fontsize": 12.0,
            "default_fontname": "Arial", "boxes": self.boxes, "lines": self.lines}}
        (OUT / name).write_text(json.dumps(doc, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")


def main_patch():
    p = Patch([80, 100, 820, 400], presentation=True)

    def button(text, x, y, w, message, target, pres, size=13.0):
        b = p.add("textbutton", [x, y, w, 30], 1, ["", "", "int"], pres, text=text, fontsize=size)
        m = p.msg(message, x, y + 40)
        p.wire(b, 0, m)
        p.wire(m, 0, target)

    p.add("comment", [20, 10, 700, 24], 1, [], [20, 14, 760, 26],
          text="Concatenative Synthesis - taratura contro SKataRT 1.8.1", fontsize=17.0)

    js = p.obj("js cs-taratura.js", 20, 200, 1, ["", ""])
    button("1. Auto-test", 20, 60, 200, "autotest", js, [20, 54, 240, 44], 18.0)
    button("2. Taratura descrittori", 240, 60, 200, "taratura", js, [275, 54, 240, 44], 15.0)

    choose = p.add("textbutton", [460, 60, 150, 30], 1, ["", "", "int"], [530, 54, 130, 44],
                   text="Scegli SKataRT.amxd", fontsize=11.0)
    dialog = p.obj("opendialog", 460, 100, 1, ["", "bang"])
    pre = p.obj("prepend scegli", 460, 130, 1, [""])
    p.wire(choose, 0, dialog)
    p.wire(dialog, 0, pre)
    p.wire(pre, 0, js)
    button("Apri SKataRT", 640, 60, 120, "apri", js, [670, 54, 110, 44], 11.0)

    for i, (text, which) in enumerate([("Solo file", "file"), ("Solo SKataRT", "skatart"), ("Solo MuBu", "mubu")]):
        button(text, 860 + 130 * i, 60, 110, f"autotest {which}", js, [20 + 130 * i, 340, 120, 30], 12.0)
    delay = p.obj("delay 500", 860, 170, 2, ["bang"])
    ready = p.msg("avvio", 860, 200)
    p.wire(p.obj("loadbang", 860, 140, 1, ["bang"]), 0, delay)
    p.wire(delay, 0, ready)
    p.wire(ready, 0, js)

    p.add("comment", [20, 230, 760, 24], 1, [], [20, 114, 760, 46], varname="esito",
          text="Premi Auto-test.", fontsize=16.0, linecount=2)
    for i, title in enumerate(["Scrittura dei dati", "Scrittura dell'audio", "SKataRT si carica",
                               "SKataRT risponde ai comandi", "Analisi MuBu/PiPo"], 1):
        p.add("comment", [20, 230 + 28 * i, 760, 22], 1, [], [20, 140 + 32 * i, 770, 36],
              varname=f"riga{i}", text=f"{i}. {title}", fontsize=13.0, linecount=2)

    # Comandi verso gli oggetti creati dallo script e risposte. Il deferlow evita che la
    # risposta rientri nel js mentre sta ancora eseguendo la funzione che ha chiesto il dato.
    to_device = p.obj("deferlow", 20, 420, 1, [""], varname="versoDevice")
    to_mubu = p.obj("deferlow", 120, 420, 1, [""], varname="versoMubu")
    p.wire(js, 0, to_device)
    p.wire(js, 1, to_mubu)
    for i, name in enumerate(["daDevice", "daMubu", "daProcess"]):
        p.wire(p.obj(f"prepend {name}", 240 + 140 * i, 420, 1, [""], varname=name), 0, js)

    # Registrazione di prova: non va alle casse.
    osc = p.obj("cycle~ 440", 20, 480, 2, ["signal"])
    amp = p.obj("*~ 0.", 20, 510, 2, ["signal"])
    amp_value = p.add("flonum", [120, 480, 60, 22], 1, ["", "bang"], varname="ampiezza")
    rec = p.obj("sfrecord~ 1", 20, 540, 1, ["signal"], varname="registra")
    p.wire(osc, 0, amp)
    p.wire(amp_value, 0, amp, 1)
    p.wire(amp, 0, rec)

    p.msg("; dsp start", 240, 480, varname="dspOn")
    p.msg("; dsp stop", 340, 480, varname="dspOff")
    state = p.obj("dspstate~", 460, 480, 1, ["int", "float", "int", "int"])
    p.wire(p.obj("loadbang", 460, 450, 1, ["bang"]), 0, state)
    for i, name in enumerate(["dsp", "sr"]):
        pre = p.obj(f"prepend {name}", 460 + 100 * i, 510, 1, [""])
        p.wire(state, i, pre)
        p.wire(pre, 0, js)

    p.save("cs-taratura.maxpat")


# Impostazioni di analisi di SKataRT 1.8.1 (§2.2, §2.3 e §3.2 del prompt).
DESCR = "@descr.winsize 2048 @descr.hopsize {hop} @descr.minfreq 0 @descr.moments 2"
STATS = "@{m}.mean 1 @{m}.stddev 0 @{m}.duration 1"
PROCESSES = {
    "none": ("descr:chop", DESCR.format(hop=1024) + " @chop.size 0. " + STATS.format(m="chop")),
    "chop": ("descr:chop", DESCR.format(hop=128) + " @chop.size 250. " + STATS.format(m="chop")),
    "gate": ("descr:gate", DESCR.format(hop=128) + " @descr.unit samples @gate.colindex 4 @gate.numcols 1"
             " @gate.threshold -20. @gate.offthresh -40. @gate.durthresh 0. @gate.mininter 50. @gate.maxdur 0. "
             + STATS.format(m="gate")),
    "onset": ("descr:onseg", DESCR.format(hop=128) + " @prepad 0 @onseg.colindex 4 @onseg.numcols 1"
              " @onseg.threshold 5. @onseg.offthresh -70. @onseg.filtersize 5 @onseg.mininter 50."
              " @onseg.durthresh 0. @onseg.maxsize 10000. @onseg.startisonset 1 " + STATS.format(m="onseg")),
    "frame": ("descr", DESCR.format(hop=128)),
}


def mubu_patch():
    p = Patch([100, 100, 1000, 420])
    inlet = p.add("inlet", [20, 20, 30, 30], 0, [""], index=1, comment="comandi")
    out_mubu = p.add("outlet", [20, 340, 30, 30], 1, [], index=1, comment="mubu")
    out_process = p.add("outlet", [120, 340, 30, 30], 1, [], index=2, comment="mubu.process")
    route = p.obj("route mubu " + " ".join(PROCESSES), 20, 70, 1, [""] * (len(PROCESSES) + 2))
    p.wire(inlet, 0, route)
    mubu = p.obj("mubu csTaratura @resamplefiles 1", 20, 110, 1, [""])
    p.wire(route, 0, mubu)
    p.wire(mubu, 0, out_mubu)
    for i, (mode, (chain, attrs)) in enumerate(PROCESSES.items(), 1):
        name = "frames" if mode == "frame" else "descr"
        proc = p.obj(f"mubu.process csTaratura audio {chain} @name {name} @process 0 @timetagged 1 {attrs}",
                     60, 110 + 40 * i, 2, ["", "", "int", ""])
        p.wire(route, i, proc)
        p.wire(proc, 3, out_process)
    p.save("cs-mubu.maxpat")


if __name__ == "__main__":
    main_patch()
    mubu_patch()

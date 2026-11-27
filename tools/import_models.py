#!/usr/bin/env python3
"""Turns SPICE model collections into the compact Qucs-format libraries breadsim reads at start-up.

    python3 -I tools/import_models.py --out app/assets/library \
        --have app/assets/library \
        --spice Micro-Cap=/path/to/MicroCap-LIBRARY-for-ngspice \
        --spice UGR=/path/to/models_ugr \
        --vdmos /path/to/qucs_s/library/VDMOS.lib /path/to/qucs_s/library/VDMOS_IR.lib

It takes every top-level `.model` statement for a diode, bipolar transistor, MOSFET (level 1 to 3, or
VDMOS) or JFET that carries the parameters breadsim's solver uses; models inside `.subckt` blocks are
left out. Files whose text forbids redistribution are skipped and listed. Names already in the
libraries under --have, or seen earlier in the run, are skipped. The files it reads are only read as
text, never run.
"""
import argparse
import collections
import os
import re
import sys

RESTRICTED = re.compile(
    r"may\s+not[^.\n]{0,80}re-?(sell|distribut)|not\s+be\s+re-?distribut|re-?distribution[^.\n]{0,60}(prohibit|not\s+permit|forbid)"
    r"|resale\s+restricted|not\s+for\s+re-?distribution|without[^.\n]{0,60}(written|prior)\s+(permission|consent)",
    re.I)
SUFFIX = {"t": 1e12, "g": 1e9, "meg": 1e6, "k": 1e3, "m": 1e-3, "u": 1e-6, "n": 1e-9, "p": 1e-12, "f": 1e-15, "mil": 25.4e-6}
NUMBER = re.compile(r"^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)([a-z]*)$", re.I)
ZENER = re.compile(r"^(BZ|1N47|1N52|1N53|1N7\d\d|1N9\d\d|1N82|MMSZ|MMBZ|1SMB59|1SMA59|ZM|ZPD|ZPY|ZY|TZ|DZ|KDZ|UDZ|EDZ|CDZ|PDZ|MTZ|HZ|RD\d|DDZ|SZ|P6KE|1\.5KE|SMBJ|SMAJ|TZM|PZU|PLVA|NZ)", re.I)
SCHOTTKY = re.compile(r"^(BAT|BAS[47]0|BAS8|1N58|1N57|1N61|1N62|MBR|SB\d|SS\d|SK\d|B[1-5]\d0|RB\d|STPS|NSR|PMEG|10BQ|SD1|HSMS|BAR4|CMS|SL\d|DFLS|SDM|ZHCS|ZLLS|1PS7|RSX|CRS)", re.I)
MOS_PREFIX = re.compile(r"^M(2N|2S|IRF|IRL|BS[SNP]?\d|VN|VP|ZVN|ZVP|BUZ|MTP|MTD|NTD|RF[DP]|STP|FQ|FD|SI\d|AO)", re.I)


OWN = ("MicroCap_", "UGR_", "QucsVDMOS_")


def number(text):
    m = NUMBER.match(text.strip())
    if not m:
        return None
    value, unit = float(m.group(1)), m.group(2).lower()
    if unit.startswith("meg"):
        return value * 1e6
    if unit.startswith("mil"):
        return value * SUFFIX["mil"]
    return value * SUFFIX.get(unit[:1], 1.0) if unit else value


def statements(text):
    """Logical lines: comments dropped, '+' continuations joined."""
    out = []
    for raw in text.splitlines():
        line = raw.split(";")[0].rstrip()
        if not line.strip() or line.lstrip().startswith("*"):
            continue
        if line.lstrip().startswith("+") and out:
            out[-1] += " " + line.lstrip()[1:]
        else:
            out.append(line.strip())
    return out


def models_in(text):
    """(name, type, {param: value}) for every .model outside a .subckt."""
    depth = 0
    for s in statements(text):
        low = s.lower()
        if low.startswith(".subckt"):
            depth += 1
        elif low.startswith(".ends"):
            depth = max(0, depth - 1)
        elif low.startswith(".model") and depth == 0:
            body = re.sub(r"[(),]", " ", s[6:])
            body = re.sub(r"\s*=\s*", "=", body)
            words = body.split()
            if len(words) < 2 or "ako:" in low or "{" in s:
                continue
            params, flags = {}, set()
            for w in words[2:]:
                if "=" in w:
                    key, _, value = w.partition("=")
                    v = number(value)
                    if v is not None:
                        params[key.lower()] = v
                else:
                    flags.add(w.lower())
            yield words[0], words[1].upper(), params, flags


def q(value):
    return '"%s"' % ("%.6g" % value)


def row(tag, name, values):
    return "    <%s %s_ 1 0 0 8 -26 0 0 %s>" % (tag, re.sub(r"[^A-Za-z0-9]", "_", name), " 0 ".join(values) + " 0")


def clean_name(name, kind):
    name = name.strip()
    if kind == "bjt" and re.match(r"^Q[A-Z0-9]", name, re.I) and len(name) > 3:
        name = name[1:]
    elif kind == "diode" and re.match(r"^D\d", name, re.I) and len(name) > 3:
        name = name[1:]
    elif kind == "jfet" and re.match(r"^J(2N|2S|BF|PN|MPF|U\d|TIS)", name, re.I):
        name = name[1:]
    elif kind == "mos" and MOS_PREFIX.match(name):
        name = name[1:]
    name = re.sub(r"[^A-Za-z0-9_+\-./#]", "_", name).strip("_")
    return name.upper()


def convert(name, kind_of, p, flags, source):
    """One model as (group, name, description, device line), or None if breadsim cannot use it."""
    get = lambda key, default=0.0: p.get(key, default)
    if kind_of == "D":
        if not (get("is") > 0 and get("n", 1.0) > 0 and get("rs") >= 0):
            return None
        nm = clean_name(name, "diode")
        bv = get("bv")
        low = nm.lower() + " " + source.lower()
        group = ("leds" if "led" in low or "opto" in low else
                 "zener" if 0 < bv <= 60 and (ZENER.match(nm) or "zener" in source.lower()) else
                 "schottky" if SCHOTTKY.match(nm) or "schot" in source.lower() else "diodes")
        v = [0.0] * 17
        v[0], v[1], v[9], v[15], v[16] = get("is"), get("n", 1.0), get("rs"), bv, get("ibv", 1e-3)
        what = {"leds": "LED", "zener": "Zener diode, %.3g V" % bv, "schottky": "Schottky diode", "diodes": "diode"}[group]
        return group, nm, what, row("Diode", nm, [q(x) for x in v])
    if kind_of in ("NPN", "PNP"):
        ok = (get("is") > 0 and get("bf", 100.0) >= 1 and get("br", 1.0) > 0 and 0 < get("nf", 1.0) <= 4 and 0 < get("nr", 1.0) <= 4)
        if not ok:
            return None
        nm = clean_name(name, "bjt")
        v = [0.0] * 23
        v[1], v[2], v[3], v[12], v[13], v[19], v[22] = get("is"), get("nf", 1.0), get("nr", 1.0), get("bf", 100.0), get("br", 1.0), get("cje", 10e-12), get("cjc", 5e-12)
        values = ['"%s"' % kind_of.lower()] + [q(x) for x in v[1:]]
        return ("pnp" if kind_of == "PNP" else "npn"), nm, kind_of + " transistor", row("_BJT", nm, values)
    if kind_of in ("NMOS", "PMOS", "VDMOS"):
        if get("level", 1.0) > 3 or "vto" not in p or "kp" not in p:
            return None
        pchan = kind_of == "PMOS" or "pchan" in flags
        w, l = get("w", 1.0), get("l", 1.0)
        beta = get("kp") * w / l if l > 0 else 0.0
        vto = get("vto")
        if not (1e-7 < beta < 1e4 and abs(vto) <= 20 and 0 <= get("lambda") < 1 and get("rd") >= 0 and get("rs") >= 0):
            return None
        # It must switch at least a few milliamps with 12 V on its gate, or it is no use on a breadboard
        # (the transistors inside an IC, modelled with W/L left at 1, fall out here).
        if abs(vto) >= 10 or 0.5 * beta * (12 - abs(vto)) ** 2 < 5e-3:
            return None
        nm = clean_name(name, "mos")
        v = [0.0] * 13
        # Vt0 is written the way Qucs does: negative for an enhancement p-channel part.
        v[1], v[2], v[5], v[6], v[7], v[9], v[10], v[11], v[12] = (-abs(vto) if pchan else vto), get("kp"), get("lambda"), get("rd"), get("rs"), get("is", 1e-14), get("n", 1.0), w, l
        values = ['"%s"' % ("pfet" if pchan else "nfet")] + [q(x) for x in v[1:]]
        return ("pmos" if pchan else "nmos"), nm, ("p" if pchan else "n") + "-channel MOSFET", row("_MOSFET", nm, values)
    if kind_of in ("NJF", "PJF"):
        vto, beta = get("vto", -2.0), get("beta")
        if not (1e-7 < beta < 10 and 0 < abs(vto) <= 30 and 0 <= get("lambda") < 1 and get("rd") >= 0 and get("rs") >= 0):
            return None
        if beta * vto * vto < 5e-5:  # Idss under 50 uA: not a discrete part
            return None
        nm = clean_name(name, "jfet")
        v = [-abs(vto), beta, get("lambda"), get("rd"), get("rs"), get("is", 1e-14), get("n", 1.0)]
        values = ['"%s"' % ("pfet" if kind_of == "PJF" else "nfet")] + [q(x) for x in v]
        return "jfets", nm, ("p" if kind_of == "PJF" else "n") + "-channel JFET", row("JFET", nm, values)
    return None


def existing_names(directory):
    names = set()
    for file in sorted(os.listdir(directory)):
        if file.endswith(".lib") and not file.startswith(OWN):  # not what an earlier run of this script wrote
            with open(os.path.join(directory, file), encoding="latin-1") as f:
                names.update(n.strip().upper() for n in re.findall(r"<Component ([^>]+)>", f.read()))
    return names


TITLES = {"diodes": "Diodes", "zener": "Z-Diodes", "schottky": "Schottky diodes", "leds": "LEDs", "npn": "NPN transistors",
          "pnp": "PNP transistors", "nmos": "N-MOSFETs", "pmos": "P-MOSFETs", "jfets": "JFETs"}


def write(out, label, groups):
    slug = re.sub(r"[^A-Za-z0-9]", "", label)
    written = []
    for group, items in sorted(groups.items()):
        path = os.path.join(out, "%s_%s.lib" % (slug, group))
        with open(path, "w", encoding="ascii", errors="replace") as f:
            f.write('<Qucs Library 0.0.10 "%s">\n\n' % TITLES[group])
            for name, description, origin, line in sorted(items):
                f.write("<Component %s>\n  <Description>\n    %s\n    from %s (%s)\n  </Description>\n  <Model>\n%s\n  </Model>\n</Component>\n\n"
                        % (name, description, origin, label, line))
        written.append((os.path.basename(path), len(items)))
    return written


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--have", help="a directory of libraries whose part names are already taken")
    ap.add_argument("--spice", action="append", default=[], metavar="LABEL=DIR")
    ap.add_argument("--vdmos", nargs="*", default=[], help="Qucs-S VDMOS libraries to turn into MOSFET entries")
    args = ap.parse_args()

    seen = existing_names(args.have) if args.have else set()
    print("names already taken: %d" % len(seen))
    report = []

    for spec in args.spice:
        label, _, root = spec.partition("=")
        groups, restricted, skipped = collections.defaultdict(list), [], 0
        for folder, _, files in sorted(os.walk(root)):
            for file in sorted(files):
                if not re.search(r"\.(lib|mod|spi|cir|txt|fam|inc|sub|ckt|mdl)$", file, re.I):
                    continue
                with open(os.path.join(folder, file), encoding="latin-1") as f:
                    text = f.read()
                if RESTRICTED.search(text):
                    restricted.append(os.path.relpath(os.path.join(folder, file), root))
                    continue
                for name, kind, params, flags in models_in(text):
                    made = convert(name, kind, params, flags, file)
                    if not made:
                        skipped += kind in ("D", "NPN", "PNP", "NMOS", "PMOS", "VDMOS", "NJF", "PJF")
                        continue
                    group, nm, description, line = made
                    if len(nm) < 3 or nm in seen:
                        continue
                    seen.add(nm)
                    groups[group].append((nm, description, file, line))
        report.append((label, write(args.out, label, groups), restricted, skipped))

    if args.vdmos:
        groups = collections.defaultdict(list)
        for path in args.vdmos:
            with open(path, encoding="latin-1") as f:
                text = f.read()
            for name, body in re.findall(r"<Component ([^>]+)>(.*?)</Component>", text, re.S):
                m = re.search(r"<VDMOS [^\n]*", body)
                if not m:
                    continue
                v = re.findall(r'"([^"]*)"', m.group(0))
                if len(v) < 9:
                    continue
                # Qucs-S order: 0 channel, 2 Vto, 3 Kp, 5 Lambda, 7 Rd, 8 Rs.
                params = {"vto": number(v[2]), "kp": number(v[3]), "lambda": number(v[5]), "rd": number(v[7]), "rs": number(v[8])}
                if any(x is None for x in params.values()):
                    continue
                made = convert(name, "VDMOS", params, {v[0].lower()}, os.path.basename(path))
                if not made:
                    continue
                group, nm, description, line = made
                if nm in seen:
                    continue
                seen.add(nm)
                groups[group].append((nm, "power " + description, os.path.basename(path), line))
        report.append(("Qucs-S VDMOS", write(args.out, "QucsVDMOS", groups), [], 0))

    total = 0
    for label, written, restricted, skipped in report:
        print("\n%s" % label)
        for file, count in written:
            print("  %-28s %5d" % (file, count))
            total += count
        print("  models breadsim cannot use: %d;  files left out for their licence text: %d" % (skipped, len(restricted)))
        for path in restricted:
            print("    left out: %s" % path)
    print("\nnew parts: %d" % total)


if __name__ == "__main__":
    sys.exit(main())

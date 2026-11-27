# Component libraries

breadsim reads every file listed in `app/bench_files.cpp` from this folder at
start-up. They come from three places.

## Qucs-S (GPL-2.0-or-later)

Downloaded unchanged from https://github.com/ra3xdh/qucs_s (branch `current`,
directory `library/`) on 2026-11-27:

    Diodes.lib  Diodes_Extended.lib  DiodesSchottky.lib  Z-Diodes.lib
    GeDiodes.lib  LEDs.lib  Varactor.lib  Transistors.lib  BJT_Extended.lib
    MOSFETs.lib  NMOSFETs.lib  PMOSFETs.lib  JFETs.lib

`QucsVDMOS_nmos.lib` and `QucsVDMOS_pmos.lib` are made from Qucs-S's
`VDMOS.lib` and `VDMOS_IR.lib` by `tools/import_models.py`, which keeps each
power MOSFET's threshold, gain and series resistances and writes them as
ordinary MOSFET entries. Most of those models also appear in LTspice's
standard MOSFET library, which is probably where Qucs-S got them.

These are under the GNU General Public License, version 2 or later (the
licence of Qucs-S). If you distribute breadsim together with them, the GPL's
terms apply to these files.

## The Micro-Cap library and the UGR collection, from the ngspice site

`MicroCap_*.lib` and `UGR_*.lib` are made by `tools/import_models.py` from two
archives offered at https://ngspice.sourceforge.io/modelparams.html, fetched
on 2026-11-27:

    model-parameters/MicroCap-LIBRARY.7z   the model library of Micro-Cap 12
    model-parameters/models_ugr.7z         a collection from the University of Granada

The script takes each top-level `.model` statement for a diode, bipolar
transistor, MOSFET or JFET and keeps only the DC parameters breadsim's solver
uses; subcircuits are left out. Each entry's description names the file it
came from.

**Licence: not clear.** These are models published by component makers and
SPICE vendors (Zetex, Philips, Siemens, Diodes Inc., Intusoft and others).
Micro-Cap's own note says "Most models may be freely used and distributed.
Some models are have a restricted license concerning commercial use." Many
files carry "all rights reserved" and no statement about redistribution.
Every file whose text forbids or restricts redistribution or resale was left
out by the script: 27 files of the Micro-Cap library (among them the Central
Semiconductor, Rohm, ON Semiconductor, Motorola, International Rectifier and
General Semiconductor libraries) and 706 files of the UGR collection.

If you hold rights in any of these models and want them removed, open an issue
and they will be taken out. To build breadsim without them, delete the
`MicroCap_*.lib` and `UGR_*.lib` files: the app skips libraries that are not
there.

## What breadsim takes from a model

Only what its solver uses: saturation current, emission coefficient, series
resistance and breakdown for diodes; gain, saturation current and junction
capacitances for bipolar transistors; threshold, transconductance and series
resistance for FETs. The leg order of transistors is not in any of these
libraries: breadsim assumes C-B-E for `BC…` types and E-B-C for the rest,
which is right for common TO-92 parts but not for all. Press **R** on a
transistor to change it.

The fonts in `..` are DejaVu fonts, under their own free licence
(https://dejavu-fonts.github.io/License.html).

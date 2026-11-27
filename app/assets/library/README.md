# Component library

These `.lib` files are the component libraries of the Qucs-S circuit simulator,
downloaded unchanged from https://github.com/ra3xdh/qucs_s (branch `current`,
directory `library/`) on 2026-11-27:

    Diodes.lib  Diodes_Extended.lib  DiodesSchottky.lib  Z-Diodes.lib
    GeDiodes.lib  LEDs.lib  Transistors.lib  BJT_Extended.lib

They are licensed under the GNU General Public License, version 2 or later
(the licence of Qucs-S). They are data that breadsim reads at start-up; if you
distribute breadsim together with them, the GPL's terms apply to these files.

breadsim takes from them the diodes, Zener and Schottky diodes, LEDs and bipolar
transistors, and uses only the DC parameters its solver models. The leg order
of transistors is not in the library: breadsim assumes C-B-E for `BC…` types
and E-B-C for everything else, which is right for common TO-92 parts but not
guaranteed for all of them.

The font `../DejaVuSans.ttf` is DejaVu Sans, under its own free licence
(https://dejavu-fonts.github.io/License.html).

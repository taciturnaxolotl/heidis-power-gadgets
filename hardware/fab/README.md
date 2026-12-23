# Getting quotes: 10 Minis and 10 Midis

Board revisions: Mini r0.9, Midi r0.8. Quote each board as its own order line.
These files are for prices. Don't pay until the checks at the end are done.

## What to upload

| Shop | Board files | Parts list | Placement |
|---|---|---|---|
| JLCPCB | `jlcpcb/<board>/<board>-gerbers.zip` | `<board>-bom-jlcpcb.csv` | `<board>-placement.csv` |
| NextPCB | `nextpcb/<board>/<board>-gerbers.zip` | `<board>-bom-nextpcb.xlsx` | `<board>-placement.xlsx` (its form refuses .csv here) |

## Board settings

| Setting | Mini | Midi |
|---|---|---|
| Size | 20.3 x 34.3 mm | 53 x 30 mm |
| Layers | 4 | 4 |
| Quantity | 10 | 10 |
| Thickness | 1.6 mm | 1.6 mm |
| Copper | 1 oz outer, 0.5 oz inner | same |
| Finish | ENIG (gold), because of the 0.4 mm pitch chip | ENIG |
| Smallest track / gap | 0.10 mm (3.9 mil) | 0.10 mm |
| Smallest hole | 0.3 mm | 0.3 mm |
| **Castellated (half) holes** | **Yes, on the two long edges** | No |
| Colour | your choice | your choice |

Layer order, top to bottom: `F_Cu`, `In1_Cu` (ground), `In2_Cu`, `B_Cu`.

## Assembly settings

- Assemble the **top side only**, turnkey (the shop buys the parts).
- JLCPCB: choose **Standard**, not Economic. Both boards have 0201 parts and a 0.4 mm pitch chip.
- Both boards are under JLCPCB's 70 x 70 mm Standard minimum. If it won't take single boards, choose "Panel by JLCPCB". That can change the quantity and the price.
- Decline part substitutions, or ask to approve each one.
- Say no to firmware loading. You can load it yourself with a WCH-LinkE.

## Parts

- **Left out on purpose:** the Midi's three pin headers (J2, J3, J4), because J2 and J3 go on the underside and are quick to solder by hand. Also the Mini's optional diode D13.
- The Mini's R20 must be rated 1 W. A standard 2010 resistor is 0.75 W.
- C12, C18 and C19 on the Mini, and C13, C14, C17 and C18 on the Midi, must be 25 V parts.
- On the JLCPCB list, a blank part number means match it by manufacturer part number.
- NextPCB list only: `BSS138PW,115` replaces `BSS138W-7-F` (148 to 159 working days there), and `PMEG3020EJ` replaces `PMEG3020EJ,115` ($0.09 instead of $1.87).
- Stock to watch: CH32V003F4P6 (LCSC showed it sold out on Dec 22, 2026) and TPD2S300YFFR (191 left).

## Before you pay

1. In JLCPCB's placement preview, check pin 1 on **every** chip, plus the diodes, LEDs and USB-C port. The rotations are KiCad's, and JLCPCB's part library often needs some turned by 90 or 180 degrees. NextPCB: ask them to confirm orientation.
2. Do the paper check of the Midi on a real breadboard.
3. Have someone experienced look over both layouts.

# Getting quotes: 10 Minis and 10 Midis

Board revisions: Mini r0.10, Midi r0.9. **These replace the r0.9 and r0.8 files, which were for the earlier, dearer boards**. Quote each board as its own order line.
These files are for prices. Don't pay until the checks at the end are done.

JLCPCB's price for 10 of each on 2026-12-23, before shipping and US duty: Mini $248.38, Midi $221.38, $469.76 together, with every part in stock.

## What to upload

| Shop | Board files | Parts list | Placement |
|---|---|---|---|
| JLCPCB | `jlcpcb/<board>/<board>-gerbers.zip` | `<board>-bom-jlcpcb.csv` | `<board>-placement.csv` |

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
- **U5 and U7 on the Mini, and U7, U8 and U9 on the Midi, must be TPS259472ARPWR.** Other TPS25947 versions behave differently and will not work with these resistors and this firmware.
- The Mini's R20 must be rated 1 W. The design calls for 150 Ω. This list uses 180 Ω 1 W because the 150 Ω 1 W part was short. That empties 400 µF from 12 V to about 0.9 V in 200 ms, under the firmware's 1 V limit but with less margin.
- C18 and C19 on the Mini, and C13, C14, C17 and C18 on the Midi, must be 25 V parts.
- D4/D5, R13 and R26/R38 on the Mini, and the two buttons on the Midi, use in-stock equivalents.
- A blank part number means match it by manufacturer part number.

## Before you pay

1. The placement files are corrected for JLCPCB's part library, so they don't match KiCad's rotations. Use them only at JLCPCB. Every part on both boards was checked in its preview on 2026-12-23 (New York time) and sits the right way round. Ask JLCPCB to confirm the placement before production.
2. Do the paper check of the Midi on a real breadboard.
3. Have someone experienced look over both layouts.

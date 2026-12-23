# Heidi's Power Gadget series — Build Spec

**Normative.** One requirement and one value per item. Rationale, reversed decisions and review corrections live in [`design-history.md`](design-history.md) and are not requirements.

*A three-tier family of USB-C PD-powered supplies sharing a design language and a block library.*

---

## 0. Product family

| Tier | Status | Context | Form | Anchor silicon | Output |
|---|---|---|---|---|---|
| **Mini** | **Laid out, not built** — see §6 | Soldered into a project, permanent | Castellated, 20.3×34.3mm, 4-layer, single-sided | HUSB238 + CH32V003 | 3V3 / 5V / 9V / 12V @ 2A |
| **Midi** | **Laid out, not built** — see §4.6 | Prototyping / hackathon handout | Breadboard-straddle, 53×30mm | HUSB238 + CH32V003 | 3V3 + 5V + switched raw |
| **Maxi** | **Architecture concept** | Personal bench instrument | Metal case | Full analog stack | Adjustable CV/CC |

**Reuse:** one PD front-end *block pattern* across all three — same I²C interface, same strap-or-host population choice. HUSB238 (Mini/Midi) and HUSB238A (Maxi candidate) share a vendor and register model. A pattern, not one literal sheet, until each tier's part and population are fixed.

**Design language:** warm/amber, simple retro. Consistent silkscreen and mark across tiers.

**Licensing:** if deriving from CERN-OHL-S or CC BY-SA reference designs, those are copyleft — clean-room anything closed.

---

## 1. MINI — hardware architecture

**Job:** solder it into a project and have correct power on the rail you need, permanently inline, unreachable after install.

### 1.1 Output

| Rail | Source | Rated |
|---|---|---|
| 5 / 9 / 12V | negotiated from the brick, no regulator | **2A** |
| 3V3 | on-module synchronous buck, from whatever rail is negotiated | **2A** |

- **Heat (estimate, not measured):** 3V3 at 2A from 12V dissipates about 1.15W. Hanging in free air, the board would run about 85–120°C above ambient at the buck, which is too hot. Soldered to a host board with generous ground copper (assumed 25°C/W) it is about 40°C above. **Rate 3V3 at 1A in free air, 2A only when soldered down.** 12V at 2A is about 0.53W: 40–55°C above ambient in free air, about 20°C soldered.
- **Published claim:** *up to 2A capability; guaranteed current depends on source contract, input voltage, ambient and thermal validation.*
- **Maximum power 24W** (12V × 2A).
- **12V ceiling** enforced by (a) firmware whitelist on `PDO_SELECT`, and (b) the input eFuse's OVLO. **Not** by VSET, which I²C overrides.
- **12V is an optional PD rail.** The menu offers only rails the source advertises with sufficient current, so an absent 12V PDO is never selectable.
- **No high-voltage legacy protocol.** D+/D− provide BC1.2 and Apple-divider **5V current classification** only.

### 1.2 PD sink — HUSB238

**Part: `HUSB238_002DD`** (C7471904, SOP′ **no**, RDO mismatch → *Next PDO*), the same part as the Midi and the one LCSC stocks. Firmware must verify the contract after every request, which §2.1 already does. `004DD` (mismatch → 5V) also works, but a search of LCSC on 2026-12-23 did not find it. **Never `001DD`/`003xx`** — SOP′ makes the module emulate an e-marker and invite >3A through an unrated cable.

| Pin | Connection |
|---|---|
| VIN | **VBUS directly**, 1µF + 100nF to GND. No series resistor: at 3.1mA a 1kΩ drops 3.1V and holds the chip below its 2.9V UVLO on a 5V source |
| CC1/CC2 | to receptacle through the TPD2S300 (§1.6). PHY internal, no 5.1k |
| D+/D− | to receptacle via **100Ω each** |
| SDA/SCL | MCU, 4.7k pull-ups to 3V3 |
| VSET | **0Ω** → 5V |
| ISET | **0Ω** → 1.25A |
| GATE | **unconnected** |

- **VSET/ISET set the autonomous power-on and MCU-dead state only.** I²C overrides both.
- **Absolute maxima:** VIN/GATE 30V · CC1/CC2 25V · **D+/D− 12V** · VSET/ISET/SDA/SCL 6V. ESD ±6kV HBM. θJA 75°C/W.
- **Supply current 3.1mA**, drawn from VBUS — not from the housekeeping rail.
- **D+/D− series resistance is 100Ω.** These lines carry µA-level DC sensing, not high-speed data. The ceiling is 400Ω: BC1.2 primary detection sources ~0.6V and sinks up to 150µA through both resistors plus the charger's ≤200Ω short, against a 300–350mV threshold. 470Ω is marginal; 1k fails.

#### Register map (I²C `0x08`)

| Addr | Register | Contents |
|---|---|---|
| `0x00` | PD_STATUS0 | `[7:4]` contract voltage: 0=unattached, 1=5V, 2=9V, 3=12V, 4=15V, 5=18V, 6=20V · `[3:0]` contract current |
| `0x01` | PD_STATUS1 | `[7]` CC orientation · `[6]` attached · `[5:3]` PD_RESPONSE (0=none, 1=success, 3=invalid, 4=unsupported, 5=no GoodCRC) · `[2]` 5V contract · `[1:0]` 5V current (default/1.5/2.4/3A) |
| `0x02`–`0x07` | SRC_PDO_5V…_20V | `[7]` DETECT · `[3:0]` available current |
| `0x08` | SRC_PDO | `[7:4]` PDO_SELECT (RW) |
| `0x09` | GO_COMMAND | `[4:0]`: `00001` request · `00100` Get_SRC_Cap · `10000` hard reset |

**Current code (both fields) — nonlinear:**

| Code | A | Code | A | Code | A | Code | A |
|---|---|---|---|---|---|---|---|
| `0000` | 0.50 | `0100` | 1.50 | `1000` | 2.50 | `1100` | 3.50 |
| `0001` | 0.70 | `0101` | 1.75 | `1001` | 2.75 | `1101` | 4.00 |
| `0010` | 1.00 | `0110` | 2.00 | `1010` | 3.00 | `1110` | 4.50 |
| `0011` | 1.25 | `0111` | 2.25 | `1011` | 3.25 | `1111` | 5.00 |

**PDO_SELECT encoding is not sequential:** 5V=`0001`, 9V=`0010`, 12V=`0011`, 15V=`1000`, 18V=`1001`, 20V=`1010`.

**Firmware whitelist:** permit only `0001` / `0010` / `0011`. Reject everything else including reserved codes.

#### Chip behaviours firmware must handle
- **OVP** at 1.2× requested voltage, 50µs debounce. Response is switching off an external PMOS — **this design has none, so the chip's OVP has no effect on the load path.** The input eFuse provides overvoltage disconnect.
- **OTP** autonomously requests 5V regardless of the established PDO, then restores on cooldown. A 12V load can drop to 5V with no firmware involvement.
- **UVP** = requested − 2V, disabled by default.
- **Legacy fallback:** no contract → wait 1.5s → Apple Divider 3, then BC1.2.
- **Dead-battery Rd** present on CC while unpowered.

### 1.3 Power path

```
USB-C ─┬─ ESD (§1.6) ─┬─ HUSB238 VIN
       │              ├─ TPS70933 housekeeping ── 3V3 (MCU, LEDs)
       │              └─ VBUS_SENSE divider
       └─ 1µF ── [eFuse #1: input, OVLO 13.5V] ── protected bus ─┬─ 22µF
                                                                   ├─ TPS54302 buck ─ [eFuse #3] ┐
                                                                   └─ [eFuse #2: raw] ────────────┴─ VOUT
```

**Power-domain split is normative:** the housekeeping LDO, HUSB238 and `VBUS_SENSE` sit **upstream** of the input switch, so an OVLO trip cannot cut the supervisor's power or its ability to report. TPS70933 is 30V-rated and survives a sustained 20V fault.

**All three switches are `TPS259470ARPWR`** (TI eFuse). It blocks reverse current and has the same ratings as the LM73100 it replaces: 23V recommended, 28V absolute. It adds an **adjustable current limit in hardware**, so an overload no longer depends on firmware noticing. LCSC lists it at $0.84 against $1.60 at 1,000. `R_ILM = 3334 / I_LIM`.

**Output survival limit: 20V.** With the module unpowered, OUT is rated to VIN + 20V (absolute maximum VIN + 21V), not 28V. A 24V supply on VOUT can destroy it.

#### Input switch — eFuse #1
| Pin | Value |
|---|---|
| OVLO divider | **100k / 9.76k** → 13.5V nominal (13.0–14.0V worst case) |
| AUXOFF + FLT | tied together → `PG_INPUT`, 10k pull-up to 3V3. Low on undervoltage, overvoltage, overload or overheating |
| ILM | **1.02k 1%** → 3.27A. Never short it to GND: that is a fault on this part |
| ITIMER | 10nF → about 8ms of overload before FLT |
| EN/UVLO | **3V3 via 10k**. On when housekeeping is up. A VBUS divider cannot meet the 5V recommended maximum at 20V and still turn on below 4V |
| dVdt | **3.3nF, 50V** |

**OVLO recovery:** the falling threshold is about 12.3V, so a 12V source running at up to 12.6V may not clear a trip by itself. Firmware requests 5V to clear it, then renegotiates.

Trips in 1.2µs. **Sustained-fault envelope bounded at 20V** — the eFuse's recommended operating maximum is 23V (28V is absolute maximum only), and 20V is the highest rail a firmware fault can request.

#### Raw output switch — eFuse #2
| Pin | Value |
|---|---|
| OVLO divider | **100k / 9.76k** → 13.5V. Single-fault redundancy: acts only if the input switch fails closed. Retained deliberately. |
| AUXOFF + FLT | tied together → `PG_RAW`, 10k pull-up to 3V3 |
| ILM | **1.33k 1%** → 2.5A limit (about 2.25 – 2.75A). Also the current monitor: 10k series to the ADC, 100nF at the pin. TI wants under 50pF directly on ILM, so the 10k sits next to it |
| ITIMER | 10nF → about 8ms |
| EN/UVLO | `EN_RAW` via 10k, pull-down, subject to interlock |
| dVdt | **3.3nF, 50V** |
| OUT | **Schottky GND→OUT** (OUT abs max −0.3V; inductive host loads drive it negative) |

#### 3V3 output switch — eFuse #3
| Pin | Value |
|---|---|
| OVLO divider | **23.2k / 10k** → 4.0V. Guards against a failed buck driving its output high. |
| AUXOFF, FLT | unconnected; firmware checks `VOUT_SENSE` |
| ILM | **1.33k 1%** → 2.5A |
| ITIMER | 10nF |
| EN/UVLO | `EN_3V3SW` |
| dVdt | **3.3nF, 50V** |
| OUT | **Schottky GND→OUT** |

**Why not a discrete P-FET here:** a P-channel body diode conducts drain→source, so a 12V common VOUT walks back into the buck. Back-to-back FETs plus a level shifter is this eFuse built from parts. Its OUT is rated 20V above VIN and blocks reverse at ~5µA unpowered; a TPS22917-class part tops out at 5.5V and would fail.

**`PG_*` is a device-fault indicator**, not an output-voltage tracker: it is low when the switch is off, overvolted, overloaded or overheated. `VOUT_SENSE` checks the output voltage.

#### Soft-start

All three switches use the same `C_dVdt`: **3.3nF**. `SR = 2000 / C(pF)` gives 0.61V/ms typical.

| Output | Ramp, typical | Ramp, slow corner | Inrush into 400µF, typical |
|---|---|---|---|
| 3.3V | 5.4ms | 15ms | 0.24A |
| 5V | 8.3ms | 23ms | 0.24A |
| 12V | 20ms | 54ms | 0.24A |

The slow corner uses the minimum dVdt current (0.81µA against 2.21µA typical). A 12V start into 400µF is within the LM73100 datasheet's own worked example (12V, 470µF, 3.3nF), and the two parts share the dVdt formula. A host that also draws current during the ramp adds dissipation, so start into a 2A load is a prototype test (§6 group D). **PG timeout is 75ms** to clear the slow corner.

#### Housekeeping — TPS70933
30V in, 150mA, SOT-23-5. Always on, upstream of the input switch. Output capacitance limited to **1.5–47µF effective**. EN is left floating, which enables it; it must never be tied to VIN (7V absolute maximum).

**Brownout:** a PD hard reset removes VBUS for up to about a second, which no practical capacitor bridges. The module therefore accepts a reset. The MCU's brown-out reset stays enabled, all enables fall to their pull-downs, and firmware holds the output **off for 1s after every power-on reset**. A source that collapses on overload then cycles slowly instead of hammering the load. The retry counter is lost in this case, and that is accepted.

#### 3V3 buck — TPS54302
4.5–28V in (30V absolute maximum), 3A, 400kHz, SOT-23-6, θJA 119°C/W on a standard board and 57°C/W on TI's. **L = 6.8µH**, **C_OUT = 2×22µF**, C_IN = 10µF + 100nF at the pin. Feedback **100k / 21.5k 1%** with **22pF** across the top: 3.37V typical with no load, 3.23–3.51V over reference and resistor tolerance. At 2A the switch and copper drop up to 0.12V, so VOUT stays between about 3.11V and 3.51V. TI's table uses 22.1k and 47pF. 22.1k let a loaded output fall to about 3.03V. 47pF with DC-derated output capacitors pushed the simulated loop crossover to 100kHz and beyond at the no-host-load corner, above TI's 40kHz guidance; 22pF keeps at least 65° of phase margin in that model. EN floats enabled → **pull-down required**.

- The buck's own limits are 4–6A peak. **eFuse #3 limits the output first**, at about 2.5A.
- Inductor peak at that limit is about 3.2A from 12V, inside the FXL0530-6R8's 4A saturation rating. A fault on the buck side of the eFuse can exceed it until the buck hiccups.
- **10k bleed on the output.** The disabled 3V3 switch can leak into the floating buck output. The feedback pin now sits behind the 100k, so that leakage no longer reaches it directly. ⚠ gate 15.

#### Interlock
`EN_3V3SW` → gate of a small N-FET → drain on the `EN_RAW` node → source to GND. MCU drives `EN_RAW` through **10k series** so the FET always wins.

| `EN_3V3SW` | `EN_RAW` node | Result |
|---|---|---|
| high | forced ~0V | raw off regardless of MCU |
| low | follows MCU | raw under firmware control |
| Hi-Z (reset) | pulled down | both off |

**This is static priority, not bounded break-before-make.** It prevents a steady-state both-on condition; it does not bound transition overlap. **The firmware sequence (§2.1) is the guarantee.**

#### Discharge
150Ω 1W 2010 + N-FET across VOUT, MCU-driven, **hardware-inhibited** by a diode-OR of `EN_RAW` and `EN_3V3SW` into an inhibit FET on the discharge gate.

| Parameter | Value |
|---|---|
| Timeout → fault | 200ms |
| Max host capacitance (published) | **400µF** |
| Firmware pre-check | **refuse to assert discharge above 14V** |
| Qualification energy | **0.26J** (14V into 150Ω for 200ms) |

Without the pre-check, both parts must be qualified at 0.53J / 133mA, since `VOUT_SENSE` is sized for 20V back-drive.

### 1.4 Fail-safe states

Output-off must not depend on firmware starting, so every enable has its safe state set in hardware.

| Node | Requirement |
|---|---|
| `EN_RAW`, `EN_BUCK`, `EN_3V3SW`, `DISCHARGE` | pull-downs |
| TPS54302 EN | floats **enabled** → pull-down 10k–47k mandatory |

With no firmware: VBUS sits at the VSET rail (5V), both output switches open, discharge off, load sees nothing.

### 1.5 Sense networks

| Node | Top | Bottom | Full-scale | Note |
|---|---|---|---|---|
| `VBUS_SENSE` | 33k | 5.6k | 20V → 2.90V | **Upstream** of the input switch, sized for the full fault envelope |
| `VOUT_SENSE` | 33k | 5.6k | 20V → 2.90V | Same values — sized for external back-drive |
| `BUCK_SENSE` | 10k | 5.1k | 3.33V → 1.12V | Valid to ~9.6V at minimum VDD (3.234V) |
| `IMON` | — | 1.33k | 2A → 0.48V | + 10k series + 100nF |

All ADC nodes: 100nF at the pin. Verify source impedance against the ADC sampling requirement.

### 1.6 Protection

| Threat | Handled by |
|---|---|
| Sustained overvoltage 13–20V | Input eFuse OVLO, 1.2µs disconnect |
| Short circuit | eFuse fast trip at about 2× the limit, 500ns, plus a fixed 22.2A trip |
| Sustained overload | eFuse current limit at 2.5A, **in hardware**; firmware then turns the output off (§2.2) |
| Another supply on VOUT | eFuse blocks reverse current. Survives up to **20V**, powered or not |
| Supply wired backwards on VOUT | Schottky only. **Survives a brief slip, not a strong supply left connected** |
| 12V on the SWIO pad | N-FET pass switch (below) |
| Negative VOUT transient | Schottky GND→OUT on both output paths |
| ESD on CC | TPD2S300 port protector |
| ESD on VBUS | 1µF 50V at the connector + ESDA25P35-1U1M |
| ESD on D+/D− | ESD5B5.0ST1G on the chip side of each 100Ω |

**CC — TPD2S300.** Its connector side tolerates 24V and is rated ±8kV contact. Its chip side is clamped to 8V maximum, against the HUSB238's 25V limit. It presents 5.1k Rd while unpowered, so a dead module still attaches, and runs from the 3V3 rail with VM tied to VPWR. VBIAS needs 0.1µF rated 50V.

**VBUS — charge sharing.** An 8kV contact strike carries 1.2µC (150pF × 8kV). Into the 1µF connector capacitor that is about 1.2V, or 4V if DC bias has cut it to 0.3µF. From a 20V fault rail that peaks near 24V, inside the eFuse's +28V, and a negative strike stays near −4V against −15V. The diode takes the fast edge. This assumes the capacitor sits at the connector, ahead of every branch. ⚠ Confirm on the bench (§6 group D).

**SWIO guard.** SWIO is not 5V tolerant and sits next to VOUT, so one solder bridge would kill the MCU. A BSS138W sits in series: gate at 3V3, source to the MCU, drain to the pad, 2.2k pull-up on the MCU side. The FET turns off when the pad rises above about 2V, so the MCU never sees more than 3V3. ⚠ gate 29: confirm that a WCH-LinkE programs through it.

**Firmware cannot brick the board.** Firmware never remaps PD1 (SWIO) or disables debug, and every enable has a pull-down. If a bad build does lock the programmer out, WCH-LinkUtility's *Clear All Code Flash by Power Off* erases the chip while the programmer controls its power.

**Quantified non-threats**, recorded so they are not re-litigated: a 12V/2A load switched off through ~1µH of cable stores 2µJ → ~2V on 1µF. Hot-plug always starts at vSafe5V, so ringing peaks near 10V. The relevant standard is **IEC 61000-4-2 (ESD)**, not 61000-4-5 surge.

### 1.7 Component values

| Item | Value |
|---|---|
| HUSB238 VIN | 100nF at the pin, sharing the 1µF 50V connector capacitor. No series resistor |
| Upstream bulk | **1µF X7R 50V 0805 at the connector** — also absorbs VBUS ESD charge (§1.6). Keep upstream total ≤ 4µF |
| Protected-bus bulk | 22µF X7R 25V (~11µF effective at 12V) |
| Buck C_IN / C_OUT | 10µF + 100nF 50V / 2×22µF **25V** (a lower rating loses too much capacitance to DC bias) |
| TPS70933 | 1µF in, 10µF out (within 1.5–47µF effective) |
| TPS259470A ×3 | 1µF at IN and OUT each, 3.3nF on dVdt, 10nF on ITIMER. #1's IN shares the connector capacitor |
| TPD2S300 | 0.1µF 50V on VBIAS, 1µF on VPWR |
| Decoupling | 100nF per IC |
| I²C pull-ups | 4.7k |
| PG pull-ups | 10k |
| LED series | 3× (one per charlieplex pin) |

**Derate every ceramic for DC bias.**

### 1.8 MCU pin map — CH32V003F4P6, TSSOP-20

**16 usable, 16 assigned, no spare.** 24MHz internal HSI.

| Pin | Port | Signal |
|---|---|---|
| 5 | PA1 | `VBUS_SENSE` (ADC A1) |
| 6 | PA2 | `VOUT_SENSE` (ADC A0) |
| 14 | PC4 | `BUCK_SENSE` (ADC A2) |
| 19 | PD2 | `IMON` (ADC A3) |
| 11 | PC1 | `SDA` (I²C1 default) |
| 12 | PC2 | `SCL` (I²C1 default) |
| 15 / 16 / 17 | PC5 / PC6 / PC7 | `LED_A/B/C` charlieplex |
| 13 | PC3 | `BUTTON` |
| 10 | PC0 | `EN_RAW` |
| 8 | PD0 | `EN_BUCK` |
| 20 | PD3 | `EN_3V3SW` |
| 1 | PD4 | `DISCHARGE` |
| 2 | PD5 | `PG_RAW` |
| 3 | PD6 | `PG_INPUT` |
| 18 | PD1 | **SWIO — reserved, never repurpose** |
| 4 | PD7 | **NRST — left at default** |

- I²C uses its **default** mapping. The `SCL_1` remap lands on PD1 and would cost SWIO.
- Per-pin ±25mA absolute max, 8mA recommended. Charlieplex at ~25% duty needs ~8mA instantaneous — **verify brightness at 8mA** (gate 27). Total VDD limit 80mA.
- Any further signal costs NRST or forces QFN-28.

### 1.9 Housekeeping budget

WCH publish no maximum IDD, only typicals. This budget uses **typical × 1.5**, stated explicitly.

| Item | Budget |
|---|---|
| MCU @24MHz HSI | 7.0mA (4.6mA typ × 1.5) |
| LEDs (charlieplexed, one lit) | 2.0mA |
| I²C pull-ups | 1.4mA |
| PG pull-ups (2× 10k) | 0.66mA |
| **Total** | **≈11mA** |

At 12V in: **96mW**, ~24°C rise even at a pessimistic 250°C/W. 13× margin against the 150mA rating. HUSB238's 3.1mA is **not** in this budget — it draws from VBUS.

### 1.10 UI

- **Tap** steps 3V3 → 5V → 9V → 12V, **skipping rails the source cannot supply**. **The first tap turns the output off**, and the choice blinks. After 1s with no tap it is applied and goes solid. Stepping from 3V3 to 12V therefore never puts 5V or 9V on the load.
- **A new module gives no output** until someone picks a voltage.
- **Something else is already powering VOUT:** before turning on, firmware checks `VOUT_SENSE`. If a voltage is there, the output stays off and red double-blinks.
- **Long press (2s)** toggles the lock. Also the **fault-clear gesture** — taps are disabled while locked, so a tap-based clear would be unreachable. Clearing does not unlock.
- **Four amber LEDs** silkscreened `3V3 5V 9V 12V`, one lit at a time. **One red fault LED**, set apart so it never reads as a fifth rail.

| Indication | Meaning |
|---|---|
| amber alone | selected, negotiated, delivered |
| red + amber | the rail went away after selection, or a saved selection is unavailable |
| amber blinking | choice not applied yet, output off |
| red alone | protection trip |
| red double-blink | another supply is on VOUT |

- **Saved-but-unavailable selection:** hold output disabled, blink the saved rail's amber, light red. **Never silently substitute.** The selection stays saved and comes up on a capable source without reconfiguration.
- Charlieplexing is invisible to the user: only one amber is ever lit, and red + amber is time-multiplexed at ~1kHz. Mixed forward voltages are safe because the minimum series pair (1.8V + 1.8V = 3.6V) exceeds the 3.3V rail — **this would not hold at 5V**.

### 1.11 Layout

- **20.3 × 34.3mm, four-layer, TOP SIDE ONLY.** The original 15 × 26mm target has 390mm² and the parts need about 590mm² with their courtyards, so they cannot fit on one side of it. A castellated module reflows flat onto the host; bottom-side parts would collide. The bottom layer is uninterrupted ground and thermal copper.
- 0201 passives; 102 parts. Layers: top parts and signals, ground, signals and power, ground.
- JLCPCB standard rules: 0.1mm clearance, 0.13mm tracks, 0.3mm via holes in 0.5mm pads.
- Calculated copper loss at 2.8A is about 0.12W from the connector to VOUT, assuming 1oz outer and 0.5oz inner copper.
- **Castellations: six per long edge at 2.54mm pitch, 1.0mm holes.** Power edge: 3 × VOUT, 3 × GND. Programming edge: SWIO, then 5 × GND.
- The earlier 20 positions at 1.27mm cannot be made at JLCPCB, which wants 0.6mm between holes and 3mm (preferably 5mm) from a hole to the board corner. 2.54mm is also easier to solder by hand.
- Connector at one short end. USB-C insertion force lands on the module's own joints, so the five GND pads on the programming edge double as anchors. There are no anchors beside the connector.
- The TPD2S300's pads sit 0.17mm apart, so the board's copper clearance rule must be 0.15mm or less. Its unused FLT output is tied to GND, which gives the enclosed GND ball a way out.
- Keep the buck hot loop tight and away from the ADC dividers.
- Group config and power castellations on **different edges**.
- **Programming: SWIO + GND on top-side test pads** — castellations get buried by host routing. Program with USB-C attached so the module self-powers; the programmer supplies SWIO and GND only.

---

## 2. MINI — firmware

### 2.1 Switching sequence

```
COMMON PRELUDE
  read VOUT_SENSE; if above 1.0V with both paths never enabled → refuse, red double-blink
  disable both paths
  → wait 1ms for turn-off
  → verify VOUT ≤14V before asserting discharge   (else fault)
  → assert discharge
  → verify VOUT < 1.0V                            (200ms timeout → fault)
  → deassert discharge
  → verify no rebound for 10ms

RAW BRANCH (5 / 9 / 12V)
  → write PDO_SELECT, then GO_COMMAND = 00001
  → poll PD_STATUS1[5:3]; treat PD_RESPONSE as advisory
  → CONFIRM PD_STATUS0 reports the rail requested   (mandatory on 002DD)
  → verify VBUS_SENSE within ±5% of expected
  → enable raw switch
  → confirm VOUT_SENSE in band AND PG_RAW asserted

3V3 BRANCH
  → qualify the active contract against the 3V3 budget
  → if insufficient, request a suitable PDO over I²C and re-verify
  → if still insufficient → refuse, red LED
  → enable the 3V3 buck
  → verify BUCK_SENSE
  → enable 3V3 switch
  → confirm VOUT_SENSE between 3.0V and 3.6V

LEGACY BRANCH (no contract ~2s after attach)
  → read PD_STATUS1: 5V_VOLTAGE must be 1
  → 5V_CURRENT gives the classification
  → permit ONLY the 5V rail
  → qualify 3V3 against the classification
  → enable raw switch, confirm VOUT_SENSE and PG_RAW
```

**Completion is judged on attached state, contract voltage/current and stable VBUS under a deadline.** `PD_RESPONSE` freshness and clearing semantics are unproven, so it is advisory only.

**Every PG test must be qualified by VIN-valid.** `PG_RAW` and `PG_INPUT` are only meaningful while that switch's local VIN is present; with VIN absent, PG is high-impedance and reads high through its pull-up.

| Parameter | Value |
|---|---|
| Turn-off wait | 1ms (based on a 4.5µs *typical*; no maximum published — ⚠ gate 25) |
| Discharge threshold | VOUT < 1.0V |
| Discharge timeout | 200ms |
| Rebound check | 10ms |
| Contract settle poll | up to 500ms |
| ADC acceptance band | ±5%, except the 3V3 output: 3.0–3.6V |
| PG timeout after enable | 75ms |
| Output hold-off after power-on reset | 1s |

**Continuous monitoring:** poll `VBUS_SENSE` and `PD_STATUS0` while running. An unrequested contract change is a fault (HUSB238 OTP can drop the rail to 5V unprompted).

### 2.2 Overload trip

**The eFuse limits current in hardware.** `R_ILM` = 1.33k gives 2.5A typical, and TI specifies ±10% above 1A, so the limit falls between about 2.25A and 2.75A. Past it the eFuse holds the current, `PG_RAW` falls after about 8ms, and firmware turns the output off and follows §2.4. If firmware is hung, the eFuse overheats, shuts itself off and retries by itself.

| Rated | Nominal limit | Window | Copper qualified |
|---|---|---|---|
| **2A** | **2.5A** | **2.25 – 2.75A** | **≥2.8A** |

- **2.8A is a CONTINUOUS requirement** for castellations, copper, connector and both series switches at maximum R_ON (about 45mΩ each): 0.36W at 2A, 0.70W at 2.8A.
- `IMON` is a measurement, for firmware and for debugging. It is not the protection.
- **Contract current qualifies or refuses; it never raises the limit.**
- **Source-limited faults:** `VBUS_SENSE` below band for >100ms while enabled → fault. ⚠ gate 6b for thresholds.

### 2.3 Source qualification

`available_3V3 = (V_min × I_advertised × η_min − P_internal) / 3.3V`, using minimum source voltage (−5%), advertised current, and internal consumption.

**Raw 2A requires a contract of ≥2.25A** — housekeeping and the HUSB238 draw in parallel with the load, so a 2.0A contract cannot supply a 2.0A output. Smaller contracts still turn on, at a lower rating:

| Contract | Raw rail behaviour | Usable current |
|---|---|---|
| ≥2.25A | enable | 2A |
| 1.0A to 2.25A | enable, derated | contract − 0.25A |
| <1.0A | skip the rail in the menu | none |

This matters because 20W chargers are common: they offer at most 2.22A at 9V and 1.67A at 12V, and requiring 2.25A would refuse both. The module cannot throttle and the 2.5A limit does not move, so in the derated band **the source's own current limit protects the cable**, and the source-sag fault (§2.4) turns the output off. The derating is documented, not shown on the LEDs. The 3V3 rail keeps its qualify-and-refuse rule.

| Legacy `5V_CURRENT` | Classified | 3V3 available (4.75V corner) | Verdict |
|---|---|---|---|
| `00` | 500mA | ≈0.61A | refuse 2A |
| `01` | 1.5A | ≈1.90A | refuse 2A |
| `10` | 2.4A | ≈3.1A | 2A ✓ |
| `11` | 3A | ≈3.9A | 2A ✓ |

The same power-based rule applies to PD contracts — a 9V or 12V PDO may advertise as little as 0.5A. Qualify on `V × I`, never on voltage alone.

⚠ gate 26: η_min is assumed 0.9; no guaranteed worst-case efficiency bound is established.

### 2.4 Fault policy — single normative table

*Every other reference to latching, retrying or recovery defers to this table.*

| Fault | Detected by | Immediate action | Retry | Clear |
|---|---|---|---|---|
| Overload | `PG_RAW` low (about 8ms) | already limited; disable output | 3× | long press |
| Short | PG de-assert + VOUT low | switch already latched | 3× via EN toggle | long press |
| OVLO (input) | `PG_INPUT` low + `VBUS_SENSE` high | switch already open | auto — OVLO self-recovers on hysteresis; firmware re-verifies before enabling | — |
| Thermal | PG de-assert | switch already latched | 3× (5s backoff gives cooldown) | long press |
| `CONTRACT_LOST` | PD_STATUS0 changed unrequested | disable output | 3× | long press |
| Source sag | `VBUS_SENSE` below band >100ms | disable output | 3× | long press |
| Discharge timeout | VOUT high after 200ms | abort, stay off | no | long press |
| Watchdog hang | IWDG reset cause on boot | output off via pull-downs | 3× consecutive | long press |
| Contract insufficient | qualification | refuse to enable | n/a — a refusal, not a fault | re-plug / reselect |

**Rules for every row:**
- Retry budget is **shared and consecutive**, backoff 100ms / 1s / 5s, counter in `.noinit` RAM behind a magic word.
- Counter **decays to zero after 60s** of stable operation, so unrelated faults never accumulate.
- **4th consecutive attempt latches** — red LED, output off.
- **A latch does not survive a power cycle.** `.noinit` is lost on true power removal, so re-plugging gives a fresh budget. Deliberate: unplugging is the one recovery every user can perform. A persistent fault re-latches within three attempts.
- **Watchdog:** enable IWDG, kick **only from the main loop**, period well under the copper's thermal time constant at 2.8A. Read the reset-cause flag on boot.

### 2.5 Persistence

Two **page-aligned** 64-byte pages, four 16-byte records each, copy-forward.

| Offset | Field | Width |
|---|---|---|
| 0 | `seq` | u16 LE |
| 2 | `voltage` | u8 (0=3V3, 1=5V, 2=9V, 3=12V) |
| 3 | `lock` | u8 |
| 4 | reserved (0xFF) | 8B |
| 12 | `crc16` | u16 — CRC-16/CCITT-FALSE over offsets 0–11 |
| 14 | `commit` | u16 — erased 0xFFFF, written 0x0000 **last** |

- Valid ⇔ commit == 0x0000 **and** CRC matches **and** every field in range.
- Newest ⇔ greatest `seq` by signed 16-bit modular compare `(int16_t)(a−b) > 0`.
- **Copy-forward:** page A full → write and commit into page B → *then* erase A. A valid record exists at every instant.
- Any invalid or torn read → **5V, unlocked, output disabled**.
- Save on lock and on selection settling ~1–2s. Never per tap. Flash endurance 10k min / 80k typ.
- ⚠ gate 19: exact WCH erase/program calls, linker reservation, interrupts disabled with IWDG kicked immediately prior, minimum programming VDD (2.8V), read-back verification. A 16-bit program is *short*, not atomic against power loss.

---

## 3. MINI — acceptance criteria

*The user-facing datasheet. **TBD** entries require bench measurement (§6 group D).*

| | 3V3 | 5V | 9V | 12V |
|---|---|---|---|---|
| Source for full 2A | contract ≥2.25A, or legacy ≥2.4A | contract ≥2.25A | 9V PDO ≥2.25A | 12V PDO ≥2.25A |
| Source to turn on | qualify-and-refuse | contract ≥1.0A | 9V PDO ≥1.0A | 12V PDO ≥1.0A |
| Output voltage | 3.3V ±TBD% | source rail less path drop | " | " |
| Rated continuous | up to 2A, contract-limited | 2A | 2A | 2A |
| Overload limit nominal | 2.5A | 2.5A | " | " |
| Limit window | 2.25 – 2.75A | 2.25 – 2.75A | " | " |
| Another supply on VOUT | survives to 20V | " | " | " |
| Path drop @2A (max R_ON) | regulated | 179mV | " | " |
| Ripple | TBD — specify at 20MHz BW | passes source ripple | " | " |
| Turn-on ramp / overshoot | 0.61V/ms typical (§1.3), overshoot TBD | TBD | " | " |
| Load-step response | TBD | TBD | " | " |
| Max capacitive load | 400µF | 400µF | " | " |
| Reverse-drive | blocked; Schottky fitted | same | " | " |
| Ambient derating | 2A to ~70°C (vendor curve — validate on our copper) | TBD | " | " |

**Also published:** maximum 24W · **not a guaranteed 3A device** · faults auto-retry 3× then latch until a long press · a latch clears on power cycle.

---

## 4. MIDI — draft hardware spec

**Job:** a breadboard supply to hand out at a hackathon. It should be hard to use wrong and very hard to kill. **Toughness comes before price:** the earlier under-$5 target is dropped (2026-12-23).

**Plug it in and 5V and 3V3 work.** That part has no firmware in it. A small MCU handles only the RAW rail and the voltage choice.

### 4.1 Outputs

| Rail | Source | Limit | Default |
|---|---|---|---|
| 5V | TPS54302 buck | 1A typical (0.85 – 1.15A) | its slide switch |
| 3V3 | TPS54302 buck | 1A typical (0.85 – 1.15A) | its slide switch |
| RAW | the charger, 9V or 12V | 1A typical (0.85 – 1.15A) | **always off at power-up** |

- **Each rail has its own `TPS259470A` eFuse.** A short or overload on one leaves the others running, as long as the charger keeps up.
- **RAW does not offer 5V.** The board has a 5V rail already, and a 5V input would pull that rail below 5V.
- **All three rails at 1A can exceed a 20W charger.** It then cuts out and restarts; nothing is damaged.

### 4.2 Using it

| Control | Does |
|---|---|
| 5V and 3V3 slide switches | turn each breadboard rail on or off |
| **VOLTS** button | picks 9V or 12V for RAW. **Turns RAW off first**; it stays off until RAW is pressed |
| **RAW** button | turns RAW on or off |

| Light | Means |
|---|---|
| green beside a rail | that rail has power, from this board or anything else |
| red beside a rail | overload, overheating, or another supply is pushing into it |
| amber 9V / 12V | what the charger is actually giving |
| amber "5V only" | weak charger: RAW is unavailable and 5V may sag |

RAW needs two buttons for a voltage change, so one bump cannot put 12V on a 9V part. If the charger has no 12V, firmware skips it. RAW refuses to start while `RAW_SENSE` shows another supply on the header, or after a fault until the button is pressed again.

**Why not a slide switch for the voltage:** HUSB238 reads VSET live with a 2ms debounce. Moving a slide switch would change RAW while a circuit is attached, and between positions it would ask for whatever the resistors add up to.

### 4.3 Power path

```
USB-C ─ TPD2S300 (CC) ─ HUSB238
  VBUS ─┬─ TPS54302 ─ [eFuse 1A, OVLO 5.9V] ── 5V
        ├─ TPS54302 ─ [eFuse 1A, OVLO 4.0V] ── 3V3
        ├─ [eFuse 1A, OVLO 13.5V, EN from MCU] ── RAW
        └─ HT7533-1 ── 3V3_HK (MCU, CC protector, switches, fault LEDs)
```

- **With no firmware:** VSET 6.04k asks for 9V, and `HUSB238_002DD` falls back to the next lower voltage. RAW stays off through its pull-down.
- ISET 4.53k asks for 1.5A. Firmware reads the charger's offers over I²C.
- Everything on VBUS is rated for a sustained 20V: TPS54302 28V, HT7533-1 30V, HUSB238 30V absolute maximum, eFuse 23V.
- **eFuse values:** `R_ILM` 3.32k, dVdt 3.3nF (0.61V/ms), ITIMER open. OVLO dividers are 39k/10k (5V), 23.2k/10k (3V3) and 100k/9.76k (RAW), so a failed buck cannot put 9V on the 5V rail.
- **Buck values:** 5V uses 100k / 13.3k 1%, 33pF and 10µH (5.08V typical). 3V3 uses 100k / 22.1k 1%, 22pF and 6.8µH. The feedforward capacitors are smaller than TI's table for the reason in §1.3. Each buck has 4.7µF + 100nF at VIN and 2×22µF 25V at the output. Each eFuse has its own input capacitor, as TI asks.
- Input capacitance is about 10.6µF nominal. ⚠ Check the inrush at attach against USB's 10µF.

### 4.4 What it survives

| Mistake | Result |
|---|---|
| Short any output, for any time | eFuse limits, overheats, retries. Red light |
| Another supply up to **20V** on any output, board on or unplugged | blocked. Red light if the board is on |
| 12V on the SWIO pad | blocked by the same guard as the Mini (§1.6) |
| Charger stuck at 20V | 5V and 3V3 keep working, RAW stays off |
| CC pins shorted to VBUS in a worn plug | TPD2S300 blocks up to 24V |
| Bad firmware | 5V and 3V3 unaffected, RAW off, reflash over SWIO |
| **More than 20V on an output** | ⚠ **not protected** |
| **A strong supply wired backwards and left on** | ⚠ Schottky only; may fail |
| **Board plugged in back to front** | ⚠ the board survives, but **the user's circuit gets the wrong rail and polarity**. A layout problem, §4.5 |

These are design targets from datasheet ratings. None has been tested.

### 4.5 Connections

- **Board: 53 × 30mm, four-layer, parts on top.** The breadboard pins point down from the underside.
- **Left pins: 5V and GND. Right pins: 3V3 and GND.** Each side is a 2×2 block, so the board stands on eight pins and does not rock.
- **Rail spacing:** 47.5mm between the outermost rails and 42.4mm between the innermost. This follows published measurements of common breadboards, which vary by about 0.5mm a side. ⚠ Try it on real breadboards with a 1:1 paper print before ordering.
- **RAW on its own 3-pin header, GND / RAW / GND**, away from the breadboard pins and safe to plug in backwards.
- **Layout must make back to front hard:** the USB-C end overhangs the end of the breadboard, `+` and `−` are printed above the pins, and the underside says which end hangs off. From the USB end at the top, both sides run `+` then `−`, so the breadboard must be turned to match. The pins cannot be keyed electrically.
- Test points on every rail, VBUS and GND. SWIO and GND on pads.

### 4.6 Open

| Item | Needed |
|---|---|
| Price | about $4.55 of parts at 1,000 boards (below), down from $5.20. PCB and assembly still to be priced |
| CC protector | LCSC had only 191 TPD2S300; a 1,000-board run needs another source |
| Board fit | paper-print check of the rail spacing, overhang, back-to-front trial with real people |
| Thermal | both bucks at 1A from 12V; eFuse in a sustained short |
| Firmware | RAW and voltage choice only |

| Parts, LCSC list price near 1,000 (Nov–Dec 2026) | |
|---|---|
| 3× TPS259470A | $2.53 |
| 2× TPS54302 (500+ price) | $0.32 |
| HUSB238 | $0.29 |
| TPD2S300 | $0.28 |
| CH32V003 (500+ price) | $0.17 |
| 2 inductors, USB-C, LDO, 2 slide switches | $0.46 |
| Passives, LEDs, diodes, buttons, headers (**estimate**) | $0.50 |
| **Total** | **about $4.55** |

The first draft's output stage (2× SY6280, TPS259631, P-FET) costs about $0.60 instead of $2.53. Its 5V and 3V3 outputs die above 6V.

---

## 5. MAXI — architecture concept

**Goals:** one channel done extremely well — clean, accurate, scriptable. Adjustable CV/CC + 4-wire remote sense. Amber/retro swappable front panel. USB-C + BLE + WiFi. Metal case.

```
Wide input → Pre-reg (tracking buck) → Linear pass → Output (relay + sense)
                    ▲                        ▲              │
                    │ DAC setpoints          │ analog CV/CC │ force/sense
                 Control MCU ←──── ADC readback ────────────┘
                    │ SPI
                 Comms MCU (ESP32-S3)
```

**Core principle:** the fast regulation loop is analog and firmware-independent. MCUs set references and read back, never sitting inside the loop. Default state of everything is disconnected.

### Blockers before any part selection
- **Buck vs buck-boost.** 9–36V in cannot make 30V out. Constrain V_out,max as a function of V_in, raise minimum V_in, or accept buck-boost.
- **Input ORing.** PD sink and DC jack are **not** simply parallel — needs ideal-diode ORing, defined priority, backfeed limits.
- **Wide input is not yet decoupled from PD wattage** — a PD-fed Maxi remains bounded by contract wattage until the numeric envelope exists.
- **Rated output current, power, short-circuit duration, ambient and cooling envelope** — none stated.
- **Floating vs earth/input/USB-referenced output** — decides whether the power path and comms need isolation, and changes everything downstream.
- **Pass-device DC SOA** and tracking-failure clearing time.
- Quantitative bounds: noise bandwidth, accuracy, transient response, remote-sense compensation, reverse-energy tolerance, OVP/OCP.
- **"Relay = true disconnect" is overstated** — sense lines, bleed resistor, ESD devices and semiconductor paths remain connected. Enumerate what stays attached.

### Test plan (once built)
Short output at max current · reverse-connect · overvolt past armed OVP · yank a sense lead · force 0V with tracking inhibited · hang firmware · power-cycle. Confirm each response and fault indication.

---

## 6. Gate table — the single authority

Status is derived only from this table. An open gate in group C, D or E does not block schematic capture; an open gate in group A does.

### A. Schematic-capture blockers
| # | Gate | Status |
|---|---|---|
| 1 | Overvoltage path | ✅ input eFuse, OVLO 13.5V |
| 2 | Input disconnect topology | ✅ no PMOS |
| 3 | OVLO arbitration | ✅ one disconnect element |
| 8 | Interlock circuit | ✅ N-FET static inhibit |
| 9 | MCU-less population | ✅ deleted — MCU-only |
| 12 | ADC / IMON networks | ✅ dividers and clamp topology specified |
| 17 | MCU pin map | ✅ 16 of 16, no spare |
| 18 | Discharge inhibit circuit | ✅ diode-OR inhibit |
| 4c | CC ESD network | ✅ TPD2S300, §1.6 |
| 20b | VBUS ESD network | 🟡 charge-sharing analysis in §1.6; bench confirmation in group D |
| 22 | Switch inrush / dVdt | ✅ 3.3nF on all three, PG timeout 75ms |
| 23 | Housekeeping hold-up + brownout | ✅ accept the reset, 1s off after power-on |
| 24 | IMON clamp | ✅ not needed: ILM is limited inside the TPS259470A |

### B. BOM-freeze blockers
| # | Gate | Status |
|---|---|---|
| 11 | Capacitors | ✅ specified, DC-bias derated |
| 14 | Area envelope | ✅ 20.3×34.3mm, 4-layer, top-only |
| 1b | Continuous path qualification | 🟡 eFuse fitted, so 2.8A instead of 3.4A; still needs measuring on final copper |
| **15** | **Disabled-buck leakage** | 🔴 **OPEN** — no guaranteed off-state leakage maximum; a Zener does not bound it either |
| **13b** | **Discharge FET + clamp selection** | 🔴 **OPEN** — exact parts from pulse and SOA curves at 0.26J |
| 28 | TPS259470A land pattern | ✅ drawn from TI 4225183, in `hardware/libs/Library.pretty` |
| **32** | **HUSB238 exposed pad** | 🟡 KiCad's default footprint has a 1.8 × 2.5mm pad; check it against Hynetek's package drawing before ordering |
| **29** | **SWIO guard** | 🟡 confirm programming and debugging through the FET |
| 30 | 3V3 buck supply | ✅ TPS54302: about 32,000 at LCSC on 2026-12-22 |
| **31** | **CC protector supply** | 🟡 LCSC had only 191 TPD2S300 in its latest listing. Fine for prototypes; a 1,000-board run needs another source |
| **5b** | **Inductor saturation** | 🟡 4A against about 3.2A peak; check during a hard short |

### C. Firmware-release blockers
| # | Gate | Status |
|---|---|---|
| 6 | Overload limit | ✅ 2A rated, 2.5A nominal, 2.25–2.75A, in hardware |
| 7 | 3V3 qualify-and-refuse | ✅ decision taken |
| 21 | Legacy 5V branch | ✅ thresholds at the −5% corner |
| 4d | 3V3 cold-boot renegotiation | ✅ may request a better PDO |
| 10b | Fault / lock UX | ✅ unavailable-selection boot, long-press clear |
| **6b** | **Source-limited fault thresholds** | 🟡 rule stated; values to write |
| **25** | **Switch turn-off wait** | 🟡 1ms against a typical-only 4.5µs; measure |
| **26** | **Buck η_min** | 🟡 0.9 assumed; measure at each input voltage |
| **27** | **LED brightness at 8mA** | 🟡 check on the prototype |
| **19** | **Flash implementation contract** | 🟡 architecture settled; WCH API, linker, interrupts, min-VDD outstanding |

### D. Prototype qualification (never blocks capture)
ESD residual at every protected pin · 20V applied to VOUT with the module on, off and unplugged · 12V on the SWIO pad · ILM reading through the 10k filter · start-up into 400µF plus a 2A load · buck thermal on final copper at 5/9/12V in · hot-plug transient · discharge into 400µF and into a live host · MCU current at 24MHz · acceptance-table measurements (ripple, ramp, overshoot, load step). · 3V3 load step and loop response with 0, 100 and 400µF hosts · eFuse OUT undershoot during a hard short (simulation goes past −2V with a 10cm lead) · board temperature in free air and soldered, against the §1.1 estimate

### E. Product release
All acceptance TBDs measured and published · all group D tests passed · HUSB238 Rev 2.5 obtained, diffed against Rev 2.0, normative reference re-pinned.

---

## 7. Normative references

- **HUSB238 Data Sheet Rev 2.0** (01/2021) — [mirror](https://cdn-learn.adafruit.com/assets/assets/000/125/150/original/husb238_datasheet_full.pdf). All datasheet citations refer to this revision. ⚠ Rev 2.5 is advertised; obtain and diff (gate E).
- **HUSB238 Register Information Rev 1.1** — [SparkFun](https://cdn.sparkfun.com/assets/0/9/8/a/a/USB_PD_Sink_HUSB238_Registers.pdf) · [Hynetek](https://en.hynetek.com/uploadfiles/site/219/news/eb6cc420-847e-40ec-a352-a86fbeedd331.pdf)
- Driver references — [Adafruit_HUSB238](https://github.com/adafruit/Adafruit_HUSB238) · [CircuitPython](https://github.com/adafruit/Adafruit_CircuitPython_HUSB238) · [ltyridium/HUSB238-lib](https://github.com/ltyridium/HUSB238-lib)

---

## 8. Parts

| Role | Part | LCSC | Package |
|---|---|---|---|
| PD sink | HUSB238 `002DD` (`004DD` also works) | C7471904 | DFN-10 3x3 |
| MCU | CH32V003F4P6 | C5187096 | TSSOP-20 |
| Housekeeping LDO | TPS70933DBVR | C89347 | SOT-23-5 |
| 3V3 buck | TPS54302DDCR | C311983 | SOT-23-6 |
| Switches ×3 | TPS259470ARPWR | C3662799 | VQFN-10-HR 2x2 |
| USB-C, 5A | TYPE-C-31-M-12 | C165948 | SMD |
| CC protector | TPD2S300YFFR | C2650411 | DSBGA-9 |
| VBUS ESD | ESDA25P35-1U1M | TBD | 1610 |
| D+/D− ESD ×2 | ESD5B5.0ST1G | TBD | SOD-523 |
| SWIO guard | BSS138W + 2.2k | TBD | SOT-323 |
| Schottky ×2 | GND→OUT clamp | TBD | SOD-323 |
| Discharge FET + 150Ω 1W | SOA-selected | TBD | SOT-23 + 2010 |
| Interlock / inhibit FETs | BSS138W ×2, plus BAT54CW for the inhibit OR | TBD | SOT-323 |
| Inductor | 6.8µH, FXL0530-6R8-M (3.5A rated, 4A saturation) | C177249 | 5.4×5.2mm |
| LEDs | 4× amber, 1× red, matched Vf ≥1.8V | TBD | 0402 |

**Other tiers:** HUSB238A (C24833806, QFN-16, EPR 48V/5A, PPS) · INA226 (C49851) · TPS55288 / MP28167 buck-boost.

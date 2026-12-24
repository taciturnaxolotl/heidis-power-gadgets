# Simulations

Run on 2026-12-23. None of this replaces a bench test.

**These were run on Mini rev 0.8 and Midi rev 0.8.** Later changes and what they affect:
- The Midi's 5V rail is now 4.95V, not 5.08V, so its voltages below sit about 0.13V lower.
- The Mini's 3V3 regulator circuit is the same, but both boards have been laid out again and the Mini has one output chip in the path instead of two. The heat results are only a guide.
- The output chips are now TPS259472A. The short-circuit model used only their shared current limit and ratings, so it still applies.

## Regulator (`regulator.png`)
TI's own TPS54302 transient model (SLVMBL9), run in ngspice with `hardware/scripts/sim/regulator.py`. It includes the feedback network, inductor and output capacitors, but not temperature or board parasitics.

| Test | Result |
|---|---|
| Startup at full load into 400µF | Smooth, about 5.7ms, no overshoot to speak of (3.40V and 5.13V peak) |
| Mini 3V3, 0.2A → 2A → 0.2A at 1A/µs, typical capacitors | 3.15V to 3.62V |
| Same, worst-case capacitors (18µF left of 44µF) | 3.06V to 3.70V, above 3.6V for about 10µs |
| Mini 3V3, 0.1A → 0.6A → 0.1A | 3.32V to 3.45V |
| Midi 5V, 0.1A → 1A → 0.1A | about ±0.15V, ±0.19V worst case |
| Midi 3V3, same step | about ±0.12V |

Phase margin measured by injecting tones into the switching model is about 50 to 60° with typical capacitors, and roughly 35° with worst-case ones on the Midi. That is lower than the 65° or better from the earlier averaged model. The step responses settle, with visible ringing in the worst case. The Mini's worst-case loop measurement was not usable, so there its step response is the evidence. Feedforward values of 22, 33 and 47pF differ by a few degrees and about 50mV of overshoot, so 22pF stays.

## Hard short (`short.png`)
Own model, `hardware/scripts/sim/short.py`, because TI's TPS25947 model is encrypted. The eFuse opens 0.5µs after the current passes three times its limit. Transistor saturation is not modelled, so currents and kicks are pessimistic.

The TPS259470A allows OUT down to −0.3V, or −0.8V for under 1µs. A dead short through 10cm of wire at 12V takes the Mini to about −2.4V for 2.4µs, against −16V with no clamp diodes. A 0.2Ω or worse contact brings the Midi inside −0.8V. The Mini at 12V needs about 0.3Ω. **Bench-test this before trusting it.**

## Heat (`heat.png`)
Finite-difference estimate over the rev 0.6 copper. Mini 3V3 in free air: +50°C at 1A, about +119°C at 2A. Soldered to a board with good ground copper, 2A is about +39°C. Midi with all three rails at 1A: +44°C.

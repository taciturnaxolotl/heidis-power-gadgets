"""Run the real compiled firmware on an emulated CH32V003 with a simple board
around it. The host tests cover the logic; this covers hw.c: that the right
pins move, the registers are used correctly, and the image starts at all.

    python3 tests/emulate.py build/mini.bin build/midi.bin
"""
import sys

from unicorn import (UC_ARCH_RISCV, UC_HOOK_MEM_INVALID, UC_HOOK_MEM_WRITE,
                     UC_MODE_RISCV32, Uc, UcError)
from unicorn.riscv_const import (UC_RISCV_REG_MCAUSE, UC_RISCV_REG_MEPC,
                                 UC_RISCV_REG_MSTATUS, UC_RISCV_REG_PC)

TIM2, PORT_A, PORT_C, PORT_D = 0x40000000, 0x40010800, 0x40011000, 0x40011400
IWDG, ADC, RCC, FLASH = 0x40003000, 0x40012400, 0x40021000, 0x40022000
NVIC, SYSTICK = 0xE000E000, 0xE000F000
STORE = 0x08003F80
TIM2_IRQ = 38
MHZ = 24
VOLTS = {0: 5.0, 1: 5.0, 2: 9.0, 3: 12.0}


class Husb238:
    """The PD chip, seen through the two I2C lines."""

    def __init__(self, contract):
        self.contract, self.select, self.reg = contract, 0, 0
        self.offers = [0x8A, 0x8A, 0x8A]  # 5, 9 and 12V at 3A
        self.sda = self.scl = True
        self.low = False
        self.bits, self.count, self.addressed, self.reading = [], 0, False, False

    def value(self, reg):
        if reg == 0:
            return self.contract << 4 | 10
        if reg == 1:
            return 0x48
        return self.offers[reg - 2] if 2 <= reg <= 4 else 0

    def lines(self, sda, scl):
        if scl and self.scl and sda != self.sda:
            self.bits, self.count, self.low = [], 0, False
            self.addressed = False
        elif scl and not self.scl:
            self.bits.append(sda and not self.low)
        elif self.scl and not scl:
            self.fall()
        self.sda, self.scl = sda, scl

    def fall(self):
        n = len(self.bits)
        sending = self.addressed and self.reading and self.count > 0
        if n == 8:
            byte = int("".join("01"[b] for b in self.bits), 2)
            if self.count == 0:
                self.addressed, self.reading = byte >> 1 == 8, bool(byte & 1)
                self.out = self.value(self.reg)
            elif self.addressed and not self.reading:
                if self.count == 1:
                    self.reg = byte
                else:
                    self.write(byte)
            self.low = self.addressed and not sending
            return
        if n == 9:
            self.bits, self.low = [], False
            self.count += 1
            n = 0
            sending = self.addressed and self.reading and self.count == 1
        if sending and n < 8:
            self.low = not self.out >> (7 - n) & 1

    def write(self, byte):
        if self.reg == 8:
            assert byte in (0x10, 0x20, 0x30), hex(byte)
            self.select = byte >> 4
        if self.reg == 9 and byte == 1:
            self.contract = self.select


class Chip:
    def __init__(self, image, board, contract):
        self.image, self.board = image, board
        self.pd = Husb238(contract)
        self.flash = bytearray(b"\xff" * 128)
        self.vout, self.foreign, self.vdd = 0.0, 0.0, 3.15  # a poor 3.3V
        self.pressed = set()
        self.reset(por=True)

    def reset(self, por):
        self.cycles, self.kicked, self.next_irq = 0, 0, 0
        self.regs = {RCC + 0x24: 0x08000000 if por else 0x20000000, RCC: 0x83}
        for port in (PORT_A, PORT_C, PORT_D):
            self.regs[port] = 0x44444444
        self.lit = {}
        self.unlock = []
        uc = self.uc = Uc(UC_ARCH_RISCV, UC_MODE_RISCV32)
        uc.mem_map(0, 0x4000)
        uc.mem_write(0, self.image)
        uc.mem_map(0x08000000, 0x4000)
        uc.mem_write(STORE, bytes(self.flash))
        uc.mem_map(0x20000000, 0x1000)
        for base, size in ((0x40000000, 0x24000), (NVIC, 0x2000)):
            uc.mmio_map(base, size, self.read, base, self.write, base)
        uc.hook_add(UC_HOOK_MEM_INVALID, self.bad)
        uc.hook_add(UC_HOOK_MEM_WRITE, self.flash_write, begin=0x08000000, end=0x08003FFF)
        self.pc = 0

    @staticmethod
    def bad(uc, kind, address, size, value, _):
        raise AssertionError(f"bad access at {address:#x}")

    # ---- pins ----

    def mode(self, port, pin):
        return self.regs[port] >> 4 * pin & 0xF

    def driven(self, port, pin):
        """High, low, or None when the pin isn't an output."""
        if not self.mode(port, pin) & 3:
            return None
        return bool(self.regs.get(port + 0x0C, 0) >> pin & 1)

    def level(self, port, pin):
        held_low = {
            (PORT_C, 1): self.pd.low, (PORT_C, 3): "a" in self.pressed,
            (PORT_C, 4): "b" in self.pressed,
        }.get((port, pin), False)
        if held_low or self.driven(port, pin) is False:
            return False
        if port == PORT_C and pin in (3, 4) and self.board == "midi" or (port, pin) == (PORT_C, 3):
            assert self.mode(port, pin) == 8 and self.regs[port + 0x0C] >> pin & 1, "no pull-up"
        if (port, pin) == (PORT_D, 5 if self.board == "mini" else 3):
            return bool(self.driven(PORT_C, 0))
        return True

    def on(self, name):
        port, pin = {"raw": (PORT_C, 0), "buck": (PORT_D, 0), "3v3sw": (PORT_D, 3),
                     "discharge": (PORT_D, 4)}[name]
        return self.driven(port, pin) is True

    def electrics(self):
        vbus = VOLTS[self.pd.contract]
        source = 0
        if self.on("raw"):
            source = vbus
        if self.board == "mini":
            assert not (self.on("raw") and self.on("3v3sw"))
            if self.on("3v3sw") and self.on("buck"):
                source = 3.35
            if self.on("discharge"):
                self.vout = 0
        self.vout = max(source, self.vout if self.board == "mini" else 0, self.foreign)

    def adc(self, channel):
        vbuck = 3.35 if self.board == "mini" and self.on("buck") else 0
        pin_volts = {0: self.vout * 5.6 / 38.6, 1: VOLTS[self.pd.contract] * 5.6 / 38.6,
                     2: vbuck * 5.1 / 15.1, 8: 1.2}[channel]
        port, pin = {0: (PORT_A, 2), 1: (PORT_A, 1), 2: (PORT_C, 4), 8: (None, 0)}[channel]
        assert port is None or self.mode(port, pin) == 0, "ADC pin is not analog"
        return round(pin_volts / self.vdd * 1023)

    # ---- registers ----

    def read(self, uc, offset, size, base):
        a = base + offset
        if a == SYSTICK + 8:
            self.cycles += 60  # coarser than real, to run faster
            return self.cycles & 0xFFFFFFFF
        if a in (PORT_A + 8, PORT_C + 8, PORT_D + 8):
            return sum(self.level(a - 8, pin) << pin for pin in range(8))
        if a == ADC:
            return 2
        if a == ADC + 0x4C:
            self.cycles += 170
            return self.adc(self.regs.get(ADC + 0x34, 0))
        if a == ADC + 8:
            return self.regs.get(a, 0) & ~0xC  # calibration done at once
        if a == RCC:
            return self.regs[a] | 0x02020000
        if a == RCC + 4:
            value = self.regs.get(a, 0)
            return value & ~0xC | (value & 3) << 2
        if a == FLASH + 0x0C:
            return 0
        return self.regs.get(a, 0)

    def write(self, uc, offset, size, value, base):
        a = base + offset
        for port in (PORT_A, PORT_C, PORT_D):
            if a == port + 0x10:
                out = self.regs.get(port + 0x0C, 0)
                value = (out | value & 0xFFFF) & ~(value >> 16) | value & 0xFFFF
                a = port + 0x0C
            if a in (port, port + 0x0C):
                self.regs[a] = value
                assert self.mode(PORT_D, 1) == 4, "touched the programming pin"
                self.pins_changed()
                return
        if a == IWDG:
            self.kicked = self.cycles if value == 0xAAAA else self.kicked
        if a in (FLASH + 4, FLASH + 0x24):
            self.unlock.append(value)
        if a == FLASH + 0x10:
            if value & 0x80:
                self.unlock = []
            if value == 0x20040:
                self.check_unlocked()
                page = self.regs[FLASH + 0x14] - STORE
                assert page in (0, 64), "erased outside the settings"
                self.flash[page:page + 64] = b"\xff" * 64
                uc.mem_write(STORE + page, b"\xff" * 64)
        self.regs[a] = value

    def check_unlocked(self):
        assert self.unlock == [0x45670123, 0xCDEF89AB] * 2, "flash is locked"
        assert not self.regs.get(NVIC + 0x100 + 4, 0) or not self.irq_enabled()

    def flash_write(self, uc, kind, address, size, value, _):
        self.check_unlocked()
        assert self.regs[FLASH + 0x10] == 1 and size == 2 and address >= STORE
        at = address - STORE
        assert self.flash[at:at + 2] == b"\xff\xff", "written twice"
        self.flash[at:at + 2] = (value & 0xFFFF).to_bytes(2, "little")

    def pins_changed(self):
        self.pd.lines(self.driven(PORT_C, 1) is not False, self.driven(PORT_C, 2) is not False)
        self.electrics()
        pins = [self.driven(PORT_C, p) for p in (5, 6, 7)]
        if self.board == "mini":
            high = [i for i, p in enumerate(pins) if p is True]
            low = [i for i, p in enumerate(pins) if p is False]
            if len(high) == 1 and len(low) == 1:
                # D6 to D10: anode pin, cathode pin
                led = {(0, 1): "3V3", (1, 0): "5V", (1, 2): "9V", (2, 1): "12V", (0, 2): "red"}
                self.lit[led[high[0], low[0]]] = self.cycles
        else:
            for name, p in zip(("9V", "12V", "weak"), pins):
                if p:
                    self.lit[name] = self.cycles
                else:
                    self.lit.pop(name, None)

    def lights(self):
        recent = 4 * 6000 * 2 if self.board == "mini" else 1 << 60
        return {k for k, at in self.lit.items() if self.cycles - at < recent}

    # ---- running ----

    def irq_enabled(self):
        return bool(self.uc.reg_read(UC_RISCV_REG_MSTATUS) & 8)

    def run(self, ms):
        end = self.cycles + ms * MHZ * 1000
        while self.cycles < end:
            self.uc.emu_start(self.pc, 0xFFFFFFFF, count=400)
            self.pc = self.uc.reg_read(UC_RISCV_REG_PC)
            assert self.cycles - self.kicked < 250 * MHZ * 1000, "watchdog would bite"
            timer = self.regs.get(TIM2, 0) & 1 and self.regs.get(TIM2 + 0x0C, 0) & 1
            enabled = self.regs.get(NVIC + 0x104, 0) >> TIM2_IRQ - 32 & 1
            if timer and enabled and self.cycles >= self.next_irq and self.irq_enabled():
                assert self.regs[TIM2 + 0x28] == 23 and self.regs[TIM2 + 0x2C] == 249
                self.next_irq = self.cycles + 6000
                self.interrupt()

    def interrupt(self):
        entry = int.from_bytes(self.image[TIM2_IRQ * 4:TIM2_IRQ * 4 + 4], "little")
        status = self.uc.reg_read(UC_RISCV_REG_MSTATUS)
        self.uc.reg_write(UC_RISCV_REG_MEPC, self.pc)
        self.uc.reg_write(UC_RISCV_REG_MCAUSE, 0x80000000 | TIM2_IRQ)
        self.uc.reg_write(UC_RISCV_REG_MSTATUS, status & ~8 | 0x1880)
        # The handler's mret puts the status back and carries on where we were.
        self.uc.emu_start(entry, 0xFFFFFFFF, count=200)
        self.pc = self.uc.reg_read(UC_RISCV_REG_PC)
        assert self.irq_enabled(), "handler never returned"

    def tap(self, button="a"):
        self.pressed.add(button)
        self.run(60)
        self.pressed.discard(button)
        self.run(60)


def mini(image):
    chip = Chip(image, "mini", contract=1)
    seen = set()
    for _ in range(40):
        chip.run(50)
        seen |= chip.lights()
    assert chip.vout == 0 and seen == {"3V3", "5V", "9V", "12V"}, seen

    for taps, volts, light in ((1, 5, "5V"), (2, 9, "9V"), (2, 12, "12V"), (2, 3.35, "3V3")):
        for _ in range(taps):
            chip.tap()
            assert not chip.on("raw") and not chip.on("3v3sw")
        chip.run(1400)
        assert chip.vout == volts and chip.lights() == {light}, (chip.vout, chip.lights())
    assert chip.on("3v3sw") and chip.on("buck") and not chip.on("raw")

    chip.vout, chip.pd.contract = 0, 1  # unplug and plug back in
    chip.reset(por=True)
    chip.run(1300)
    assert chip.vout == 3.35, "the choice was not saved"

    for _ in range(8):  # enough saves to wrap round both flash pages
        chip.tap()
        chip.tap()
        chip.run(1150)
    chip.run(700)
    assert chip.vout == 3.35

    chip.vout, chip.foreign = 0, 5.0
    chip.reset(por=True)
    seen = set()
    for _ in range(60):
        chip.run(50)
        seen |= chip.lights()
    assert not chip.on("3v3sw") and "red" in seen and seen <= {"red", "3V3"}


def midi(image):
    chip = Chip(image, "midi", contract=2)
    chip.run(2000)
    assert not chip.on("raw") and chip.lights() == {"9V"}
    chip.tap("b")
    chip.run(100)
    assert chip.vout == 9
    chip.tap("a")
    chip.run(300)
    assert not chip.on("raw") and chip.lights() == {"12V"}
    chip.tap("b")
    chip.run(100)
    assert chip.vout == 12 and chip.driven(PORT_D, 2) is False
    chip.pd.contract = 1  # the charger gives up: off, with red held on
    chip.run(150)
    assert not chip.on("raw") and chip.driven(PORT_D, 2) is True
    assert chip.lights() == {"weak"}


for path in sys.argv[1:]:
    board = "mini" if "mini" in path else "midi"
    try:
        {"mini": mini, "midi": midi}[board](open(path, "rb").read())
    except UcError as error:
        sys.exit(f"{board}: the emulated chip crashed: {error}")
    print(f"{board}: the real image runs correctly")

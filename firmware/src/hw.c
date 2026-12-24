/* hal.h on the CH32V003F4P6. Pins are in docs/spec.md 1.8 (Mini) and the Midi
 * schematic. PD1 is the programming pin and is never touched. */
#include "hw.h"

#include "ch32fun.h"
#include "hal.h"

#define MODE_ANALOG 0x0
#define MODE_FLOAT GPIO_CNF_IN_FLOATING
#define MODE_PULL GPIO_CNF_IN_PUPD
#define MODE_OUT (GPIO_Speed_2MHz | GPIO_CNF_OUT_PP)
#define MODE_OPEN (GPIO_Speed_10MHz | GPIO_CNF_OUT_OD)
#define MODE_LED (GPIO_Speed_10MHz | GPIO_CNF_OUT_PP)

#define SDA 1  /* port C */
#define SCL 2
#define TICKS_PER_MS (FUNCONF_SYSTEM_CORE_CLOCK / 1000)
#define I2C_DELAY_US 3

/* The rail voltage in mV that puts the internal reference's voltage on the pin. */
#define REFERENCE_MV 1200
#define SCALE(top, bottom) (uint32_t)(REFERENCE_MV * ((top) + (bottom)) / (bottom) + 0.5)

typedef struct { GPIO_TypeDef *port; uint8_t pin; } pin_t;

#if defined(BOARD_MINI)
static const pin_t outputs[] = {
    [OUT_RAW] = { GPIOC, 0 }, [OUT_BUCK] = { GPIOD, 0 },
    [OUT_3V3SW] = { GPIOD, 3 }, [OUT_DISCHARGE] = { GPIOD, 4 },
};
static const struct { uint8_t channel; uint32_t scale; } adc[] = {
    [ADC_VBUS] = { 1, SCALE(33.0, 5.6) }, [ADC_OUT] = { 0, SCALE(33.0, 5.6) },
    [ADC_BUCK] = { 2, SCALE(10.0, 5.1) },
};
#elif defined(BOARD_MIDI)
static const pin_t outputs[] = { [OUT_RAW] = { GPIOC, 0 }, [OUT_LED_ERR] = { GPIOD, 2 } };
static const struct { uint8_t channel; uint32_t scale; } adc[] = {
    [ADC_VBUS] = { 1, SCALE(33.0, 5.6) }, [ADC_OUT] = { 0, SCALE(33.0, 5.6) },
};
#else
#error "Define BOARD_MINI or BOARD_MIDI"
#endif

static void pin_mode(GPIO_TypeDef *port, uint8_t pin, uint32_t mode) {
    port->CFGLR = (port->CFGLR & ~(0xFu << (4 * pin))) | mode << (4 * pin);
}

static void pin_write(GPIO_TypeDef *port, uint8_t pin, bool high) {
    port->BSHR = 1u << (high ? pin : pin + 16);
}

static bool pin_read(GPIO_TypeDef *port, uint8_t pin) {
    return port->INDR >> pin & 1;
}

/* ---- time ---- */

uint32_t hw_ms(void) {
    static uint32_t ms, mark;
    while (SysTick->CNT - mark >= TICKS_PER_MS) {
        mark += TICKS_PER_MS;
        ms++;
    }
    return ms;
}

static void delay_us(uint32_t us) {
    uint32_t from = SysTick->CNT;
    while (SysTick->CNT - from < us * (FUNCONF_SYSTEM_CORE_CLOCK / 1000000)) {}
}

/* ---- watchdog ---- */

static void watchdog_init(void) {
    /* 128kHz / 32 = 4kHz, so 1000 counts is about 250ms. */
    IWDG->CTLR = 0x5555;
    IWDG->PSCR = IWDG_Prescaler_32;
    IWDG->CTLR = 0x5555;
    IWDG->RLDR = 1000;
    IWDG->CTLR = 0xCCCC;
    IWDG->CTLR = 0xAAAA;
}

void hw_watchdog_kick(void) { IWDG->CTLR = 0xAAAA; }

reset_t hw_reset_cause(void) {
    uint32_t flags = RCC->RSTSCKR;
    RCC->RSTSCKR |= RCC_RMVF;
    if (flags & RCC_PORRSTF) return RESET_POWER;
    if (flags & RCC_IWDGRSTF) return RESET_WATCHDOG;
    return RESET_OTHER;
}

/* ---- analog ---- */

static void adc_init(void) {
    RCC->CFGR0 &= ~(0x1Fu << 11);  /* ADC clock 12MHz */
    RCC->APB2PCENR |= RCC_APB2Periph_ADC1;
    RCC->APB2PRSTR |= RCC_APB2Periph_ADC1;
    RCC->APB2PRSTR &= ~RCC_APB2Periph_ADC1;
    ADC1->RSQR1 = 0;               /* one conversion at a time */
    ADC1->SAMPTR2 = 0x36DB6DB6;    /* 73 cycles on every channel */
    ADC1->CTLR2 = ADC_ADON | ADC_EXTSEL;
    delay_us(10);
    ADC1->CTLR2 |= ADC_RSTCAL;
    while (ADC1->CTLR2 & ADC_RSTCAL) {}
    ADC1->CTLR2 |= ADC_CAL;
    while (ADC1->CTLR2 & ADC_CAL) {}
}

/* Sum of eight readings, 0 to 8184. */
static uint32_t adc_sum(uint8_t channel) {
    uint32_t sum = 0;
    ADC1->RSQR3 = channel;
    for (int i = 0; i < 8; i++) {
        ADC1->CTLR2 |= ADC_SWSTART;
        while (!(ADC1->STATR & ADC_EOC)) {}
        sum += ADC1->RDATAR;
    }
    return sum;
}

uint16_t hal_mv(uint8_t channel) {
    if (channel >= sizeof adc / sizeof adc[0]) return 0;
    /* Against the reference, because the 3.3V supply is only good to about 4%. */
    uint32_t reference = adc_sum(8);
    if (!reference) return UINT16_MAX;
    return (uint16_t)(adc_sum(adc[channel].channel) * adc[channel].scale / reference);
}

/* ---- pins ---- */

void hal_out(uint8_t pin, bool on) {
    if (pin < sizeof outputs / sizeof outputs[0] && outputs[pin].port)
        pin_write(outputs[pin].port, outputs[pin].pin, on);
}

bool hal_in(uint8_t pin) {
    switch (pin) {
    case IN_BTN_A: return !pin_read(GPIOC, 3);
#if defined(BOARD_MINI)
    case IN_PG_RAW: return pin_read(GPIOD, 5);
#else
    case IN_BTN_B: return !pin_read(GPIOC, 4);
    case IN_PG_RAW: return pin_read(GPIOD, 3);
#endif
    default: return false;
    }
}

/* ---- I2C lines ---- */

void hal_sda(bool high) { pin_write(GPIOC, SDA, high); }
void hal_scl(bool high) { pin_write(GPIOC, SCL, high); }
bool hal_sda_read(void) { return pin_read(GPIOC, SDA); }
bool hal_scl_read(void) { return pin_read(GPIOC, SCL); }
void hal_i2c_delay(void) { delay_us(I2C_DELAY_US); }

/* ---- lights ---- */

#ifdef BOARD_MINI
/* Five LEDs on three pins. Each lit LED gets a quarter of the time, so red and
 * amber together are as bright as either alone. Which pin drives high, and
 * which low, in LED bit order (3V3, 5V, 9V, 12V, red): */
static const struct { uint8_t high, low; } led_pins[5] = {
    { 5, 6 }, { 6, 5 }, { 6, 7 }, { 7, 6 }, { 5, 7 },
};
static volatile uint8_t led_mask;

void hal_leds(uint8_t mask) { led_mask = mask; }

/* Runs at 4kHz. The only code that writes port C's mode register after init. */
void TIM2_IRQHandler(void) __attribute__((interrupt));
void TIM2_IRQHandler(void) {
    static uint8_t slot;
    TIM2->INTFR = 0;
    slot = (slot + 1) & 3;

    uint32_t modes = GPIOC->CFGLR & 0x000FFFFF;
    uint32_t off = modes | MODE_FLOAT << 20 | MODE_FLOAT << 24 | MODE_FLOAT << 28;
    GPIOC->CFGLR = off;

    int led = -1;
    if (slot == 0 && led_mask & 0x10) led = 4;
    if (slot == 1)
        for (int i = 0; i < 4; i++)
            if (led_mask >> i & 1) led = i;
    if (led < 0) return;

    uint8_t high = led_pins[led].high, low = led_pins[led].low;
    GPIOC->BSHR = 1u << high | 1u << (low + 16);
    GPIOC->CFGLR = (off & ~(0xFu << (4 * high)) & ~(0xFu << (4 * low)))
                 | MODE_LED << (4 * high) | MODE_LED << (4 * low);
}

static void leds_init(void) {
    for (int pin = 5; pin <= 7; pin++) pin_mode(GPIOC, pin, MODE_FLOAT);
    RCC->APB1PCENR |= RCC_APB1Periph_TIM2;
    TIM2->PSC = 24 - 1;
    TIM2->ATRLR = 250 - 1;
    TIM2->SWEVGR = TIM_UG;
    TIM2->INTFR = 0;
    TIM2->DMAINTENR = TIM_UIE;
    NVIC_EnableIRQ(TIM2_IRQn);
    TIM2->CTLR1 = TIM_CEN;
    __enable_irq();
}
#else
void hal_leds(uint8_t mask) {
    for (int i = 0; i < 3; i++) pin_write(GPIOC, 5 + i, mask >> i & 1);
}

static void leds_init(void) {
    hal_leds(0);
    for (int pin = 5; pin <= 7; pin++) pin_mode(GPIOC, pin, MODE_LED);
}
#endif

/* ---- saved settings ---- */

/* The last two 64-byte pages. ch32v003.ld keeps the program out of them. */
#define STORE 0x08003F80u

uint16_t hal_flash_read(uint8_t offset) {
    return *(volatile uint16_t *)(STORE + offset);
}

bool hal_flash_ready(void) {
    /* The internal reference is 1.2V, so a high reading means a low supply.
     * 2.9V leaves room above the chip's 2.8V minimum for programming. */
    return adc_sum(8) <= 8184u * REFERENCE_MV / 2900;
}

static void flash_wait(void) {
    while (FLASH->STATR & FLASH_STATR_BSY) {}
}

static void flash_unlock(void) {
    /* An interrupt during programming would stall on flash, and an erase takes
     * about 3ms, so start with a full watchdog period. */
    __disable_irq();
    hw_watchdog_kick();
    FLASH->KEYR = FLASH_KEY1;
    FLASH->KEYR = FLASH_KEY2;
    FLASH->MODEKEYR = FLASH_KEY1;
    FLASH->MODEKEYR = FLASH_KEY2;
}

static void flash_lock(void) {
    FLASH->CTLR = CR_LOCK_Set;
    __enable_irq();
}

void hal_flash_write(uint8_t offset, uint16_t value) {
    if (offset >= FLASH_PAGES * FLASH_PAGE) return;
    flash_unlock();
    FLASH->CTLR = CR_PG_Set;
    *(volatile uint16_t *)(STORE + offset) = value;
    flash_wait();
    flash_lock();
}

void hal_flash_erase(uint8_t page) {
    if (page >= FLASH_PAGES) return;
    flash_unlock();
    FLASH->CTLR = CR_PAGE_ER;
    FLASH->ADDR = STORE + page * FLASH_PAGE;
    FLASH->CTLR = CR_PAGE_ER | CR_STRT_Set;
    flash_wait();
    flash_lock();
}

/* ---- start-up ---- */

void hw_init(void) {
    SystemInit();
    RCC->APB2PCENR |= RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC | RCC_APB2Periph_GPIOD;

    /* Low before they become outputs, so no enable can glitch high. */
    for (unsigned i = 0; i < sizeof outputs / sizeof outputs[0]; i++) {
        if (!outputs[i].port) continue;
        pin_write(outputs[i].port, outputs[i].pin, false);
        pin_mode(outputs[i].port, outputs[i].pin, MODE_OUT);
    }
    watchdog_init();

    pin_write(GPIOC, SDA, true);
    pin_write(GPIOC, SCL, true);
    pin_mode(GPIOC, SDA, MODE_OPEN);
    pin_mode(GPIOC, SCL, MODE_OPEN);

    pin_mode(GPIOA, 1, MODE_ANALOG);
    pin_mode(GPIOA, 2, MODE_ANALOG);
    pin_write(GPIOC, 3, true);  /* buttons go to ground, so pull up */
    pin_mode(GPIOC, 3, MODE_PULL);
#if defined(BOARD_MINI)
    pin_mode(GPIOC, 4, MODE_ANALOG);
    pin_mode(GPIOD, 2, MODE_ANALOG);  /* not connected, and neither is PD6 */
    pin_mode(GPIOD, 6, MODE_ANALOG);
    pin_mode(GPIOD, 5, MODE_FLOAT);
#else
    pin_write(GPIOC, 4, true);
    pin_mode(GPIOC, 4, MODE_PULL);
    pin_mode(GPIOD, 3, MODE_FLOAT);
#endif
    adc_init();
    leds_init();
}

#include "board.h"
#include "stm32f051x8.h"
#include <string.h>
#define BIT(n) (1u << (n))
static const unsigned rows[] = {0, 6, 2, 3};
extern void __main(void);
void Reset_Handler(void) { __main(); }
static void fault(void) {
    GPIOA->BSRR = BIT(11);
    for (;;) {
    }
}
/* A single producer in SysTick and a single consumer in the UI loop.
   A released key is queued even while the foreground sends a long IR frame. */
static volatile uint8_t key_queue[16], head, tail;
static volatile bool scan_enabled, any_down, multi;
static volatile bool wake_armed, wake_requested;
static bool discard_release;
static unsigned last_mask, stable_mask, debounce, hold;
static void wake_on_key(unsigned mask) {
    if (mask && wake_armed) {
        /* Keep suppressing this press after the UI turns the display on. */
        discard_release = true;
        wake_armed = false;
        wake_requested = true;
    }
}
static void tick(void) {
    if (!scan_enabled)
        return;
    unsigned mask = keys();
    any_down = mask != 0;
    if (mask && (mask & (mask - 1)))
        multi = true;
    if (mask != last_mask) {
        last_mask = mask;
        debounce = 0;
    } else if (debounce < 20)
        debounce++;
    if (stable_mask && hold < 1000)
        hold++;
    if (debounce == 20) {
        wake_on_key(mask);
        if (!mask && stable_mask && !multi && !discard_release) {
            unsigned k = 0;
            while (!(stable_mask & (1u << k)))
                k++;
            unsigned next = (head + 1) & 15;
            if (next != tail) {
                key_queue[head] = k + (hold >= 600 ? 16 : 0);
                __DMB();
                head = next;
            }
        }
        if (!stable_mask && mask)
            hold = 0;
        stable_mask = mask;
        if (!mask) {
            multi = false;
            discard_release = false;
        }
    }
}
int key_event(void) {
    if (head == tail)
        return -1;
    unsigned k = key_queue[tail];
    tail = (tail + 1) & 15;
    return k;
}
bool key_busy(void) { return any_down || stable_mask || head != tail; }
void key_set_sleep(bool asleep) {
    wake_armed = asleep;
    if (!asleep)
        wake_requested = false;
}
bool key_wake_requested(void) { return wake_requested; }
static void start_scan(void) { scan_enabled = true; }

__attribute__((used, section("RESET"), aligned(256)))
const uintptr_t vectors[48] = {[0] = 0x20002000,
                               [1] = (uintptr_t)Reset_Handler,
                               [2 ... 14] = (uintptr_t)fault,
                               [15] = (uintptr_t)tick,
                               [16 ... 47] = (uintptr_t)fault};
static void mode(GPIO_TypeDef *p, unsigned n, unsigned v) {
    p->MODER = (p->MODER & ~(3u << (2 * n))) | (v << (2 * n));
}
static void set(GPIO_TypeDef *p, unsigned n, unsigned v) { p->BSRR = BIT(n + (v ? 0 : 16)); }
static void output(GPIO_TypeDef *p, unsigned n, unsigned v) {
    set(p, n, v);
    mode(p, n, 1);
}
uint32_t micros(void) { return TIM2->CNT; }
static void waitus(unsigned t) {
    unsigned start = micros();
    while (micros() - start < t) {
    }
}
void uart(const char *s) {
    while (*s) {
        while (!(USART1->ISR & USART_ISR_TXE)) {
        }
        USART1->TDR = *s++;
    }
}
int uart_get(void) {
    if (USART1->ISR & 15)
        USART1->ICR = 15;
    return USART1->ISR & USART_ISR_RXNE ? (int)(uint8_t)USART1->RDR : -1;
}
static void clock_run(void) {
    FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY;
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PLLMUL | RCC_CFGR_PLLSRC)) | RCC_CFGR_PLLMUL12;
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {
    }
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {
    }
}
void board_init(void) {
    clock_run();
    RCC->AHBENR |= RCC_AHBENR_GPIOAEN | RCC_AHBENR_GPIOBEN | RCC_AHBENR_GPIOFEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN | RCC_APB1ENR_PWREN;
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN | RCC_APB2ENR_USART1EN | RCC_APB2ENR_SYSCFGCOMPEN;
    TIM2->PSC = 47;
    TIM2->ARR = 0xffffffff;
    TIM2->EGR = 1;
    TIM2->CR1 = 1;
    output(GPIOA, 11, 1);
    output(GPIOA, 8, 0);
    output(GPIOB, 2, 0);
    output(GPIOB, 3, 1);
    output(GPIOB, 11, 1);
    for (unsigned i = 0; i < 4; i++) {
        GPIOA->OTYPER |= BIT(rows[i]);
        output(GPIOA, rows[i], 1);
    }
    GPIOB->PUPDR = (GPIOB->PUPDR & ~(63u << 16)) | (21u << 16);
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(255u << 4)) | (17u << 4);
    mode(GPIOA, 9, 2);
    mode(GPIOA, 10, 2);
    mode(GPIOA, 1, 3);
    mode(GPIOA, 4, 3);
    USART1->BRR = 417;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
    GPIOA->PUPDR = (GPIOA->PUPDR & ~(3u << 20)) | BIT(20);
    const unsigned wake = BIT(0) | BIT(2) | BIT(3) | BIT(6) | BIT(10);
    EXTI->FTSR |= wake;
    EXTI->EMR |= wake;
    start_scan();
    SysTick_Config(48000);
}
unsigned keys(void) {
    unsigned mask = 0;
    for (unsigned i = 0; i < 4; i++) {
        set(GPIOA, rows[i], 0);
        waitus(8);
        mask |= ((~GPIOB->IDR >> 8) & 7u) << (3 * i);
        set(GPIOA, rows[i], 1);
    }
    return mask;
}
void idle_tick(void) { __WFI(); }
void idle_stop(void) {
    const unsigned row_mask = BIT(0) | BIT(2) | BIT(3) | BIT(6);
    scan_enabled = false;
    if (wake_requested) {
        start_scan();
        return;
    }
    SysTick->CTRL = 0;
    for (unsigned i = 0; i < 4; i++) {
        unsigned r = rows[i];
        mode(GPIOA, r, 0);
        GPIOA->PUPDR = (GPIOA->PUPDR & ~(3u << (2 * r))) | BIT(2 * r);
    }
    GPIOB->PUPDR &= ~(63u << 16);
    GPIOB->OTYPER |= 7u << 8;
    for (unsigned c = 8; c <= 10; c++)
        output(GPIOB, c, 0);
    EXTI->PR = row_mask | BIT(10);
    __SEV();
    __WFE();
    if ((GPIOA->IDR & row_mask) == row_mask && (GPIOA->IDR & BIT(10))) {
        PWR->CR = (PWR->CR & ~PWR_CR_PDDS) | PWR_CR_LPDS;
        SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;
        __DSB();
        __WFE();
        SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;
        if (!(RCC->CR & RCC_CR_PLLRDY))
            clock_run();
    }
    for (unsigned c = 8; c <= 10; c++)
        mode(GPIOB, c, 0);
    GPIOB->PUPDR |= 21u << 16;
    for (unsigned i = 0; i < 4; i++) {
        GPIOA->PUPDR &= ~(3u << (2 * rows[i]));
        output(GPIOA, rows[i], 1);
    }
    last_mask = stable_mask = keys();
    wake_on_key(last_mask);
    any_down = !!last_mask;
    multi = !!(last_mask & (last_mask - 1));
    hold = debounce = 0;
    start_scan();
    SysTick_Config(48000);
}
void backlight(bool on) { set(GPIOB, 11, !on); }
static void lcdbyte(unsigned dc, unsigned v) {
    set(GPIOB, 0, dc);
    for (unsigned i = 0; i < 8; i++) {
        set(GPIOA, 7, v & 128);
        waitus(2);
        set(GPIOA, 5, 1);
        waitus(2);
        set(GPIOA, 5, 0);
        v <<= 1;
    }
}
/* Keep the verified GPIO initialization timing, then stream display RAM via SPI1. */
static uint8_t lcd_shadow[8][128];
static unsigned lcd_valid_pages;

static void lcd_stream_start(void) {
    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN;
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_BR_2 |
                SPI_CR1_BIDIMODE | SPI_CR1_BIDIOE; /* mode 0, 48 MHz / 32 */
    SPI1->CR2 = 7u << SPI_CR2_DS_Pos;             /* eight bits per frame */
    GPIOA->AFR[0] &= ~((15u << 20) | (15u << 28)); /* PA5/7 AF0 */
    SPI1->CR1 |= SPI_CR1_SPE;
    mode(GPIOA, 5, 2);
    mode(GPIOA, 7, 2);
    lcd_valid_pages = 0;
}
static void lcd_write8(uint8_t byte) {
    while (!(SPI1->SR & SPI_SR_TXE)) {}
    *(volatile uint8_t *)&SPI1->DR = byte;
}
static void lcd_drain(void) {
    while (SPI1->SR & SPI_SR_FTLVL) {}
    while (SPI1->SR & SPI_SR_BSY) {}
}
void panel_on(void) {
    set(GPIOB, 3, 0);
    waitus(6000);
    output(GPIOB, 12, 1);
    output(GPIOB, 13, 0);
    output(GPIOB, 15, 0);
    output(GPIOB, 4, 1);
    output(GPIOA, 5, 0);
    output(GPIOA, 7, 0);
    output(GPIOB, 0, 0);
    output(GPIOF, 1, 0);
    waitus(5000);
    set(GPIOF, 1, 1);
    waitus(12000);
    set(GPIOB, 4, 0);
    lcdbyte(0, 0xe2);
    waitus(10000);
    const uint8_t cmds[] = {0xae, 0x40, 0xa0, 0xc8, 0xa2, 0x24, 0x81,
                            0x20, 0x2c, 0x2e, 0x2f, 0xa4, 0xa6};
    for (unsigned i = 0; i < sizeof cmds; i++) {
        lcdbyte(0, cmds[i]);
        if (cmds[i] >= 0x2c && cmds[i] <= 0x2f)
            waitus(50000);
    }
    set(GPIOB, 4, 1);
    lcd_stream_start();
}
void lcd_page(unsigned p, const uint8_t *pixels) {
    unsigned first = 0, end = 128;
    uint8_t *previous = lcd_shadow[p];
    if (lcd_valid_pages & BIT(p)) {
        while (first < end && previous[first] == pixels[first]) first++;
        if (first == end) return;
        while (previous[end - 1] == pixels[end - 1]) end--;
    }
    set(GPIOB, 4, 0);
    set(GPIOB, 0, 0);
    lcd_write8(0xb0 | p);
    lcd_write8(0x10 | (first >> 4));
    lcd_write8(first & 15);
    lcd_drain();  /* A0 must stay low until the last command has left the pin. */
    set(GPIOB, 0, 1);
    for (unsigned i = first; i < end; i++) lcd_write8(pixels[i]);
    lcd_drain();
    set(GPIOB, 4, 1);
    memcpy(previous + first, pixels + first, end - first);
    unsigned was_valid = lcd_valid_pages;
    lcd_valid_pages |= BIT(p);
    if (was_valid != 0xffu && lcd_valid_pages == 0xffu) {
        /* Show the first complete frame after power-up. */
        set(GPIOB, 0, 0);
        set(GPIOB, 4, 0);
        lcd_write8(0xaf);
        lcd_drain();
        set(GPIOB, 4, 1);
    }
}
void panel_off(void) {
    lcd_drain();
    SPI1->CR1 &= ~SPI_CR1_SPE;
    output(GPIOA, 5, 0);
    output(GPIOA, 7, 0);
    RCC->APB2ENR &= ~RCC_APB2ENR_SPI1EN;
    backlight(false);
    set(GPIOB, 4, 0);
    lcdbyte(0, 0xae);
    set(GPIOB, 4, 1);
    mode(GPIOB, 12, 0);
    mode(GPIOB, 13, 0);
    mode(GPIOB, 15, 0);
    mode(GPIOB, 4, 0);
    mode(GPIOA, 5, 0);
    mode(GPIOA, 7, 0);
    mode(GPIOB, 0, 0);
    mode(GPIOF, 1, 0);
    set(GPIOB, 3, 1);
}
static uint8_t spi(unsigned v) {
    unsigned r = 0;
    for (unsigned i = 0; i < 8; i++) {
        set(GPIOB, 15, v & 128);
        set(GPIOB, 13, 1);
        r = (r << 1) | ((GPIOB->IDR >> 14) & 1);
        set(GPIOB, 13, 0);
        v <<= 1;
    }
    return r;
}
static void cmd(unsigned c) {
    set(GPIOB, 12, 0);
    spi(c);
}
static void end(void) { set(GPIOB, 12, 1); }
static void addr(unsigned a) {
    spi(a >> 16);
    spi(a >> 8);
    spi(a);
}
unsigned nor_id(void) {
    cmd(0x9f);
    unsigned v = spi(0);
    v = v * 256 + spi(0);
    v = v * 256 + spi(0);
    end();
    return v;
}
void nor_read(unsigned a, void *d, unsigned n) {
    cmd(3);
    addr(a);
    uint8_t *p = d;
    while (n--)
        *p++ = spi(255);
    end();
}
static bool ready(void) {
    unsigned t = micros();
    do {
        cmd(5);
        unsigned s = spi(255);
        end();
        if (!(s & 1))
            return true;
    } while (micros() - t < 1000000);
    return false;
}
static bool enable_write(void) {
    cmd(6);
    end();
    cmd(5);
    unsigned s = spi(255);
    end();
    return (s & 2) != 0;
}
bool nor_erase(unsigned a) {
    if (!enable_write())
        return false;
    cmd(0x20);
    addr(a);
    end();
    return ready();
}
bool nor_write(unsigned a, const void *d, unsigned n) {
    const uint8_t *p = d;
    while (n) {
        unsigned part = 256 - (a & 255);
        if (part > n)
            part = n;
        if (!enable_write())
            return false;
        cmd(2);
        addr(a);
        for (unsigned i = 0; i < part; i++)
            spi(*p++);
        end();
        if (!ready())
            return false;
        a += part;
        n -= part;
    }
    return true;
}
void ir_carrier(unsigned hz) {
    set(GPIOB, 2, 0);
    TIM1->CR1 = 0;
    TIM1->PSC = 0;
    unsigned period = (48000000 + hz / 2) / hz;
    TIM1->ARR = period - 1;
    TIM1->CCR1 = period / 3;
    TIM1->CCMR1 = 6u << 4;
    TIM1->CCER = 1;
    TIM1->BDTR = 0;
    TIM1->EGR = 1;
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~15u) | 2;
    mode(GPIOA, 8, 2);
    TIM1->CR1 = 1;
}
void ir_pulse(unsigned mark, unsigned us) {
    if (!us)
        return;
    if (mark) {
        TIM1->BDTR = TIM_BDTR_MOE;
        set(GPIOA, 11, 0);
    } else {
        set(GPIOA, 11, 1);
        TIM1->BDTR = 0;
    }
    waitus(us);
    set(GPIOA, 11, 1);
}
void tx_end(void) {
    set(GPIOA, 11, 1);
    TIM1->BDTR = 0;
    TIM1->CR1 = 0;
    output(GPIOA, 8, 0);
}
void replay(const Wave *w) {
    ir_carrier(w->hz);
    for (unsigned i = 0; i < w->n; i++)
        ir_pulse(!(i & 1), 4u * w->ticks[i]);
    tx_end();
}
static volatile uint16_t samples[128];

#include "ir_edge.h"

int capture(Wave *w, IrTrace *trace) {
    if (trace) {
        trace->first_sample = 0;
        trace->count = 0;
        trace->mark_threshold = 0;
        trace->space_threshold = 0;
        trace->adjusted_marks = 0;
        trace->max_shift_ticks = 0;
    }
    tx_end();
    set(GPIOB, 2, 1);
    waitus(450000);
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    RCC->CR2 |= RCC_CR2_HSI14ON;
    unsigned started = micros();
    int status = -1;
    w->n = 0;
    while (!(RCC->CR2 & RCC_CR2_HSI14RDY))
        if (micros() - started > 10000)
            goto done;
    ADC1->CR |= ADC_CR_ADCAL;
    while (ADC1->CR & ADC_CR_ADCAL)
        if (micros() - started > 20000)
            goto done;
    waitus(5);
    ADC1->ISR = ADC_ISR_ADRDY;
    ADC1->CR |= ADC_CR_ADEN;
    while (!(ADC1->ISR & ADC_ISR_ADRDY))
        if (micros() - started > 30000)
            goto done;
    ADC1->CHSELR = 2;
    ADC1->SMPR = 3;
    unsigned sum = 0, peak = 0;
    for (unsigned i = 0; i < 512; i++) {
        ADC1->CR |= ADC_CR_ADSTART;
        while (!(ADC1->ISR & ADC_ISR_EOC))
            if (micros() - started > 100000)
                goto done;
        unsigned v = ADC1->DR;
        sum += v;
        if (v > peak)
            peak = v;
    }
    unsigned base = sum / 512;
    if (base < 500 || base > 3500) {
        status = -4;
        goto done;
    }
    unsigned threshold = base + 64 + 2 * (peak - base);
    if (threshold > 3800) {
        status = -4;
        goto done;
    }
    const unsigned space_threshold = threshold - base;
    const unsigned mark_threshold = space_threshold * 3 / 2;
    if (trace) {
        trace->space_threshold = space_threshold;
        trace->mark_threshold = mark_threshold;
    }
    /* 48 MHz / 318 = 150943 samples/s. Four samples span one 38 kHz period. */
    RCC->AHBENR |= RCC_AHBENR_DMA1EN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;
    TIM3->CR1 = 0;
    TIM3->PSC = 0;
    TIM3->ARR = 317;
    TIM3->EGR = 1;
    TIM3->CR2 = TIM_CR2_MMS_1;
    DMA1_Channel1->CCR = 0;
    DMA1_Channel1->CPAR = (uintptr_t)&ADC1->DR;
    DMA1_Channel1->CMAR = (uintptr_t)samples;
    DMA1_Channel1->CNDTR = 128;
    DMA1->IFCR = 15;
    DMA1_Channel1->CCR =
        DMA_CCR_PSIZE_0 | DMA_CCR_MSIZE_0 | DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_EN;
    ADC1->CFGR1 = ADC_CFGR1_DMAEN | ADC_CFGR1_DMACFG | ADC_CFGR1_OVRMOD | ADC_CFGR1_EXTEN_0 |
                  ADC_CFGR1_EXTSEL_1 | ADC_CFGR1_EXTSEL_0;
    ADC1->ISR = ADC_ISR_OVR | ADC_ISR_EOC;
    ADC1->CR |= ADC_CR_ADSTART;
    TIM3->CR1 = 1;
    unsigned pos = 0, edge = 0, streak = 0, cycles = 0, period_samples = 0, prev_cross = 0;
    const unsigned end_silence_samples = 30189; /* About 200 ms at 48 MHz / 318. */
    static uint16_t history[IR_EDGE_HISTORY];
    uint16_t rise[4];
    unsigned mark_shift = 0;
    bool active = false, high = false;
    started = micros();
    while (micros() - started < 15000000) {
        unsigned flag = DMA1->ISR & 6;
        if (flag == 6 || (ADC1->ISR & ADC_ISR_OVR)) {
            status = -2;
            goto done;
        }
        if (!flag)
            continue;
        unsigned offset = flag == 4 ? 0 : 64;
        DMA1->IFCR = flag;
        for (unsigned i = 0; i < 64; i += IR_WINDOW_SAMPLES, pos += IR_WINDOW_SAMPLES) {
            unsigned lo = 4095, hi = 0;
            for (unsigned j = 0; j < IR_WINDOW_SAMPLES; j++) {
                unsigned v = samples[offset + i + j];
                if (v < lo)
                    lo = v;
                if (v > hi)
                    hi = v;
                if (v >= threshold && !high) {
                    unsigned t = pos + j, delta = t - prev_cross;
                    if (prev_cross && delta >= 2 && delta <= 6) {
                        cycles++;
                        period_samples += delta;
                    }
                    prev_cross = t;
                    high = true;
                } else if (v < base)
                    high = false;
            }
            const unsigned amplitude = hi - lo;
            history[(pos / IR_WINDOW_SAMPLES) % IR_EDGE_HISTORY] = amplitude;
            const bool was_mark = active;
            const bool mark = amplitude > (was_mark ? space_threshold : mark_threshold);
            bool edge_confirmed = false;
            if (mark == active)
                streak = 0;
            else if (++streak >= 3) {
                unsigned t = pos - 2 * IR_WINDOW_SAMPLES;
                streak = 0;
                if (active || w->n) {
                    unsigned width = t - edge;
                    if (w->n >= MAX_EDGES || width > 38000) {
                        status = -2;
                        goto done;
                    }
                    if (was_mark) {
                        mark_shift = mark_shift_ticks(history, rise, t / IR_WINDOW_SAMPLES,
                                                      width / IR_WINDOW_SAMPLES, space_threshold);
                        if (trace && mark_shift) {
                            trace->adjusted_marks++;
                            if (mark_shift > trace->max_shift_ticks)
                                trace->max_shift_ticks = mark_shift;
                        }
                    }
                    /* Move only the stored falling edge; frame detection uses the raw edge. */
                    unsigned ticks = ir_ticks_from_samples(width);
                    w->ticks[w->n++] = was_mark ? ticks - mark_shift : ticks + mark_shift;
                }
                if (mark) {
                    unsigned first = t / IR_WINDOW_SAMPLES;
                    for (unsigned k = 0; k < 4; ++k)
                        rise[k] = span_at(history,first+k-1);
                }
                edge = t;
                active = mark;
                edge_confirmed = true;
            }
            /* Skip the first mark and space to trace several following data edges. */
            if (trace && w->n >= 2 && trace->count < IR_TRACE_WINDOWS) {
                if (!trace->count)
                    trace->first_sample = pos;
                trace->windows[trace->count++] = (IrTraceWindow){lo, hi, was_mark, edge_confirmed};
            }
            if (!active && w->n && pos - edge > end_silence_samples) {
                if (w->n < 15 || period_samples < 30) {
                    status = -3;
                    goto done;
                }
                unsigned hz = (uint64_t)cycles * 48000000 / (318u * period_samples);
                if (hz < 28000 || hz > 60000) {
                    status = -3;
                    goto done;
                }
                w->hz = hz;
                status = 0;
                goto done;
            }
        }
        if ((pos & 1023) == 0) {
            int event = key_event();
            if (event >= 0 && (event & 15) == LEARN) {
                status = -5;
                goto done;
            }
        }
    }
    status = -6;
done:
    if (RCC->APB1ENR & RCC_APB1ENR_TIM3EN)
        TIM3->CR1 = 0;
    if (ADC1->CR & ADC_CR_ADSTART) {
        ADC1->CR |= ADC_CR_ADSTP;
        while (ADC1->CR & ADC_CR_ADSTP) {
        }
    }
    if (RCC->AHBENR & RCC_AHBENR_DMA1EN)
        DMA1_Channel1->CCR = 0;
    ADC1->CFGR1 = 0;
    set(GPIOB, 2, 0);
    if (ADC1->CR & ADC_CR_ADEN) {
        ADC1->CR |= ADC_CR_ADDIS;
        while (ADC1->CR & ADC_CR_ADEN) {
        }
    }
    RCC->CR2 &= ~RCC_CR2_HSI14ON;
    if (status)
        w->n = 0;
    return status;
}

/* RGB base lighting: 12-bit PWM on TIM1 (LED0) and TIM3 (LED1).
 *
 * Pins and channels from docs/hardware.md, "RGB base lighting":
 *   LED0  PA8 TIM1_CH1 green, PA9 TIM1_CH2 red, PA10 TIM1_CH3 blue  (AF1)
 *   LED1  PC7 TIM3_CH2 green, PC8 TIM3_CH3 red, PC9 TIM3_CH4 blue   (AF2)
 * Both timers count 0 to 4095 at 10.25 kHz. A channel is high for duty counts
 * per period (PWM mode 1), so duty 0 is dark. The LEDs are assumed to light
 * when the pin is high; that is inferred from the dark base with the pins
 * driven low, not measured.
 *
 * The pins run at the lowest output speed, which slows the edges and keeps
 * the PWM harmonics low on HF.
 */
#ifndef LED_PWM_H
#define LED_PWM_H

#include <stdint.h>

/* Starts both timers with every duty at 0, then hands PA8-PA10 and PC7-PC9
 * from GPIO output to the timers. Call after clock_init() and after the pins
 * were driven low as outputs, so they stay low through the switch. */
void led_pwm_init(void);

/* Writes the same duty (0 to 4095) to both zones. Takes effect at the next
 * timer update, so a period is never cut short. */
void led_pwm_set(uint16_t red, uint16_t green, uint16_t blue);

/* Writes one zone only: 0 is LED0 (TIM1), 1 is LED1 (TIM3). Other values are
 * ignored. */
void led_pwm_set_zone(unsigned zone, uint16_t red, uint16_t green, uint16_t blue);

#endif /* LED_PWM_H */

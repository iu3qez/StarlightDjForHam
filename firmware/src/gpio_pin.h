/* GPIO pin configuration helpers shared by buttons.c and led_pwm.c.
 *
 * Read-modify-write of the per-pin fields in MODER, PUPDR, OSPEEDR, OTYPER and
 * AFR. The caller enables the port clock. Target only: needs CMSIS.
 */
#ifndef GPIO_PIN_H
#define GPIO_PIN_H

#include <stdint.h>

#include "stm32f4xx.h"

/* GPIOx_MODER and GPIOx_PUPDR field values. */
#define PIN_MODE_INPUT 0u
#define PIN_MODE_OUT   1u
#define PIN_MODE_AF    2u
#define PIN_PULL_NONE  0u
#define PIN_PULL_UP    1u

/* Push-pull, low speed (GPIO_Speed_2MHz), the given mode and pull. MODER is
 * written last, so the output type, speed and pull are in place before the
 * pin changes mode. */
static inline void gpio_pin_mode(GPIO_TypeDef *port, unsigned pin, uint32_t mode, uint32_t pull)
{
    port->OTYPER &= ~(1u << pin);
    port->OSPEEDR &= ~(3u << (2u * pin));
    port->PUPDR = (port->PUPDR & ~(3u << (2u * pin))) | (pull << (2u * pin));
    port->MODER = (port->MODER & ~(3u << (2u * pin))) | (mode << (2u * pin));
}

/* Alternate function number, 0-15. Only takes effect when the pin mode is
 * PIN_MODE_AF. */
static inline void gpio_pin_af(GPIO_TypeDef *port, unsigned pin, uint32_t af)
{
    const unsigned reg = pin / 8u;
    const unsigned shift = 4u * (pin % 8u);
    port->AFR[reg] = (port->AFR[reg] & ~(0xFu << shift)) | (af << shift);
}

#endif /* GPIO_PIN_H */

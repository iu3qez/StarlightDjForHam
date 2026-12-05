/* USB MIDI device on OTG_FS (U4, KTD13, KTD14). TinyUSB 0.21.0, DWC2 port. */
#include "usb.h"

#include "clock.h"
#include "stm32f4xx.h"
#include "tusb.h"

/* OTG_FS on PA11 (DM) and PA12 (DP), alternate function 10 (OTG_FS in the datasheet alternate function map).
 * PA9 (VBUS) and PA10 (ID) stay LED outputs: VBUS sensing is off and device
 * mode is forced by dcd_dwc2.c, so neither pin is needed. */
#define USB_AF 10u

static midi_queue_t queue;
static bool mounted;
static bool suspended;

/* TinyUSB OPT_OS_NONE time hook (tusb.c:64). Only the weak
 * tusb_time_delay_ms_api() in tusb.c calls it in this configuration. */
uint32_t tusb_time_millis_api(void)
{
    return clock_millis();
}

static void gate_update(void)
{
    const bool active = mounted && !suspended;
    if (active != midi_queue_is_active(&queue)) {
        midi_queue_set_active(&queue, active);
    }
}

/* Device callbacks. TinyUSB calls them from tud_task (usbd.c:786, 795, 1006,
 * 1012), so they run in the main loop, the only context that touches the
 * queue (KTD14). With VBUS sensing off an unplug is not reported as unmount
 * (usbd.h:44); the bus goes idle and arrives as suspend, which closes the gate
 * the same way. */
void tud_mount_cb(void)
{
    mounted = true;
    suspended = false;
    gate_update();
}

void tud_umount_cb(void)
{
    mounted = false;
    gate_update();
}

void tud_suspend_cb(bool remote_wakeup_en)
{
    (void)remote_wakeup_en;
    suspended = true;
    gate_update();
}

void tud_resume_cb(void)
{
    suspended = false;
    gate_update();
}

void OTG_FS_IRQHandler(void)
{
    tusb_int_handler(0, true);
}

static void pins_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    (void)RCC->AHB1ENR;

    /* MODER: alternate function (10b). */
    GPIOA->MODER = (GPIOA->MODER & ~(GPIO_MODER_MODER11_Msk | GPIO_MODER_MODER12_Msk)) |
                   (2u << GPIO_MODER_MODER11_Pos) | (2u << GPIO_MODER_MODER12_Pos);
    /* Push-pull, very high speed, no pull. */
    GPIOA->OTYPER &= ~(GPIO_OTYPER_OT11 | GPIO_OTYPER_OT12);
    GPIOA->OSPEEDR |= GPIO_OSPEEDR_OSPEED11_Msk | GPIO_OSPEEDR_OSPEED12_Msk;
    GPIOA->PUPDR &= ~(GPIO_PUPDR_PUPD11_Msk | GPIO_PUPDR_PUPD12_Msk);
    /* AFRH: pin 11 at bits 12-15, pin 12 at bits 16-19. */
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(GPIO_AFRH_AFSEL11_Msk | GPIO_AFRH_AFSEL12_Msk)) |
                    (USB_AF << GPIO_AFRH_AFSEL11_Pos) | (USB_AF << GPIO_AFRH_AFSEL12_Pos);
}

bool usb_init(const midi_queue_config_t *cfg)
{
    midi_queue_init(&queue, cfg);
    mounted = false;
    suspended = false;

    pins_init();

    /* OTG_FS clock. dwc2_clock_init() is empty on STM32 (dwc2_stm32.h:166), so
     * the application enables it. */
    RCC->AHB2ENR |= RCC_AHB2ENR_OTGFSEN;
    (void)RCC->AHB2ENR;

    /* Priority before tusb_init, which enables the IRQ (dwc2_stm32.h:171). */
    NVIC_SetPriority(OTG_FS_IRQn, USB_OTG_FS_IRQ_PRIORITY);

    const tusb_rhport_init_t rh_init = {
        .role = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_FULL,
    };
    return tusb_init(0, &rh_init);
}

/* Queue writer. tud_midi_packet_write() refuses when the 128-byte TX FIFO has
 * less than 4 bytes free (midi_device.c:385-395), which is the normal state
 * while mounted with no host application reading the IN endpoint. midi_queue
 * turns a refusal that lasts stall_limit_ticks into a discard of its own
 * backlog.
 *
 * Packets already inside TinyUSB are not discarded. TinyUSB 0.21.0 has no
 * public call that clears the MIDI TX stream: midi_device.h exposes no flush
 * or clear, and the stream sits in the file-static _midid_itf[] of
 * midi_device.c. So when the host opens the port, up to
 * CFG_TUD_MIDI_TX_BUFSIZE / 4 = 32 packets from the FIFO, plus up to
 * CFG_TUD_MIDI_EP_BUFSIZE / 4 = 16 packets already armed on the endpoint
 * (tusb.c:401-416), may still arrive stale. These are the oldest events of
 * the closed-port window, the ones written before the FIFO filled. */
static bool endpoint_write(void *ctx, const uint8_t packet[4])
{
    (void)ctx;
    return tud_midi_packet_write(packet);
}

void usb_poll(void)
{
    tud_task();

    /* Incoming MIDI is read and discarded (KTD13), so the OUT endpoint never
     * stalls on a full RX FIFO. */
    uint8_t in[4];
    while (tud_midi_packet_read(in)) {
    }

    (void)midi_queue_drain(&queue, endpoint_write, NULL);
}

midi_queue_t *usb_midi_queue(void)
{
    return &queue;
}

bool usb_active(void)
{
    return midi_queue_is_active(&queue);
}

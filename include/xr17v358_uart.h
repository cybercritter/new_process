#ifndef XR17V358_UART_H
#define XR17V358_UART_H

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

/*
 * XR17V358 register offsets (16C550/16C850 style UART core).
 * Access width and base address mapping are platform-specific.
 */

/* Common register offsets */
#define XR17V358_RHR_OFFSET      0x00u /* Receive holding register (read) */
#define XR17V358_THR_OFFSET      0x00u /* Transmit holding register (write) */
#define XR17V358_RX_FIFO_OFFSET  0x100u
#define XR17V358_TX_FIFO_OFFSET  0x100u
#define XR17V358_IER_OFFSET      0x01u /* Interrupt enable */
#define XR17V358_ISR_OFFSET      0x02u /* Interrupt status (read) */
#define XR17V358_FCR_OFFSET      0x02u /* FIFO control (write) */
#define XR17V358_LCR_OFFSET      0x03u /* Line control */
#define XR17V358_MCR_OFFSET      0x04u /* Modem control */
#define XR17V358_LSR_OFFSET      0x05u /* Line status */
#define XR17V358_MSR_OFFSET      0x06u /* Modem status */
#define XR17V358_SPR_OFFSET      0x07u /* Scratch pad */

/* Divisor latch registers when LCR[7] = 1 */
#define XR17V358_DLL_OFFSET      0x00u
#define XR17V358_DLM_OFFSET      0x01u

/* Enhanced feature and control registers (banked/extended) */
#define XR17V358_EFR_OFFSET      0x02u
#define XR17V358_XON1_OFFSET     0x04u
#define XR17V358_XON2_OFFSET     0x05u
#define XR17V358_XOFF1_OFFSET    0x06u
#define XR17V358_XOFF2_OFFSET    0x07u

/* XR17V358 extended register block */
#define XR17V358_TXLVL_OFFSET    0x08u /* TX FIFO level */
#define XR17V358_RXLVL_OFFSET    0x09u /* RX FIFO level */
#define XR17V358_RXCNT_OFFSET    XR17V358_RXLVL_OFFSET
#define XR17V358_IODIR_OFFSET    0x0Au /* GPIO direction */
#define XR17V358_IOSTATE_OFFSET  0x0Bu /* GPIO state */
#define XR17V358_IOINTENA_OFFSET 0x0Cu /* GPIO interrupt enable */
#define XR17V358_IOCTRL_OFFSET   0x0Eu /* GPIO control */
#define XR17V358_EFCR_OFFSET     0x0Fu /* Extra feature control */

/* LCR bits */
#define XR17V358_LCR_WLS0        (1u << 0)
#define XR17V358_LCR_WLS1        (1u << 1)
#define XR17V358_LCR_STOP        (1u << 2)
#define XR17V358_LCR_PARITY_EN   (1u << 3)
#define XR17V358_LCR_EVEN_PAR    (1u << 4)
#define XR17V358_LCR_STICK_PAR   (1u << 5)
#define XR17V358_LCR_SET_BREAK   (1u << 6)
#define XR17V358_LCR_DLAB        (1u << 7)

/* FCR bits */
#define XR17V358_FCR_FIFO_EN     (1u << 0)
#define XR17V358_FCR_RXRST       (1u << 1)
#define XR17V358_FCR_TXRST       (1u << 2)
#define XR17V358_FCR_DMA_MODE    (1u << 3)
#define XR17V358_FCR_ENABLE_ALL  (XR17V358_FCR_FIFO_EN | XR17V358_FCR_RXRST | XR17V358_FCR_TXRST)

/* IER bits */
#define XR17V358_IER_DISABLE_ALL 0x00u
#define XR17V358_IER_ERBFI       (1u << 0)
#define XR17V358_IER_ETBEI       (1u << 1)
#define XR17V358_IER_ELSI        (1u << 2)
#define XR17V358_IER_EDSSI       (1u << 3)

/* LSR bits */
#define XR17V358_LSR_DR          (1u << 0)
#define XR17V358_LSR_OE          (1u << 1)
#define XR17V358_LSR_PE          (1u << 2)
#define XR17V358_LSR_FE          (1u << 3)
#define XR17V358_LSR_BI          (1u << 4)
#define XR17V358_LSR_THRE        (1u << 5)
#define XR17V358_LSR_TEMT        (1u << 6)
#define XR17V358_LSR_FIFO_ERR    (1u << 7)

/* MCR bits */
#define XR17V358_MCR_DTR         (1u << 0)
#define XR17V358_MCR_RTS         (1u << 1)
#define XR17V358_MCR_OUT1        (1u << 2)
#define XR17V358_MCR_OUT2        (1u << 3)
#define XR17V358_MCR_LOOP        (1u << 4)

/* MSR bits */
#define XR17V358_MSR_CTS         (1u << 4)
#define XR17V358_MSR_DSR         (1u << 5)

/* HDLC octet framing constants */
#define XR17V358_HDLC_FLAG       0x7Eu
#define XR17V358_HDLC_ESCAPE     0x7Du
#define XR17V358_HDLC_ESCAPE_XOR 0x20u

/* Common line configuration helpers */
#define XR17V358_LCR_5N1         0u
#define XR17V358_LCR_6N1         XR17V358_LCR_WLS0
#define XR17V358_LCR_7N1         XR17V358_LCR_WLS1
#define XR17V358_LCR_8N1         (XR17V358_LCR_WLS0 | XR17V358_LCR_WLS1)

#define XR17V358_MMIO_SPACE_BYTES 0x200u
#define XR17V358_PORT_COUNT       12u

typedef enum xr17v358_stop_bits {
    XR17V358_STOP_BITS_1 = 1,
    XR17V358_STOP_BITS_2 = 2
} xr17v358_stop_bits_t;

typedef enum xr17v358_parity {
    XR17V358_PARITY_NONE = 0,
    XR17V358_PARITY_ODD = 1,
    XR17V358_PARITY_EVEN = 2
} xr17v358_parity_t;

typedef struct xr17v358_uart_config {
    uint32_t baud_rate;
    xr17v358_stop_bits_t stop_bits;
    xr17v358_parity_t parity;
} xr17v358_uart_config_t;

typedef enum xr17v358_message_status {
    MESSAGE_NOT_AVAILABLE = 0,
    MESSAGE_AVAILBLE = 1,
    MESSAGE_AVAILABLE = 1
} xr17v358_message_status_t;

#ifdef __cplusplus
extern "C" {
#endif

static inline uint8_t xr17v358_mmio_read8(volatile uint8_t *uart_base, size_t offset)
{
    return uart_base[offset];
}

static inline void xr17v358_mmio_write8(volatile uint8_t *uart_base, size_t offset, uint8_t value)
{
    uart_base[offset] = value;
}

static inline uint32_t xr17v358_mmio_read32(volatile uint8_t *uart_base, size_t offset)
{
    return *(volatile uint32_t *)(uart_base + offset);
}

static inline void xr17v358_mmio_write32(volatile uint8_t *uart_base, size_t offset, uint32_t value)
{
    *(volatile uint32_t *)(uart_base + offset) = value;
}

size_t xr17v358_read_fifo_32(
    volatile uint8_t *uart_base,
    uint32_t *dst,
    size_t word_count,
    xr17v358_message_status_t *message_status);
size_t xr17v358_write_fifo_32(volatile uint8_t *uart_base, const uint32_t *src, size_t word_count);
size_t xr17v358_hdlc_encode(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_capacity);
size_t xr17v358_hdlc_decode(
    const uint8_t *src,
    size_t src_len,
    uint8_t *dst,
    size_t dst_capacity,
    xr17v358_message_status_t *message_status);
size_t xr17v358_poll_fifos_dtr_dsr(
    volatile uint8_t *uart_base,
    uint32_t *rx_dst,
    size_t rx_word_count,
    const uint32_t *tx_src,
    size_t tx_word_count,
    size_t *rx_words_read,
    size_t *tx_words_written,
    xr17v358_message_status_t *rx_message_status);
    
bool xr17v358_init_port(
    volatile uint8_t *uart_base,
    const xr17v358_uart_config_t *config,
    uint8_t *port_count);

#ifdef __cplusplus
}
#endif

static inline uint16_t xr17v358_divisor_from_clock(uint32_t uart_clk_hz, uint32_t baud)
{
    if (baud == 0u) {
        return 0u;
    }

    return (uint16_t)(uart_clk_hz / (16u * baud));
}

static inline void xr17v358_disable_all_interrupts(volatile uint8_t *uart_base)
{
    uart_base[XR17V358_IER_OFFSET] = XR17V358_IER_DISABLE_ALL;
}

static inline void xr17v358_enable_all_fifos(volatile uint8_t *uart_base)
{
    uart_base[XR17V358_FCR_OFFSET] = XR17V358_FCR_ENABLE_ALL;
}

#endif /* XR17V358_UART_H */
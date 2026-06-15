#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "xr17v358_uart.h"

static int run_fifo_demo(void)
{
    size_t rx_words_read = 0u;
    size_t tx_words_written = 0u;
    xr17v358_message_status_t message_status = MESSAGE_NOT_AVAILABLE;
    uint32_t rx_demo[4] = { 0x11223344u, 0x55667788u, 0x99aabbccu, 0xddeeff00u };
    uint32_t tx_demo[4] = { 0x01020304u, 0x05060708u, 0x090a0b0cu, 0x0d0e0f10u };
    uint32_t rx_buffer[4] = { 0u, 0u, 0u, 0u };
    volatile uint8_t *uart_mmio;
    int exit_code = 0;

    uart_mmio = (volatile uint8_t *)malloc(XR17V358_MMIO_SPACE_BYTES);
    if (uart_mmio == NULL) {
        fprintf(stderr, "failed to allocate UART MMIO space\n");
        return 1;
    }

    memset((void *)uart_mmio, 0, XR17V358_MMIO_SPACE_BYTES);

    xr17v358_mmio_write8(uart_mmio, XR17V358_MCR_OFFSET, XR17V358_MCR_DTR);
    xr17v358_mmio_write8(uart_mmio, XR17V358_MSR_OFFSET, XR17V358_MSR_DSR | XR17V358_MSR_CTS);
    xr17v358_enable_all_fifos(uart_mmio);
    xr17v358_mmio_write8(uart_mmio, XR17V358_RXCNT_OFFSET, (uint8_t)(sizeof(rx_demo) / sizeof(rx_demo[0])));

    for (size_t i = 0u; i < sizeof(rx_demo) / sizeof(rx_demo[0]); ++i) {
        xr17v358_mmio_write32(uart_mmio, XR17V358_RX_FIFO_OFFSET + (i * sizeof(uint32_t)), rx_demo[i]);
    }

    if (xr17v358_poll_fifos_dtr_dsr(
        uart_mmio,
        rx_buffer,
        sizeof(rx_buffer) / sizeof(rx_buffer[0]),
        tx_demo,
        sizeof(tx_demo) / sizeof(tx_demo[0]),
        &rx_words_read,
        &tx_words_written,
        &message_status) == 0u) {
        fprintf(stderr, "demo did not move any FIFO data\n");
        exit_code = 1;
        goto done;
    }

    if (message_status != MESSAGE_AVAILBLE) {
        fprintf(stderr, "frame end not found, message not available\n");
        exit_code = 1;
        goto done;
    }

    printf("XR17V358 FIFO demo\n");
    printf("  received %zu words:\n", rx_words_read);
    for (size_t i = 0u; i < rx_words_read; ++i) {
        printf("    rx[%zu] = 0x%08x\n", i, rx_buffer[i]);
    }

    printf("  transmitted %zu words:\n", tx_words_written);
    for (size_t i = 0u; i < tx_words_written; ++i) {
        uint32_t value = xr17v358_mmio_read32(uart_mmio, XR17V358_TX_FIFO_OFFSET + (i * sizeof(uint32_t)));
        printf("    tx[%zu] = 0x%08x\n", i, value);
    }

done:
    free((void *)uart_mmio);
    return exit_code;
}

int main(void)
{
    return run_fifo_demo();
}
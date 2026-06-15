#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "xr17v358_uart.h"

static void fill_rx_fifo(volatile uint8_t *uart_mmio, const uint32_t *values, size_t word_count)
{
	size_t i;

	xr17v358_mmio_write8(uart_mmio, XR17V358_RXCNT_OFFSET, (uint8_t)word_count);
	for (i = 0u; i < word_count; ++i) {
		xr17v358_mmio_write32(uart_mmio, XR17V358_RX_FIFO_OFFSET + (i * sizeof(uint32_t)), values[i]);
	}
}

static void test_fifo_loopback(void)
{
	volatile uint8_t *uart_mmio;
	uint32_t rx_source[] = { 0x11111111u, 0x22222222u, 0x33333333u, 0x44444444u };
	uint32_t tx_source[] = { 0xaaaaaaaau, 0xbbbbbbbbu, 0xccccccccu, 0xddddddddu };
	uint32_t rx_dest[4] = { 0u, 0u, 0u, 0u };
	size_t rx_words_read = 0u;
	size_t tx_words_written = 0u;
	int i;

	uart_mmio = (volatile uint8_t *)malloc(XR17V358_MMIO_SPACE_BYTES);
	assert(uart_mmio != NULL);

	memset((void *)uart_mmio, 0, XR17V358_MMIO_SPACE_BYTES);
	xr17v358_mmio_write8(uart_mmio, XR17V358_MCR_OFFSET, XR17V358_MCR_DTR);
	xr17v358_mmio_write8(uart_mmio, XR17V358_MSR_OFFSET, XR17V358_MSR_DSR | XR17V358_MSR_CTS);
	fill_rx_fifo(uart_mmio, rx_source, sizeof(rx_source) / sizeof(rx_source[0]));

	assert(xr17v358_poll_fifos_dtr_dsr(
		uart_mmio,
		rx_dest,
		sizeof(rx_dest) / sizeof(rx_dest[0]),
		tx_source,
		sizeof(tx_source) / sizeof(tx_source[0]),
		&rx_words_read,
		&tx_words_written) == 8u);

	assert(rx_words_read == 4u);
	assert(tx_words_written == 4u);
	for (i = 0; i < 4; ++i) {
		assert(rx_dest[i] == rx_source[i]);
		assert(xr17v358_mmio_read32(uart_mmio, XR17V358_TX_FIFO_OFFSET + ((size_t)i * sizeof(uint32_t))) == tx_source[i]);
	}

	free((void *)uart_mmio);
}

static void test_flow_control_blocks_tx_rx(void)
{
	volatile uint8_t *uart_mmio;
	uint32_t rx_dest[2] = { 0u, 0u };
	uint32_t tx_source[2] = { 0x12345678u, 0x9abcdef0u };
	size_t rx_words_read = 123u;
	size_t tx_words_written = 123u;

	uart_mmio = (volatile uint8_t *)malloc(XR17V358_MMIO_SPACE_BYTES);
	assert(uart_mmio != NULL);

	memset((void *)uart_mmio, 0, XR17V358_MMIO_SPACE_BYTES);
	xr17v358_mmio_write8(uart_mmio, XR17V358_MCR_OFFSET, 0u);
	xr17v358_mmio_write8(uart_mmio, XR17V358_MSR_OFFSET, 0u);

	assert(xr17v358_poll_fifos_dtr_dsr(
		uart_mmio,
		rx_dest,
		sizeof(rx_dest) / sizeof(rx_dest[0]),
		tx_source,
		sizeof(tx_source) / sizeof(tx_source[0]),
		&rx_words_read,
		&tx_words_written) == 0u);

	assert(rx_words_read == 0u);
	assert(tx_words_written == 0u);
	assert(rx_dest[0] == 0u);
	assert(rx_dest[1] == 0u);

	free((void *)uart_mmio);
}

int main(void)
{
	test_fifo_loopback();
	test_flow_control_blocks_tx_rx();
	return 0;
}

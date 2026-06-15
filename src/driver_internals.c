#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "xr17v358_uart.h"

#define XR17V358_FIFO_SIZE_BYTES   (256u )
#define XR17V358_FIFO_SIZE_WORDS   (XR17V358_FIFO_SIZE_BYTES / sizeof(uint32_t))
#define XR17V358_INTERNAL_UART_CLOCK_HZ 14745600u

bool xr17v358_init_port(
	volatile uint8_t *uart_base,
	const xr17v358_uart_config_t *config,
	uint8_t *port_count)
{
	uint16_t divisor;
	uint8_t lcr_value = XR17V358_LCR_8N1;

	if (uart_base == NULL || config == NULL || config->baud_rate == 0u) {
		return false;
	}

	if (config->stop_bits == XR17V358_STOP_BITS_2) {
		lcr_value |= XR17V358_LCR_STOP;
	} else if (config->stop_bits != XR17V358_STOP_BITS_1) {
		return false;
	}

	if (config->parity == XR17V358_PARITY_ODD) {
		lcr_value |= XR17V358_LCR_PARITY_EN;
	} else if (config->parity == XR17V358_PARITY_EVEN) {
		lcr_value |= (XR17V358_LCR_PARITY_EN | XR17V358_LCR_EVEN_PAR);
	} else if (config->parity != XR17V358_PARITY_NONE) {
		return false;
	}

	divisor = xr17v358_divisor_from_clock(XR17V358_INTERNAL_UART_CLOCK_HZ, config->baud_rate);
	if (divisor == 0u) {
		return false;
	}

	xr17v358_mmio_write8(uart_base, XR17V358_LCR_OFFSET, (uint8_t)(lcr_value | XR17V358_LCR_DLAB));
	xr17v358_mmio_write8(uart_base, XR17V358_DLL_OFFSET, (uint8_t)(divisor & 0x00FFu));
	xr17v358_mmio_write8(uart_base, XR17V358_DLM_OFFSET, (uint8_t)((divisor >> 8) & 0x00FFu));
	xr17v358_mmio_write8(uart_base, XR17V358_LCR_OFFSET, lcr_value);
	xr17v358_disable_all_interrupts(uart_base);

	if (port_count != NULL) {
		*port_count = XR17V358_PORT_COUNT;
	}

	return true;
}

static size_t hdlc_encoded_length(const uint8_t *src, size_t src_len, size_t dst_capacity)
{
	size_t i;
	size_t out_len = 2u;

	if (src == NULL || dst_capacity < 2u) {
		return 0u;
	}

	for (i = 0u; i < src_len; ++i) {
		if (src[i] == XR17V358_HDLC_FLAG || src[i] == XR17V358_HDLC_ESCAPE) {
			out_len += 2u;
		} else {
			out_len += 1u;
		}

		if (out_len > dst_capacity) {
			return 0u;
		}
	}

	return out_len;
}

size_t xr17v358_hdlc_encode(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_capacity)
{
	size_t i;
	size_t out_idx;

	if (src == NULL || dst == NULL || src_len == 0u || dst_capacity < 2u) {
		return 0u;
	}

	if (hdlc_encoded_length(src, src_len, dst_capacity) == 0u) {
		return 0u;
	}

	out_idx = 0u;
	dst[out_idx++] = XR17V358_HDLC_FLAG;

	for (i = 0u; i < src_len; ++i) {
		if (src[i] == XR17V358_HDLC_FLAG || src[i] == XR17V358_HDLC_ESCAPE) {
			dst[out_idx++] = XR17V358_HDLC_ESCAPE;
			dst[out_idx++] = (uint8_t)(src[i] ^ XR17V358_HDLC_ESCAPE_XOR);
		} else {
			dst[out_idx++] = src[i];
		}
	}

	dst[out_idx++] = XR17V358_HDLC_FLAG;
	return out_idx;
}

size_t xr17v358_hdlc_decode(
	const uint8_t *src,
	size_t src_len,
	uint8_t *dst,
	size_t dst_capacity,
	xr17v358_message_status_t *message_status)
{
	size_t i;
	size_t out_idx = 0u;
	int in_frame = 0;
	int escape_next = 0;

	if (message_status != NULL) {
		*message_status = MESSAGE_NOT_AVAILABLE;
	}

	if (src == NULL || dst == NULL || src_len == 0u || dst_capacity == 0u) {
		return 0u;
	}

	for (i = 0u; i < src_len; ++i) {
		uint8_t byte = src[i];

		if (!in_frame) {
			if (byte == XR17V358_HDLC_FLAG) {
				in_frame = 1;
				escape_next = 0;
				out_idx = 0u;
			}
			continue;
		}

		if (byte == XR17V358_HDLC_FLAG) {
			if (out_idx > 0u && escape_next == 0) {
				if (message_status != NULL) {
					*message_status = MESSAGE_AVAILBLE;
				}
				return out_idx;
			}
			out_idx = 0u;
			escape_next = 0;
			continue;
		}

		if (escape_next != 0) {
			if (out_idx >= dst_capacity) {
				return 0u;
			}
			dst[out_idx++] = (uint8_t)(byte ^ XR17V358_HDLC_ESCAPE_XOR);
			escape_next = 0;
			continue;
		}

		if (byte == XR17V358_HDLC_ESCAPE) {
			escape_next = 1;
			continue;
		}

		if (out_idx >= dst_capacity) {
			return 0u;
		}
		dst[out_idx++] = byte;
	}

	return 0u;
}

size_t xr17v358_read_fifo_32(
	volatile uint8_t *uart_base,
	uint32_t *dst,
	size_t word_count,
	xr17v358_message_status_t *message_status)
{
	size_t i;
	size_t read_count;
	size_t dst_words;
	size_t raw_len;
	size_t decoded_len;
	uint8_t raw_bytes[XR17V358_FIFO_SIZE_BYTES];
	uint8_t decoded_bytes[XR17V358_FIFO_SIZE_BYTES];
	xr17v358_message_status_t decode_status = MESSAGE_NOT_AVAILABLE;

	if (message_status != NULL) {
		*message_status = MESSAGE_NOT_AVAILABLE;
	}

	if (uart_base == NULL || dst == NULL || word_count == 0u) {
		return 0u;
	}

	dst_words = word_count;
	if (dst_words > XR17V358_FIFO_SIZE_WORDS) {
		dst_words = XR17V358_FIFO_SIZE_WORDS;
	}

	read_count = (size_t)uart_base[XR17V358_RXCNT_OFFSET];
	if (read_count > XR17V358_FIFO_SIZE_WORDS) {
		read_count = XR17V358_FIFO_SIZE_WORDS;
	}

	for (i = 0u; i < read_count; ++i) {
		uint32_t word = xr17v358_mmio_read32(uart_base, XR17V358_RX_FIFO_OFFSET + (i * sizeof(uint32_t)));
		memcpy(&raw_bytes[i * sizeof(uint32_t)], &word, sizeof(uint32_t));
	}

	raw_len = read_count * sizeof(uint32_t);
	decoded_len = xr17v358_hdlc_decode(raw_bytes, raw_len, decoded_bytes, sizeof(decoded_bytes), &decode_status);
	if (message_status != NULL) {
		*message_status = decode_status;
	}
	if (decoded_len == 0u) {
		return 0u;
	}

	decoded_len = decoded_len - (decoded_len % sizeof(uint32_t));
	if (decoded_len > (dst_words * sizeof(uint32_t))) {
		decoded_len = dst_words * sizeof(uint32_t);
	}
	memcpy(dst, decoded_bytes, decoded_len);

	return decoded_len / sizeof(uint32_t);
}

size_t xr17v358_write_fifo_32(volatile uint8_t *uart_base, const uint32_t *src, size_t word_count)
{
	size_t i;
	size_t payload_words;
	size_t encoded_len;
	size_t encoded_words;
	uint8_t encoded_bytes[XR17V358_FIFO_SIZE_BYTES];

	if (uart_base == NULL || src == NULL || word_count == 0u) {
		return 0u;
	}

	if ((xr17v358_mmio_read8(uart_base, XR17V358_MSR_OFFSET) & XR17V358_MSR_CTS) == 0u) {
		return 0u;
	}

	payload_words = word_count;
	if (payload_words > XR17V358_FIFO_SIZE_WORDS) {
		payload_words = XR17V358_FIFO_SIZE_WORDS;
	}

	while (payload_words > 0u) {
		encoded_len = xr17v358_hdlc_encode(
			(const uint8_t *)src,
			payload_words * sizeof(uint32_t),
			encoded_bytes,
			sizeof(encoded_bytes));
		if (encoded_len != 0u) {
			break;
		}
		--payload_words;
	}

	if (payload_words == 0u || encoded_len == 0u) {
		return 0u;
	}

	encoded_words = (encoded_len + sizeof(uint32_t) - 1u) / sizeof(uint32_t);
	for (i = encoded_len; i < (encoded_words * sizeof(uint32_t)); ++i) {
		encoded_bytes[i] = 0u;
	}

	for (i = 0u; i < encoded_words; ++i) {
		uint32_t word = 0u;
		memcpy(&word, &encoded_bytes[i * sizeof(uint32_t)], sizeof(uint32_t));
		xr17v358_mmio_write32(uart_base, XR17V358_TX_FIFO_OFFSET + (i * sizeof(uint32_t)), word);
	}

	return payload_words;
}

size_t xr17v358_poll_fifos_dtr_dsr(
	volatile uint8_t *uart_base,
	uint32_t *rx_dst,
	size_t rx_word_count,
	const uint32_t *tx_src,
	size_t tx_word_count,
	size_t *rx_words_read,
	size_t *tx_words_written,
	xr17v358_message_status_t *rx_message_status)
{
	size_t rx_count = 0u;
	size_t tx_count = 0u;

	if (rx_message_status != NULL) {
		*rx_message_status = MESSAGE_NOT_AVAILABLE;
	}

	if (rx_words_read != NULL) {
		*rx_words_read = 0u;
	}

	if (tx_words_written != NULL) {
		*tx_words_written = 0u;
	}

	if (uart_base == NULL) {
		return 0u;
	}

	if ((xr17v358_mmio_read8(uart_base, XR17V358_MCR_OFFSET) & XR17V358_MCR_DTR) == 0u) {
		return 0u;
	}

	if ((xr17v358_mmio_read8(uart_base, XR17V358_MSR_OFFSET) & XR17V358_MSR_DSR) == 0u) {
		return 0u;
	}

	if (rx_dst != NULL && rx_word_count > 0u) {
		rx_count = xr17v358_read_fifo_32(uart_base, rx_dst, rx_word_count, rx_message_status);
	}

	if (tx_src != NULL && tx_word_count > 0u) {
		tx_count = xr17v358_write_fifo_32(uart_base, tx_src, tx_word_count);
	}

	if (rx_words_read != NULL) {
		*rx_words_read = rx_count;
	}

	if (tx_words_written != NULL) {
		*tx_words_written = tx_count;
	}

	return rx_count + tx_count;
}

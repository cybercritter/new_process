













































#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <gtest/gtest.h>

#include "xr17v358_uart.h"

namespace {

constexpr size_t kFifoSizeWords = 256u / sizeof(uint32_t);

class FifoFixture : public ::testing::Test {
protected:
	void SetUp() override
	{
		uart_mmio_ = static_cast<volatile uint8_t *>(std::malloc(XR17V358_MMIO_SPACE_BYTES));
		ASSERT_NE(uart_mmio_, nullptr);
		std::memset(const_cast<uint8_t *>(uart_mmio_), 0, XR17V358_MMIO_SPACE_BYTES);
	}

	void TearDown() override
	{
		std::free(const_cast<uint8_t *>(uart_mmio_));
		uart_mmio_ = nullptr;
	}

	void SeedRxHdlcFrame(const uint32_t *payload_words, size_t payload_word_count)
	{
		std::array<uint8_t, XR17V358_MMIO_SPACE_BYTES> encoded = {};
		size_t payload_bytes = payload_word_count * sizeof(uint32_t);
		size_t encoded_len = xr17v358_hdlc_encode(
			reinterpret_cast<const uint8_t *>(payload_words),
			payload_bytes,
			encoded.data(),
			encoded.size());
		ASSERT_GT(encoded_len, 0u);

		size_t encoded_words = (encoded_len + sizeof(uint32_t) - 1u) / sizeof(uint32_t);
		ASSERT_LE(encoded_words, kFifoSizeWords);

		xr17v358_mmio_write8(uart_mmio_, XR17V358_RXCNT_OFFSET, static_cast<uint8_t>(encoded_words));
		for (size_t i = 0u; i < encoded_words; ++i) {
			uint32_t word = 0u;
			std::memcpy(&word, encoded.data() + (i * sizeof(uint32_t)), sizeof(uint32_t));
			xr17v358_mmio_write32(uart_mmio_, XR17V358_RX_FIFO_OFFSET + (i * sizeof(uint32_t)), word);
		}
	}

	size_t DecodeTxPayload(uint32_t *dst_words, size_t dst_word_capacity)
	{
		std::array<uint8_t, XR17V358_MMIO_SPACE_BYTES> encoded = {};
		std::array<uint8_t, XR17V358_MMIO_SPACE_BYTES> decoded = {};
		xr17v358_message_status_t message_status = MESSAGE_NOT_AVAILABLE;

		for (size_t i = 0u; i < kFifoSizeWords; ++i) {
			uint32_t word = xr17v358_mmio_read32(uart_mmio_, XR17V358_TX_FIFO_OFFSET + (i * sizeof(uint32_t)));
			std::memcpy(encoded.data() + (i * sizeof(uint32_t)), &word, sizeof(uint32_t));
		}

		size_t decoded_bytes = xr17v358_hdlc_decode(
			encoded.data(),
			encoded.size(),
			decoded.data(),
			dst_word_capacity * sizeof(uint32_t),
			&message_status);
		if (decoded_bytes == 0u) {
			return 0u;
		}
		if (message_status != MESSAGE_AVAILBLE) {
			return 0u;
		}

		decoded_bytes -= (decoded_bytes % sizeof(uint32_t));
		std::memcpy(dst_words, decoded.data(), decoded_bytes);
		return decoded_bytes / sizeof(uint32_t);
	}

	volatile uint8_t *uart_mmio_ = nullptr;
};

TEST_F(FifoFixture, MmioReadWriteHelpersRoundTrip)
{
	xr17v358_mmio_write8(uart_mmio_, XR17V358_MCR_OFFSET, XR17V358_MCR_DTR);
	EXPECT_EQ(xr17v358_mmio_read8(uart_mmio_, XR17V358_MCR_OFFSET), XR17V358_MCR_DTR);

	xr17v358_mmio_write32(uart_mmio_, XR17V358_TX_FIFO_OFFSET, 0xdeadbeefu);
	EXPECT_EQ(xr17v358_mmio_read32(uart_mmio_, XR17V358_TX_FIFO_OFFSET), 0xdeadbeefu);
}

TEST_F(FifoFixture, DivisorFromClockHandlesValidAndZeroBaud)
{
	EXPECT_EQ(xr17v358_divisor_from_clock(14745600u, 115200u), 8u);
	EXPECT_EQ(xr17v358_divisor_from_clock(24000000u, 0u), 0u);
}

TEST_F(FifoFixture, InterruptAndFifoHelpersProgramRegisters)
{
	xr17v358_mmio_write8(uart_mmio_, XR17V358_IER_OFFSET, 0xffu);
	xr17v358_disable_all_interrupts(uart_mmio_);
	EXPECT_EQ(xr17v358_mmio_read8(uart_mmio_, XR17V358_IER_OFFSET), XR17V358_IER_DISABLE_ALL);

	xr17v358_enable_all_fifos(uart_mmio_);
	EXPECT_EQ(xr17v358_mmio_read8(uart_mmio_, XR17V358_FCR_OFFSET), XR17V358_FCR_ENABLE_ALL);
}

TEST_F(FifoFixture, InitPortProgramsBaudLineConfigAndPortCount)
{
	xr17v358_uart_config_t config = {
		115200u,
		XR17V358_STOP_BITS_2,
		XR17V358_PARITY_EVEN
	};
	uint8_t port_count = 0u;
	uint16_t divisor = xr17v358_divisor_from_clock(14745600u, config.baud_rate);

	ASSERT_TRUE(xr17v358_init_port(uart_mmio_, &config, &port_count));
	EXPECT_EQ(port_count, XR17V358_PORT_COUNT);
	EXPECT_EQ(xr17v358_mmio_read8(uart_mmio_, XR17V358_DLL_OFFSET), static_cast<uint8_t>(divisor & 0xFFu));
	EXPECT_EQ(xr17v358_mmio_read8(uart_mmio_, XR17V358_DLM_OFFSET), static_cast<uint8_t>((divisor >> 8) & 0xFFu));
	EXPECT_EQ(
		xr17v358_mmio_read8(uart_mmio_, XR17V358_LCR_OFFSET),
		static_cast<uint8_t>(XR17V358_LCR_8N1 | XR17V358_LCR_STOP | XR17V358_LCR_PARITY_EN | XR17V358_LCR_EVEN_PAR));
	EXPECT_EQ(xr17v358_mmio_read8(uart_mmio_, XR17V358_IER_OFFSET), XR17V358_IER_DISABLE_ALL);
}

TEST_F(FifoFixture, InitPortRejectsInvalidConfiguration)
{
	xr17v358_uart_config_t invalid_baud = { 0u, XR17V358_STOP_BITS_1, XR17V358_PARITY_NONE };
	xr17v358_uart_config_t invalid_stop = { 9600u, static_cast<xr17v358_stop_bits_t>(3), XR17V358_PARITY_NONE };
	xr17v358_uart_config_t invalid_parity = { 9600u, XR17V358_STOP_BITS_1, static_cast<xr17v358_parity_t>(3) };
	uint8_t port_count = 55u;

	EXPECT_FALSE(xr17v358_init_port(nullptr, &invalid_baud, &port_count));
	EXPECT_FALSE(xr17v358_init_port(uart_mmio_, nullptr, &port_count));
	EXPECT_FALSE(xr17v358_init_port(uart_mmio_, &invalid_baud, &port_count));
	EXPECT_FALSE(xr17v358_init_port(uart_mmio_, &invalid_stop, &port_count));
	EXPECT_FALSE(xr17v358_init_port(uart_mmio_, &invalid_parity, &port_count));
	EXPECT_EQ(port_count, 55u);
}

TEST_F(FifoFixture, ReadFifoReturnsZeroForInvalidArguments)
{
	uint32_t dst[2] = { 1u, 2u };
	xr17v358_message_status_t message_status = MESSAGE_AVAILBLE;

	EXPECT_EQ(xr17v358_read_fifo_32(nullptr, dst, 2u, &message_status), 0u);
	EXPECT_EQ(message_status, MESSAGE_NOT_AVAILABLE);
	EXPECT_EQ(xr17v358_read_fifo_32(uart_mmio_, nullptr, 2u, &message_status), 0u);
	EXPECT_EQ(message_status, MESSAGE_NOT_AVAILABLE);
	EXPECT_EQ(xr17v358_read_fifo_32(uart_mmio_, dst, 0u, &message_status), 0u);
	EXPECT_EQ(message_status, MESSAGE_NOT_AVAILABLE);
}

TEST_F(FifoFixture, ReadFifoHonorsWordLimitAndRxCount)
{
	const uint32_t rx_source[] = { 0x11111111u, 0x22222222u, 0x33333333u, 0x44444444u };
	uint32_t dst[2] = { 0u, 0u };
	xr17v358_message_status_t message_status = MESSAGE_NOT_AVAILABLE;

	SeedRxHdlcFrame(rx_source, 4u);

	EXPECT_EQ(xr17v358_read_fifo_32(uart_mmio_, dst, 2u, &message_status), 2u);
	EXPECT_EQ(message_status, MESSAGE_AVAILBLE);
	EXPECT_EQ(dst[0], rx_source[0]);
	EXPECT_EQ(dst[1], rx_source[1]);
}

TEST_F(FifoFixture, ReadFifoCapsTransferAtHardwareDepth)
{
	std::array<uint32_t, 63u> rx_source{};
	std::array<uint32_t, 80u> dst{};
	xr17v358_message_status_t message_status = MESSAGE_NOT_AVAILABLE;

	for (size_t i = 0u; i < rx_source.size(); ++i) {
		rx_source[i] = static_cast<uint32_t>(0x20202020u + i);
	}

	SeedRxHdlcFrame(rx_source.data(), rx_source.size());

	EXPECT_EQ(xr17v358_read_fifo_32(uart_mmio_, dst.data(), dst.size(), &message_status), rx_source.size());
	EXPECT_EQ(message_status, MESSAGE_AVAILBLE);
	for (size_t i = 0u; i < rx_source.size(); ++i) {
		EXPECT_EQ(dst[i], rx_source[i]);
	}
}

TEST_F(FifoFixture, ReadFifoReturnsZeroForInvalidHdlc)
{
	uint32_t dst[2] = { 0u, 0u };
	xr17v358_message_status_t message_status = MESSAGE_AVAILBLE;

	xr17v358_mmio_write8(uart_mmio_, XR17V358_RXCNT_OFFSET, 1u);
	xr17v358_mmio_write32(uart_mmio_, XR17V358_RX_FIFO_OFFSET, 0x01020304u);

	EXPECT_EQ(xr17v358_read_fifo_32(uart_mmio_, dst, 2u, &message_status), 0u);
	EXPECT_EQ(message_status, MESSAGE_NOT_AVAILABLE);
}

TEST_F(FifoFixture, WriteFifoReturnsZeroForInvalidArguments)
{
	const uint32_t src[2] = { 1u, 2u };

	EXPECT_EQ(xr17v358_write_fifo_32(nullptr, src, 2u), 0u);
	EXPECT_EQ(xr17v358_write_fifo_32(uart_mmio_, nullptr, 2u), 0u);
	EXPECT_EQ(xr17v358_write_fifo_32(uart_mmio_, src, 0u), 0u);
}

TEST_F(FifoFixture, WriteFifoStopsImmediatelyWhenCtsLow)
{
	const uint32_t src[3] = { 0x1u, 0x2u, 0x3u };

	xr17v358_mmio_write8(uart_mmio_, XR17V358_MSR_OFFSET, 0u);
	EXPECT_EQ(xr17v358_write_fifo_32(uart_mmio_, src, 3u), 0u);
}

TEST_F(FifoFixture, WriteFifoWritesAllWordsWhenCtsHigh)
{
	const uint32_t src[] = { 0xaaaaaaaau, 0xbbbbbbbbu, 0xccccccccu, 0xddddddddu };
	uint32_t decoded[4] = { 0u, 0u, 0u, 0u };

	xr17v358_mmio_write8(uart_mmio_, XR17V358_MSR_OFFSET, XR17V358_MSR_CTS);
	EXPECT_EQ(xr17v358_write_fifo_32(uart_mmio_, src, 4u), 4u);
	EXPECT_EQ(DecodeTxPayload(decoded, 4u), 4u);
	EXPECT_EQ(decoded[0], src[0]);
	EXPECT_EQ(decoded[1], src[1]);
	EXPECT_EQ(decoded[2], src[2]);
	EXPECT_EQ(decoded[3], src[3]);
}

TEST_F(FifoFixture, WriteFifoCapsTransferAtHardwareDepth)
{
	std::array<uint32_t, kFifoSizeWords + 8u> src{};

	for (size_t i = 0u; i < src.size(); ++i) {
		src[i] = static_cast<uint32_t>(0x20202020u + i);
	}

	xr17v358_mmio_write8(uart_mmio_, XR17V358_MSR_OFFSET, XR17V358_MSR_CTS);
	EXPECT_EQ(xr17v358_write_fifo_32(uart_mmio_, src.data(), src.size()), 63u);
}

TEST_F(FifoFixture, HdlcHelpersEncodeAndDecodeEscapedBytes)
{
	const std::array<uint8_t, 4u> payload = {
		XR17V358_HDLC_FLAG,
		0x00u,
		XR17V358_HDLC_ESCAPE,
		0xAAu
	};
	std::array<uint8_t, 16u> encoded = {};
	std::array<uint8_t, 8u> decoded = {};

	size_t encoded_len = xr17v358_hdlc_encode(payload.data(), payload.size(), encoded.data(), encoded.size());
	ASSERT_GT(encoded_len, 0u);
	EXPECT_EQ(encoded[0], XR17V358_HDLC_FLAG);
	EXPECT_EQ(encoded[encoded_len - 1u], XR17V358_HDLC_FLAG);

	xr17v358_message_status_t message_status = MESSAGE_NOT_AVAILABLE;

	size_t decoded_len = xr17v358_hdlc_decode(
		encoded.data(),
		encoded_len,
		decoded.data(),
		decoded.size(),
		&message_status);
	ASSERT_EQ(decoded_len, payload.size());
	EXPECT_EQ(message_status, MESSAGE_AVAILBLE);
	for (size_t i = 0u; i < payload.size(); ++i) {
		EXPECT_EQ(decoded[i], payload[i]);
	}
}

TEST_F(FifoFixture, HdlcDecodeSetsMessageNotAvailableForIncompleteFrame)
{
	const std::array<uint8_t, 4u> incomplete = { XR17V358_HDLC_FLAG, 0x01u, 0x02u, 0x03u };
	std::array<uint8_t, 8u> decoded = {};
	xr17v358_message_status_t message_status = MESSAGE_AVAILBLE;

	EXPECT_EQ(
		xr17v358_hdlc_decode(incomplete.data(), incomplete.size(), decoded.data(), decoded.size(), &message_status),
		0u);
	EXPECT_EQ(message_status, MESSAGE_NOT_AVAILABLE);
}

TEST_F(FifoFixture, PollFifosReturnsZeroForNullBaseAndClearsCounters)
{
	size_t rx_words_read = 77u;
	size_t tx_words_written = 88u;
	xr17v358_message_status_t message_status = MESSAGE_AVAILBLE;

	EXPECT_EQ(
		xr17v358_poll_fifos_dtr_dsr(
			nullptr,
			nullptr,
			0u,
			nullptr,
			0u,
			&rx_words_read,
			&tx_words_written,
			&message_status),
		0u);
	EXPECT_EQ(rx_words_read, 0u);
	EXPECT_EQ(tx_words_written, 0u);
	EXPECT_EQ(message_status, MESSAGE_NOT_AVAILABLE);
}

TEST_F(FifoFixture, PollFifosBlockedWhenDtrMissing)
{
	const uint32_t tx_source[] = { 0x12345678u, 0x9abcdef0u };
	uint32_t rx_dest[2] = { 0u, 0u };
	size_t rx_words_read = 123u;
	size_t tx_words_written = 123u;
	xr17v358_message_status_t message_status = MESSAGE_AVAILBLE;

	xr17v358_mmio_write8(uart_mmio_, XR17V358_MCR_OFFSET, 0u);
	xr17v358_mmio_write8(uart_mmio_, XR17V358_MSR_OFFSET, XR17V358_MSR_DSR | XR17V358_MSR_CTS);

	EXPECT_EQ(xr17v358_poll_fifos_dtr_dsr(
		uart_mmio_,
		rx_dest,
		2u,
		tx_source,
		2u,
		&rx_words_read,
		&tx_words_written,
		&message_status), 0u);

	EXPECT_EQ(rx_words_read, 0u);
	EXPECT_EQ(tx_words_written, 0u);
	EXPECT_EQ(message_status, MESSAGE_NOT_AVAILABLE);
}

TEST_F(FifoFixture, PollFifosBlockedWhenDsrMissing)
{
	const uint32_t tx_source[] = { 0x12345678u, 0x9abcdef0u };
	uint32_t rx_dest[2] = { 0u, 0u };
	size_t rx_words_read = 123u;
	size_t tx_words_written = 123u;
	xr17v358_message_status_t message_status = MESSAGE_AVAILBLE;

	xr17v358_mmio_write8(uart_mmio_, XR17V358_MCR_OFFSET, XR17V358_MCR_DTR);
	xr17v358_mmio_write8(uart_mmio_, XR17V358_MSR_OFFSET, XR17V358_MSR_CTS);

	EXPECT_EQ(xr17v358_poll_fifos_dtr_dsr(
		uart_mmio_,
		rx_dest,
		2u,
		tx_source,
		2u,
		&rx_words_read,
		&tx_words_written,
		&message_status), 0u);

	EXPECT_EQ(rx_words_read, 0u);
	EXPECT_EQ(tx_words_written, 0u);
	EXPECT_EQ(message_status, MESSAGE_NOT_AVAILABLE);
}

TEST_F(FifoFixture, PollFifosTransfersRxAndTxWords)
{
	const uint32_t rx_source[] = { 0x11111111u, 0x22222222u, 0x33333333u, 0x44444444u };
	const uint32_t tx_source[] = { 0xaaaaaaaau, 0xbbbbbbbbu, 0xccccccccu, 0xddddddddu };
	uint32_t rx_dest[4] = { 0u, 0u, 0u, 0u };
	uint32_t tx_decoded[4] = { 0u, 0u, 0u, 0u };
	size_t rx_words_read = 0u;
	size_t tx_words_written = 0u;
	xr17v358_message_status_t message_status = MESSAGE_NOT_AVAILABLE;

	xr17v358_mmio_write8(uart_mmio_, XR17V358_MCR_OFFSET, XR17V358_MCR_DTR);
	xr17v358_mmio_write8(uart_mmio_, XR17V358_MSR_OFFSET, XR17V358_MSR_DSR | XR17V358_MSR_CTS);
	SeedRxHdlcFrame(rx_source, 4u);

	EXPECT_EQ(xr17v358_poll_fifos_dtr_dsr(
		uart_mmio_,
		rx_dest,
		4u,
		tx_source,
		4u,
		&rx_words_read,
		&tx_words_written,
		&message_status), 8u);

	EXPECT_EQ(rx_words_read, 4u);
	EXPECT_EQ(tx_words_written, 4u);
	EXPECT_EQ(message_status, MESSAGE_AVAILBLE);
	for (size_t i = 0u; i < 4u; ++i) {
		EXPECT_EQ(rx_dest[i], rx_source[i]);
	}

	EXPECT_EQ(DecodeTxPayload(tx_decoded, 4u), 4u);
	for (size_t i = 0u; i < 4u; ++i) {
		EXPECT_EQ(tx_decoded[i], tx_source[i]);
	}
}

TEST_F(FifoFixture, PollFifosHandlesNullRxTxBuffers)
{
	const uint32_t tx_source[] = { 0x1u, 0x2u, 0x3u };
	const uint32_t rx_source[] = { 0x10u, 0x20u, 0x30u };
	uint32_t rx_dest[3] = { 0u, 0u, 0u };
	size_t rx_words_read = 0u;
	size_t tx_words_written = 0u;
	xr17v358_message_status_t message_status = MESSAGE_NOT_AVAILABLE;

	xr17v358_mmio_write8(uart_mmio_, XR17V358_MCR_OFFSET, XR17V358_MCR_DTR);
	xr17v358_mmio_write8(uart_mmio_, XR17V358_MSR_OFFSET, XR17V358_MSR_DSR | XR17V358_MSR_CTS);
	SeedRxHdlcFrame(rx_source, 3u);

	EXPECT_EQ(
		xr17v358_poll_fifos_dtr_dsr(
			uart_mmio_,
			nullptr,
			3u,
			tx_source,
			3u,
			&rx_words_read,
			&tx_words_written,
			&message_status),
		3u);
	EXPECT_EQ(rx_words_read, 0u);
	EXPECT_EQ(tx_words_written, 3u);
	EXPECT_EQ(message_status, MESSAGE_NOT_AVAILABLE);

	SeedRxHdlcFrame(rx_source, 3u);
	rx_words_read = 0u;
	tx_words_written = 0u;
	EXPECT_EQ(
		xr17v358_poll_fifos_dtr_dsr(
			uart_mmio_,
			rx_dest,
			3u,
			nullptr,
			3u,
			&rx_words_read,
			&tx_words_written,
			&message_status),
		3u);
	EXPECT_EQ(rx_words_read, 3u);
	EXPECT_EQ(tx_words_written, 0u);
	EXPECT_EQ(message_status, MESSAGE_AVAILBLE);
	EXPECT_EQ(rx_dest[0], rx_source[0]);
	EXPECT_EQ(rx_dest[1], rx_source[1]);
	EXPECT_EQ(rx_dest[2], rx_source[2]);
}

} // namespace

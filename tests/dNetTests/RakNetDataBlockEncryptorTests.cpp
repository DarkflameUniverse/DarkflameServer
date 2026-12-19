#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "CheckSum.h"
#include "DataBlockEncryptor.h"

namespace {
	constexpr std::array<unsigned char, 16> TEST_KEY{
		0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
		0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF
	};

	// Bytes Encrypt puts in front of the payload: checksum (4), random char (1), encoded pad (1)
	constexpr unsigned int HEADER_SIZE = 6;
	constexpr unsigned int PAD_OFFSET = 5;

	/**
	 * Exposes the AES key schedule so a test can encrypt a block with any header it likes.
	 * Encrypt always picks a padding that fits the payload, so it can't produce the malformed blocks an attacker would send.
	 */
	class RawBlockEncryptor : public DataBlockEncryptor {
	public:
		/**
		 * Build a single 16-byte encrypted block that claims paddingBytes of padding.
		 * The checksum is valid, as an attacker who knows the session key would make it.
		 * @param paddingBytes Padding size to put in the low 4 bits of the pad byte
		 * @return The encrypted block
		 */
		std::array<unsigned char, 16> MakeBlock(const unsigned char paddingBytes) {
			std::array<unsigned char, 16> block{};
			for (unsigned int i = 0; i < block.size(); i++) block[i] = static_cast<unsigned char>(0xA0 + i);

			// Encrypt fills the high 4 bits with random data, so set them to check only the low 4 are used
			block[PAD_OFFSET] = static_cast<unsigned char>(0xB0 | (paddingBytes & 0x0F));

			// Decrypt checksums everything after the checksum field
			CheckSum checkSum;
			checkSum.Add(block.data() + sizeof(unsigned int), static_cast<unsigned int>(block.size() - sizeof(unsigned int)));
			const unsigned int sum = checkSum.Get();
			std::memcpy(block.data(), &sum, sizeof(sum));

			// A 16-byte message is one AES block with no chaining, so this is all Decrypt undoes
			blockEncrypt(&cipherInst, &keyEncrypt, block.data(), 16, block.data());
			return block;
		}
	};
}

// The client controls the pad size, and a 16-byte block has room for at most 10 bytes of padding.
// Anything larger used to make the output length wrap to about 4GB, and the memmove that followed overflowed the buffer.
TEST(RakNetDataBlockEncryptorTests, DecryptRejectsPaddingLargerThanBlock) {
	RawBlockEncryptor encryptor;
	encryptor.SetKey(TEST_KEY.data());

	for (unsigned char paddingBytes = 11; paddingBytes <= 15; paddingBytes++) {
		auto block = encryptor.MakeBlock(paddingBytes);
		unsigned int outputLength = 0xDEADBEEF;
		EXPECT_FALSE(encryptor.Decrypt(block.data(), static_cast<unsigned int>(block.size()), block.data(), &outputLength))
			<< "paddingBytes=" << static_cast<int>(paddingBytes);
	}
}

// RakPeer test-decrypts into a separate stack buffer, so check the out of place path too
TEST(RakNetDataBlockEncryptorTests, DecryptRejectsPaddingLargerThanBlockOutOfPlace) {
	RawBlockEncryptor encryptor;
	encryptor.SetKey(TEST_KEY.data());

	auto block = encryptor.MakeBlock(15);
	std::array<unsigned char, 1492> output{};
	unsigned int outputLength = 0xDEADBEEF;
	EXPECT_FALSE(encryptor.Decrypt(block.data(), static_cast<unsigned int>(block.size()), output.data(), &outputLength));
}

// 10 bytes of padding exactly fills a 16-byte block. That is an empty message, not an attack, so it decrypts.
TEST(RakNetDataBlockEncryptorTests, DecryptAcceptsPaddingThatExactlyFillsBlock) {
	RawBlockEncryptor encryptor;
	encryptor.SetKey(TEST_KEY.data());

	auto block = encryptor.MakeBlock(10);
	unsigned int outputLength = 0xDEADBEEF;
	ASSERT_TRUE(encryptor.Decrypt(block.data(), static_cast<unsigned int>(block.size()), block.data(), &outputLength));
	EXPECT_EQ(outputLength, 0u);
}

// The length check must never reject real traffic. Every payload size from 1 byte to past an MTU round trips.
TEST(RakNetDataBlockEncryptorTests, EncryptDecryptRoundTrips) {
	DataBlockEncryptor encryptor;
	encryptor.SetKey(TEST_KEY.data());

	for (unsigned int length = 1; length <= 1500; length++) {
		std::vector<unsigned char> payload(length);
		for (unsigned int i = 0; i < length; i++) payload[i] = static_cast<unsigned char>(i * 7 + length);

		// Encrypt adds the header and at most 15 bytes of padding
		std::vector<unsigned char> buffer(length + HEADER_SIZE + 15);
		std::memcpy(buffer.data(), payload.data(), length);
		unsigned int encryptedLength = 0;
		encryptor.Encrypt(buffer.data(), length, buffer.data(), &encryptedLength);
		ASSERT_EQ(encryptedLength % 16, 0u) << "length=" << length;

		unsigned int decryptedLength = 0;
		ASSERT_TRUE(encryptor.Decrypt(buffer.data(), encryptedLength, buffer.data(), &decryptedLength)) << "length=" << length;
		ASSERT_EQ(decryptedLength, length);
		EXPECT_EQ(std::memcmp(buffer.data(), payload.data(), length), 0) << "length=" << length;
	}
}

// The checksum must still catch a corrupted block, so the length check isn't the only thing standing in the way
TEST(RakNetDataBlockEncryptorTests, DecryptRejectsBadChecksum) {
	DataBlockEncryptor encryptor;
	encryptor.SetKey(TEST_KEY.data());

	// Two blocks, so corrupting the second leaves the pad byte in the first block alone and only the checksum can fail
	std::array<unsigned char, 48> buffer{};
	const char message[] = "a twenty byte msg!!";
	std::memcpy(buffer.data(), message, sizeof(message));
	unsigned int encryptedLength = 0;
	encryptor.Encrypt(buffer.data(), sizeof(message), buffer.data(), &encryptedLength);
	ASSERT_EQ(encryptedLength, 32u);

	buffer[20] ^= 0x01;
	unsigned int decryptedLength = 0;
	EXPECT_FALSE(encryptor.Decrypt(buffer.data(), encryptedLength, buffer.data(), &decryptedLength));
}

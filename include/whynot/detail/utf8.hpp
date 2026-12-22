/**
 * @file detail/utf8.hpp
 * @brief UTF-8 validation for report labels. Internal: not part of the public API.
 */
#pragma once

#include <stdexcept>
#include <string_view>

namespace whynot::detail
{
	constexpr unsigned AsciiLimit = 0x80;
	constexpr unsigned ContinuationMask = 0xC0;
	constexpr unsigned ContinuationTag = 0x80;
	constexpr unsigned ContinuationPayload = 0x3F;
	constexpr unsigned MinTwoByteCodePoint = 0x80;
	constexpr unsigned MinThreeByteCodePoint = 0x800;
	constexpr unsigned MinFourByteCodePoint = 0x10000;
	constexpr unsigned MaxCodePoint = 0x10FFFF;
	constexpr unsigned SurrogateFirst = 0xD800;
	constexpr unsigned SurrogateLast = 0xDFFF;

	/**
	 * @brief Decoded lead byte of a multi-byte sequence: continuation count, payload bits and smallest legal code point.
	 */
	struct Lead
	{
		int continuation;
		unsigned payload;
		unsigned minCodePoint;
	};

	/**
	 * @brief Decodes a lead byte.
	 * @param byte First byte of a non-ASCII sequence.
	 * @param lead Filled in on success.
	 * @return False for stray continuation bytes and for the never-valid lead bytes C0, C1 and F5-FF.
	 *         Overlong forms are caught later by comparing against Lead::minCodePoint.
	 */
	inline bool DecodeLead(const unsigned byte, Lead& lead) noexcept
	{
		if ((byte >= 0xC2) && (byte <= 0xDF))
		{
			lead = { 1, byte & 0x1Fu, MinTwoByteCodePoint };
			return true;
		}
		if ((byte >= 0xE0) && (byte <= 0xEF))
		{
			lead = { 2, byte & 0x0Fu, MinThreeByteCodePoint };
			return true;
		}
		if ((byte >= 0xF0) && (byte <= 0xF4))
		{
			lead = { 3, byte & 0x07u, MinFourByteCodePoint };
			return true;
		}
		return false;
	}

	/**
	 * @brief Strict UTF-8 check.
	 * @param text Bytes to check.
	 * @return False for truncated or stray sequences, overlong forms, surrogates and code points above U+10FFFF.
	 */
	inline bool IsValidUtf8(const std::string_view text) noexcept
	{
		const auto* cursor = reinterpret_cast<const unsigned char*>(text.data());
		const auto* const end = cursor + text.size();
		while (cursor < end)
		{
			const unsigned byte = *cursor++;
			if (byte < AsciiLimit)
			{
				continue;
			}
			Lead lead{};
			if (!DecodeLead(byte, lead) || ((end - cursor) < lead.continuation))
			{
				return false;
			}
			auto codePoint = lead.payload;
			for (int i = 0; i < lead.continuation; ++i)
			{
				if ((cursor[i] & ContinuationMask) != ContinuationTag)
				{
					return false;
				}
				codePoint = (codePoint << 6) | (cursor[i] & ContinuationPayload);
			}
			cursor += lead.continuation;
			const auto isSurrogate = (codePoint >= SurrogateFirst) && (codePoint <= SurrogateLast);
			if ((codePoint < lead.minCodePoint) || (codePoint > MaxCodePoint) || isSurrogate)
			{
				return false;
			}
		}
		return true;
	}

	/**
	 * @brief Throws unless every label is valid UTF-8.
	 * @tparam Labels A range of std::string_view.
	 * @param labels The labels to check.
	 * @throws std::invalid_argument when a label is not valid UTF-8.
	 */
	template <class Labels>
	void RequireUtf8(const Labels& labels)
	{
		for (const auto label : labels)
		{
			if (!IsValidUtf8(label))
			{
				throw std::invalid_argument("whynot: label is not valid UTF-8");
			}
		}
	}

} // namespace whynot::detail

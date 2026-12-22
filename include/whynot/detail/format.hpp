/**
 * @file detail/format.hpp
 * @brief Locale-independent number, percent and JSON-string and CSV-field formatting. Internal: not part of the public API.
 */
#pragma once

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace whynot::detail
{
	/**
	 * First character that JSON allows unescaped; everything below is a control character.
	 */
	constexpr unsigned FirstControlFree = 0x20;
	/**
	 * Enough for the 20 decimal digits of a uint64.
	 */
	constexpr std::size_t NumberBufferSize = 24;
	/**
	 * @brief Tenths of a percent per whole: the scale used to keep one decimal place in integers.
	 */
	constexpr std::uint64_t PercentScale = 1000;

	/**
	 * @brief Appends a decimal integer. Uses to_chars, which ignores the global locale (no digit grouping).
	 * @param out String to append to.
	 * @param value Number to write.
	 */
	inline void AppendNumber(std::string& out, const std::uint64_t value)
	{
		char buffer[NumberBufferSize];
		out.append(buffer, std::to_chars(buffer, buffer + NumberBufferSize, value).ptr);
	}

	/**
	 * @brief Appends part/whole as a percentage with one decimal place, for example "64.9%".
	 * @param out String to append to.
	 * @param part Numerator.
	 * @param whole Denominator; "0.0%" is written when it is zero.
	 * @note Rounding goes through long double; on platforms where it is a double the last digit can differ
	 *       for counts above 2^53.
	 */
	inline void AppendPercent(std::string& out, const std::uint64_t part, const std::uint64_t whole)
	{
		constexpr std::uint64_t TenthsPerPercent = 10;
		std::uint64_t tenths = 0;
		if (whole != 0)
		{
			const auto fraction = static_cast<long double>(part % whole) * static_cast<long double>(PercentScale) /
			    static_cast<long double>(whole);
			tenths = ((part / whole) * PercentScale) + static_cast<std::uint64_t>(fraction + 0.5L);
		}
		AppendNumber(out, tenths / TenthsPerPercent);
		out += '.';
		AppendNumber(out, tenths % TenthsPerPercent);
		out += '%';
	}

	/**
	 * @brief Appends text as a quoted JSON string.
	 * @param out String to append to.
	 * @param text Valid UTF-8. Quotes, backslashes and control characters are escaped; other bytes pass through.
	 */
	inline void AppendJsonString(std::string& out, const std::string_view text)
	{
		constexpr char HexDigits[] = "0123456789abcdef";
		out += '"';
		for (const auto character : text)
		{
			const auto byte = static_cast<unsigned char>(character);
			switch (character)
			{
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			case '\b': out += "\\b"; break;
			case '\f': out += "\\f"; break;
			default:
				if (byte >= FirstControlFree)
				{
					out += character;
					break;
				}
				out += "\\u00";
				out += HexDigits[byte >> 4];
				out += HexDigits[byte & 0x0Fu];
			}
		}
		out += '"';
	}

	/**
	 * @brief Appends text as one RFC 4180 CSV field.
	 * @param out String to append to.
	 * @param text Valid UTF-8. A field containing a comma, double quote, CR or LF is wrapped in double quotes with
	 *        embedded quotes doubled; any other field is appended unchanged.
	 */
	inline void AppendCsvField(std::string& out, const std::string_view text)
	{
		if (text.find_first_of(",\"\r\n") == std::string_view::npos)
		{
			out += text;
			return;
		}
		out += '"';
		for (const auto character : text)
		{
			if (character == '"')
			{
				out += '"';
			}
			out += character;
		}
		out += '"';
	}
} // namespace whynot::detail

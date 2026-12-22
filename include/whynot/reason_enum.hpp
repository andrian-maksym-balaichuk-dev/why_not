/**
 * @file reason_enum.hpp
 * @brief What a reason enum is, how many reasons it has, and how a value maps to a counter index.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace whynot
{
	namespace detail
	{
		/**
		 * @brief True when R is a scoped enum (an enum with no implicit conversion to its underlying type).
		 * @tparam R Any type; the check is evaluated only for enums because underlying_type_t is ill-formed otherwise.
		 */
		template <class R, bool = std::is_enum_v<R>>
		struct IsScopedEnum : std::false_type
		{};

		template <class R>
		struct IsScopedEnum<R, true> : std::bool_constant<!std::is_convertible_v<R, std::underlying_type_t<R>>>
		{};

		/**
		 * @brief True when R::count exists and is greater than zero.
		 * @tparam R A scoped enum; evaluated only after IsScopedEnum holds.
		 */
		template <class R, class = void>
		struct HasPositiveCount : std::false_type
		{};

		template <class R>
		struct HasPositiveCount<R, std::void_t<decltype(R::count)>>
		: std::bool_constant<(static_cast<std::underlying_type_t<R>>(R::count) > 0)>
		{};

		/**
		 * @brief Combines IsScopedEnum and HasPositiveCount, evaluating each only when the previous one holds.
		 * @tparam R Any type.
		 */
		template <class R, bool = IsScopedEnum<R>::value>
		struct IsReasonEnum : std::false_type
		{};

		template <class R>
		struct IsReasonEnum<R, true> : HasPositiveCount<R>
		{};
	} // namespace detail

	/**
	 * @brief True when R is a valid reason enum: a scoped enum with a positive `count` sentinel.
	 * @tparam R Candidate type.
	 * @note The values must be contiguous and zero-based (0..count-1). The language cannot verify this;
	 *       it is the caller's contract.
	 */
	template <class R>
	inline constexpr bool is_reason_enum_v = detail::IsReasonEnum<R>::value;

	/**
	 * @brief Number of reasons in R, taken from the `R::count` sentinel.
	 * @tparam R A valid reason enum (see is_reason_enum_v).
	 */
	template <class R>
	inline constexpr std::size_t reason_count = static_cast<std::size_t>(static_cast<std::underlying_type_t<R>>(R::count));

	namespace detail
	{
		/**
		 * @brief Maps a reason to its counter index, rejecting values outside 0..count-1.
		 * @tparam R A valid reason enum.
		 * @param reason Any value of R, including the sentinel and values cast from out-of-range integers.
		 * @return The index, or reason_count<R> when the value is the sentinel, negative or too large.
		 * @note The value is widened to uintmax_t, never narrowed, so a wide value cannot alias a valid index, and a
		 *       negative one becomes a huge unsigned value that fails the same single compare.
		 */
		template <class R>
		constexpr std::size_t IndexOf(const R reason) noexcept
		{
			using Underlying = std::underlying_type_t<R>;
			constexpr auto invalid = reason_count<R>;
			// A negative signed value converts to a huge unsigned one, so one unsigned compare rejects it too; this
			// keeps the check free of the extra branch a separate sign test would add.
			const auto value = static_cast<std::uintmax_t>(static_cast<Underlying>(reason));
			return (value < invalid) ? static_cast<std::size_t>(value) : invalid;
		}
	} // namespace detail

} // namespace whynot

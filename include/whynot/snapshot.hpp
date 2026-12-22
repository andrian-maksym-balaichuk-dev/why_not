/**
 * @file snapshot.hpp
 * @brief Immutable value copies of a tracker's counters, enabled and disabled.
 */
#pragma once

#include <whynot/reason_enum.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace whynot
{
	/**
	 * @brief Counters of one tracker at one moment, as an independent value.
	 * @tparam R Reason enum (see is_reason_enum_v).
	 * @tparam Enabled false selects the empty snapshot of a disabled tracker.
	 */
	template <class R, bool Enabled = true>
	class snapshot;

	/**
	 * @brief Forward declaration so a snapshot can befriend the tracker that writes it.
	 * @tparam R Reason enum (see is_reason_enum_v).
	 * @tparam Enabled Whether the tracker records; defaulted in tracker.hpp.
	 */
	template <class R, bool Enabled>
	class tracker;

	/**
	 * @brief Enabled snapshot: a copy of the counters, unaffected by later tracker changes.
	 * @tparam R Reason enum (see is_reason_enum_v).
	 * @note Counters are uint64 and wrap modulo 2^64. Results are exact while every counter and every
	 *       derived total stays below 2^64. Totals are derived here, never in the hot path.
	 */
	template <class R>
	class snapshot<R, true>
	{
		static_assert(is_reason_enum_v<R>, "whynot: R must be a scoped enum with a positive R::count sentinel");

	public:
		/**
		 * @return Number of accept() calls.
		 */
		[[nodiscard]] constexpr std::uint64_t accepted() const noexcept
		{
			return m_accepted;
		}

		/**
		 * @return Number of reject() calls whose argument was not a valid reason.
		 * @note These are rejections too, so invalid() is included in rejected().
		 */
		[[nodiscard]] constexpr std::uint64_t invalid() const noexcept
		{
			return m_invalid;
		}

		/**
		 * @return Rejections with a valid reason plus invalid().
		 */
		[[nodiscard]] constexpr std::uint64_t rejected() const noexcept
		{
			auto total = m_invalid;
			for (const auto count : m_counts) { total += count; }
			return total;
		}

		/**
		 * @return accepted() + rejected(): every candidate recorded.
		 */
		[[nodiscard]] constexpr std::uint64_t evaluated() const noexcept
		{
			return m_accepted + rejected();
		}

		/**
		 * @brief Count for one reason.
		 * @param reason The reason to look up.
		 * @return Its count; zero for the sentinel and for any other invalid value.
		 */
		[[nodiscard]] constexpr std::uint64_t operator[](const R reason) const noexcept
		{
			const auto index = detail::IndexOf(reason);
			if (index >= m_counts.size())
			{
				return 0;
			}
			return m_counts[index];
		}

		/**
		 * @brief Field-by-field equality.
		 * @param left First snapshot.
		 * @param right Second snapshot.
		 * @return True when accepted, invalid and every per-reason count match.
		 */
		[[nodiscard]] friend constexpr bool operator==(const snapshot& left, const snapshot& right) noexcept
		{
			if ((left.m_accepted != right.m_accepted) || (left.m_invalid != right.m_invalid))
			{
				return false;
			}
			for (std::size_t i = 0; i < left.m_counts.size(); ++i)
			{
				if (left.m_counts[i] != right.m_counts[i])
				{
					return false;
				}
			}
			return true;
		}

		/**
		 * @brief Negation of operator==.
		 */
		[[nodiscard]] friend constexpr bool operator!=(const snapshot& left, const snapshot& right) noexcept
		{
			return !(left == right);
		}

		/**
		 * @brief What was counted between two snapshots of the same tracker, for rates per interval. Found by
		 *        argument-dependent lookup: call `delta(newer, older)`.
		 * @param newer The later snapshot.
		 * @param older The earlier snapshot.
		 * @return Every counter of newer minus the same counter of older, modulo 2^64, so a wrapped counter still gives
		 *         the right difference. Not meaningful after reset() or when the arguments are swapped.
		 */
		[[nodiscard]] friend constexpr snapshot delta(const snapshot& newer, const snapshot& older) noexcept
		{
			snapshot out;
			for (std::size_t i = 0; i < out.m_counts.size(); ++i)
			{
				out.m_counts[i] = newer.m_counts[i] - older.m_counts[i];
			}
			out.m_accepted = newer.m_accepted - older.m_accepted;
			out.m_invalid = newer.m_invalid - older.m_invalid;
			return out;
		}

	private:
		/**
		 * The owning tracker writes the counters directly; nothing else can mutate a snapshot.
		 */
		friend class tracker<R, true>;

		std::array<std::uint64_t, reason_count<R>> m_counts{};
		std::uint64_t m_accepted = 0;
		std::uint64_t m_invalid = 0;
	};

	/**
	 * @brief Disabled snapshot: same API as the enabled one, always zero, no storage.
	 * @tparam R Reason enum (see is_reason_enum_v).
	 */
	template <class R>
	class snapshot<R, false>
	{
		static_assert(is_reason_enum_v<R>, "whynot: R must be a scoped enum with a positive R::count sentinel");

	public:
		/**
		 * @return Always 0.
		 */
		[[nodiscard]] constexpr std::uint64_t accepted() const noexcept
		{
			return 0;
		}

		/**
		 * @return Always 0.
		 */
		[[nodiscard]] constexpr std::uint64_t invalid() const noexcept
		{
			return 0;
		}

		/**
		 * @return Always 0.
		 */
		[[nodiscard]] constexpr std::uint64_t rejected() const noexcept
		{
			return 0;
		}

		/**
		 * @return Always 0.
		 */
		[[nodiscard]] constexpr std::uint64_t evaluated() const noexcept
		{
			return 0;
		}

		/**
		 * @return Always 0, for any reason.
		 */
		[[nodiscard]] constexpr std::uint64_t operator[](const R) const noexcept
		{
			return 0;
		}

		/**
		 * @return An empty snapshot.
		 */
		[[nodiscard]] friend constexpr snapshot delta(const snapshot&, const snapshot&) noexcept
		{
			return {};
		}

		/**
		 * @return Always true: all disabled snapshots are equal.
		 */
		[[nodiscard]] friend constexpr bool operator==(const snapshot&, const snapshot&) noexcept
		{
			return true;
		}

		/**
		 * @return Always false.
		 */
		[[nodiscard]] friend constexpr bool operator!=(const snapshot&, const snapshot&) noexcept
		{
			return false;
		}
	};

} // namespace whynot

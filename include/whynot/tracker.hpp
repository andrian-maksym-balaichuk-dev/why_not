/**
 * @file tracker.hpp
 * @brief Count which rule rejected each candidate, with no allocation in the hot path.
 *
 * The library knows nothing about what a "candidate" or a "rule" is; you supply the reason enum.
 * Requires standard C++17 or later.
 */
#pragma once

#include <whynot/reason_enum.hpp>
#include <whynot/snapshot.hpp>
#include <whynot/version.hpp>

namespace whynot
{
	/**
	 * @brief Records one outcome per candidate.
	 * @tparam R Reason enum (see is_reason_enum_v).
	 * @tparam Enabled false selects a tracker with the same API and no storage.
	 */
	template <class R, bool Enabled = true>
	class tracker;

	/**
	 * @brief Enabled tracker: fixed inline storage of (reason_count<R> + 2) uint64 counters.
	 * @tparam R Reason enum (see is_reason_enum_v).
	 * @note One owner per tracker: no locks, no atomics, no heap, clocks or streams. Never read a live tracker
	 *       from another thread; have the owner publish snapshot() instead.
	 */
	template <class R>
	class tracker<R, true>
	{
		static_assert(is_reason_enum_v<R>, "whynot: R must be a scoped enum with a positive R::count sentinel");

	public:
		/**
		 * @brief The value type returned by snapshot() and accepted by merge().
		 */
		using snapshot_type = whynot::snapshot<R, true>;

		/**
		 * @brief Records one accepted candidate.
		 */
		constexpr void accept() noexcept
		{
			++m_state.m_accepted;
		}

		/**
		 * @brief Records one rejected candidate under the rule that rejected it first.
		 * @param reason The rejecting rule. A value that is not a valid reason (the sentinel, negative or
		 *        too large) is counted as an invalid rejection; it never indexes out of bounds.
		 */
		constexpr void reject(const R reason) noexcept
		{
			const auto index = detail::IndexOf(reason);
			if (index >= m_state.m_counts.size())
			{
				++m_state.m_invalid;
				return;
			}
			++m_state.m_counts[index];
		}

		/**
		 * @return An independent copy of the current counters.
		 */
		[[nodiscard]] constexpr snapshot_type snapshot() const noexcept
		{
			return m_state;
		}

		/**
		 * @brief Sets every counter to zero. Safe to call repeatedly.
		 */
		constexpr void reset() noexcept
		{
			m_state = snapshot_type{};
		}

		/**
		 * @brief Adds every field of a snapshot into this tracker.
		 * @param other Counters to add; left unchanged. Typically a worker's published snapshot.
		 * @note Sums wrap modulo 2^64 like all counters.
		 */
		constexpr void merge(const snapshot_type& other) noexcept
		{
			for (std::size_t i = 0; i < m_state.m_counts.size(); ++i) { m_state.m_counts[i] += other.m_counts[i]; }
			m_state.m_accepted += other.m_accepted;
			m_state.m_invalid += other.m_invalid;
		}

	private:
		snapshot_type m_state{};
	};

	/**
	 * @brief Disabled tracker: same API, no counter storage, every call does nothing.
	 * @tparam R Reason enum (see is_reason_enum_v).
	 * @note Argument expressions at call sites are still evaluated; only the recording is removed.
	 */
	template <class R>
	class tracker<R, false>
	{
		static_assert(is_reason_enum_v<R>, "whynot: R must be a scoped enum with a positive R::count sentinel");

	public:
		/**
		 * @brief The (empty) value type returned by snapshot() and accepted by merge().
		 */
		using snapshot_type = whynot::snapshot<R, false>;

		/**
		 * @brief Does nothing.
		 */
		constexpr void accept() noexcept {}

		/**
		 * @brief Does nothing; the argument is ignored.
		 */
		constexpr void reject(const R) noexcept {}

		/**
		 * @return An empty snapshot: every accessor returns zero.
		 */
		[[nodiscard]] constexpr snapshot_type snapshot() const noexcept
		{
			return {};
		}

		/**
		 * @brief Does nothing.
		 */
		constexpr void reset() noexcept {}

		/**
		 * @brief Does nothing; the argument is ignored.
		 */
		constexpr void merge(const snapshot_type&) noexcept {}
	};

} // namespace whynot

/**
 * @file tracker.hpp
 * @brief Count which rule rejected each candidate, with no allocation in the hot path.
 *
 * The library knows nothing about what a "candidate" or a "rule" is; you supply the reason enum.
 * Requires standard C++17 or later.
 */
#pragma once

#include <whynot/detail/simd_count.hpp>
#include <whynot/reason_enum.hpp>
#include <whynot/snapshot.hpp>
#include <whynot/version.hpp>

#include <type_traits>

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
	 * @brief Largest reason count for which reject_many() uses four stack histograms; bigger enums use a plain loop.
	 */
	inline constexpr std::size_t MaxStripedReasons = 64;

	/**
	 * @brief Largest reason count for which reject() updates every counter with a compare-and-add instead of indexing
	 *        one counter.
	 * @note Measured: with a runtime reason, the indexed increment waits on the previous store to the same counter
	 *       (about 1.1 to 1.7 ns per call on an Apple M4). Comparing against every reason has no such dependency and
	 *       was 1.5x to 7.7x faster for 2 to 4 reasons on AppleClang and GCC 15; at 5 reasons it tied and at 8 it was
	 *       slower for uniform input. A constant reason folds to a single add either way.
	 */
	inline constexpr std::size_t MaxCompareAllReasons = 4;

	/**
	 * @brief Batches shorter than this are counted with a loop of reject() inside reject_many().
	 * @note Measured on an Apple M4 with 8 one-byte reasons: the fixed cost of the vector kernels made reject_many()
	 *       slower than the loop for 1 to 8 elements (0.8 to 3.4 ns per element against about 0.55) and faster from 16
	 *       (0.17 ns per element and falling).
	 */
	inline constexpr std::size_t MinBatchForBulk = 16;

	/**
	 * @brief Largest reason count for which reject_many() on a one-byte enum counts equal bytes (auto-vectorized).
	 * @note Measured: faster than the stripe histograms up to 8 reasons, much slower at 16.
	 */
	inline constexpr std::size_t MaxByteCountedReasons = 8;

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
		 * @brief Rejects the candidate when a rule's condition holds, so a filter reads
		 *        `if (t.reject_if(height > limit, reason::too_tall)) { continue; }`.
		 * @param failed True when the rule rejects the candidate.
		 * @param reason The rule, recorded only when failed is true.
		 * @return failed, unchanged.
		 */
		constexpr bool reject_if(const bool failed, const R reason) noexcept
		{
			if (failed)
			{
				reject(reason);
			}
			return failed;
		}

		/**
		 * @brief Records one rejected candidate under the rule that rejected it first.
		 * @param reason The rejecting rule. A value that is not a valid reason (the sentinel, negative or
		 *        too large) is counted as an invalid rejection; it never indexes out of bounds.
		 * @note For up to MaxCompareAllReasons reasons every counter is updated with a compare-and-add, which avoids
		 *       waiting on the previous increment of the same counter; larger enums increment one indexed counter.
		 */
		constexpr void reject(const R reason) noexcept
		{
			const auto index = detail::IndexOf(reason);
			if constexpr (reason_count<R> <= MaxCompareAllReasons)
			{
				for (std::size_t slot = 0; slot < reason_count<R>; ++slot)
				{
					m_state.m_counts[slot] += static_cast<std::uint64_t>(index == slot);
				}
				m_state.m_invalid += static_cast<std::uint64_t>(index >= reason_count<R>);
			}
			else
			{
				if (index >= m_state.m_counts.size())
				{
					++m_state.m_invalid;
					return;
				}
				++m_state.m_counts[index];
			}
		}

		/**
		 * @brief Records n accepted candidates at once; same result as n calls to accept().
		 * @param n Number of candidates. Zero does nothing.
		 */
		constexpr void accept_n(const std::uint64_t n) noexcept
		{
			m_state.m_accepted += n;
		}

		/**
		 * @brief Records n rejections under one reason; same result as n calls to reject(reason).
		 * @param reason The rejecting rule. An invalid value adds n to the invalid count.
		 * @param n Number of rejections. Zero does nothing.
		 */
		constexpr void reject_n(const R reason, const std::uint64_t n) noexcept
		{
			const auto index = detail::IndexOf(reason);
			if (index >= m_state.m_counts.size())
			{
				m_state.m_invalid += n;
				return;
			}
			m_state.m_counts[index] += n;
		}

		/**
		 * @brief Records an array of rejection reasons; same result as calling reject() on each element in order.
		 * @param first Pointer to the first reason; read only during the call and never stored. May be null when
		 *        count is zero.
		 * @param count Number of reasons.
		 * @note Faster than a loop of reject() calls for batches of MinBatchForBulk or more; shorter ones use that
		 * loop. Enums 1, 2 or 4 bytes wide whose reasons fit in 16 bytes (u8 up to 16 reasons, u16 up to 8, u32 up to
		 * 4) use explicit NEON or SSE2 compares; without a SIMD kernel (or with WHYNOT_NO_SIMD) one-byte enums of up to
		 * MaxByteCountedReasons reasons use a loop the compiler may vectorize. Invalid values are the count minus the
		 * valid total. Other enums of up to MaxStripedReasons reasons count into four independent histograms, which
		 * removes the dependency between consecutive increments of the same counter, then fold them in (4 *
		 * (reason_count + 1) * 8 bytes of stack). Larger enums use a loop.
		 */
		void reject_many(const R* const first, const std::size_t count) noexcept
		{
			if (count < MinBatchForBulk)
			{
				for (std::size_t i = 0; i < count; ++i) { reject(first[i]); }
				return;
			}
			if constexpr (UsesSimd())
			{
				RejectSimd(first, count);
			}
			else if constexpr ((sizeof(R) == 1) && (reason_count<R> <= MaxByteCountedReasons))
			{
				RejectBytes(first, count);
			}
			else if constexpr (reason_count<R> <= MaxStripedReasons)
			{
				RejectStriped(first, count);
			}
			else
			{
				for (std::size_t i = 0; i < count; ++i) { reject(first[i]); }
			}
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
		static constexpr std::size_t StripeCount = 4;

		/**
		 * @brief True when reject_many() takes the explicit SIMD path: a kernel exists for this build, the enum is 1, 2
		 *        or 4 bytes wide, and all reasons fit in one 16-byte vector's worth (reason_count * sizeof <= 16).
		 * @note Measured on arm64 against the histogram path: faster up to that limit (u8 up to 16 reasons, u16 up to
		 *       8, u32 up to 4) and slower or equal beyond it.
		 */
		static constexpr bool UsesSimd() noexcept
		{
			constexpr std::size_t VectorBytes = 16;
			return detail::simd::Available && ((sizeof(R) == 1) || (sizeof(R) == 2) || (sizeof(R) == 4)) &&
			    ((reason_count<R> * sizeof(R)) <= VectorBytes);
		}

		/**
		 * @brief Unsigned integer type with the same width as R: negative signed values keep their bit pattern and
		 *        therefore never equal a valid reason index.
		 */
		using Lane =
		    std::conditional_t<sizeof(R) == 1, std::uint8_t, std::conditional_t<sizeof(R) == 2, std::uint16_t, std::uint32_t>>;

		/**
		 * @brief Counts an array with explicit NEON or SSE2 compares (see detail/simd_count.hpp).
		 * @param first Pointer to the first reason.
		 * @param count Number of reasons.
		 */
		void RejectSimd(const R* const first, const std::size_t count) noexcept
		{
			const auto valid = detail::simd::CountEqual<Lane, reason_count<R>>(
			    reinterpret_cast<const Lane*>(first), count, m_state.m_counts.data());
			m_state.m_invalid += count - valid;
		}

		static constexpr std::size_t ByteChunk = 255; // largest count an 8-bit accumulator holds exactly

		/**
		 * @brief Counts a one-byte enum array by comparing every byte with each valid reason value.
		 * @param first Pointer to the first reason.
		 * @param count Number of reasons.
		 * @note Valid reasons are the byte values 0..reason_count-1 for signed and unsigned underlying types alike;
		 *       negative values are bytes above 127 and never match. Each inner loop sums 8-bit comparisons over at
		 *       most ByteChunk elements so it vectorizes and cannot overflow. Everything left over is invalid.
		 */
		void RejectBytes(const R* const first, const std::size_t count) noexcept
		{
			const auto* const bytes = reinterpret_cast<const std::uint8_t*>(first);
			std::uint64_t validTotal = 0;

			for (std::size_t reason = 0; reason < reason_count<R>; ++reason)
			{
				const auto wanted = static_cast<std::uint8_t>(reason);
				std::uint64_t total = 0;

				for (std::size_t base = 0; base < count; base += ByteChunk)
				{
					const auto end = ((count - base) < ByteChunk) ? count : (base + ByteChunk);
					std::uint8_t matches = 0;

					for (std::size_t i = base; i < end; ++i)
					{
						matches = static_cast<std::uint8_t>(matches + ((bytes[i] == wanted) ? 1U : 0U));
					}

					total += matches;
				}

				m_state.m_counts[reason] += total;
				validTotal += total;
			}

			m_state.m_invalid += count - validTotal;
		}

		/**
		 * @brief Counts first[0..count) into StripeCount independent histograms and folds them into the state.
		 * @param first Pointer to the first reason.
		 * @param count Number of reasons.
		 * @note Slot reason_count<R> of each histogram collects invalid values, because IndexOf maps them there.
		 */
		constexpr void RejectStriped(const R* const first, const std::size_t count) noexcept
		{
			constexpr auto Slots = reason_count<R> + 1;
			std::uint64_t histogram[StripeCount][Slots] = {};
			std::size_t i = 0;
			for (; (i + StripeCount) <= count; i += StripeCount)
			{
				++histogram[0][detail::IndexOf(first[i])];
				++histogram[1][detail::IndexOf(first[i + 1])];
				++histogram[2][detail::IndexOf(first[i + 2])];
				++histogram[3][detail::IndexOf(first[i + 3])];
			}
			for (; i < count; ++i) { ++histogram[0][detail::IndexOf(first[i])]; }
			for (std::size_t slot = 0; slot < reason_count<R>; ++slot)
			{
				m_state.m_counts[slot] += histogram[0][slot] + histogram[1][slot] + histogram[2][slot] + histogram[3][slot];
			}
			constexpr auto InvalidSlot = reason_count<R>;
			m_state.m_invalid += histogram[0][InvalidSlot] + histogram[1][InvalidSlot] + histogram[2][InvalidSlot] +
			    histogram[3][InvalidSlot];
		}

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
		 * @param failed True when the rule rejects the candidate.
		 * @return failed, unchanged; nothing is recorded.
		 */
		constexpr bool reject_if(const bool failed, const R) noexcept
		{
			return failed;
		}

		/**
		 * @brief Does nothing; the argument is ignored.
		 */
		constexpr void accept_n(const std::uint64_t) noexcept {}

		/**
		 * @brief Does nothing; the arguments are ignored.
		 */
		constexpr void reject_n(const R, const std::uint64_t) noexcept {}

		/**
		 * @brief Does nothing; the arguments are ignored.
		 */
		constexpr void reject_many(const R*, const std::size_t) noexcept {}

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

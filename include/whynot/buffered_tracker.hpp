/**
 * @file buffered_tracker.hpp
 * @brief Opt-in tracker that batches rejections in a small buffer and counts them with reject_many().
 *
 * Use it when reasons are only known at run time and the same one tends to repeat: a plain tracker then waits on its
 * previous store to the same counter, while this one just stores one byte per rejection.
 */
#pragma once

#include <whynot/tracker.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace whynot
{
	/**
	 * @brief A tracker whose reject() appends to a fixed buffer that is counted in bulk when it fills.
	 * @tparam R Reason enum (see is_reason_enum_v).
	 * @tparam Capacity Number of buffered rejections before a flush; must be positive. 256 is enough: measured gains
	 *         from larger buffers were within noise.
	 * @note One owner per object, like tracker. Memory: sizeof(tracker<R>) + Capacity * sizeof(R) + one size_t.
	 *       accept() is not buffered. snapshot() is not const because it flushes first.
	 */
	template <class R, std::size_t Capacity = 256>
	class buffered_tracker
	{
		static_assert(is_reason_enum_v<R>, "whynot: R must be a scoped enum with a positive R::count sentinel");
		static_assert(Capacity > 0, "whynot: Capacity must be positive");

	public:
		/**
		 * @brief The value type returned by snapshot() and accepted by merge().
		 */
		using snapshot_type = whynot::snapshot<R, true>;

		/**
		 * @brief Records one accepted candidate immediately.
		 */
		void accept() noexcept
		{
			m_tracker.accept();
		}

		/**
		 * @brief Buffers one rejection; counts the whole buffer when it is full.
		 * @param reason The rejecting rule. Invalid values are buffered too and counted as invalid at flush time.
		 */
		void reject(const R reason) noexcept
		{
			m_buffer[m_size] = reason;
			++m_size;
			if (m_size == Capacity)
			{
				flush();
			}
		}

		/**
		 * @brief Records n accepted candidates at once.
		 * @param n Number of candidates.
		 */
		void accept_n(const std::uint64_t n) noexcept
		{
			m_tracker.accept_n(n);
		}

		/**
		 * @brief Records n rejections under one reason at once; counts directly, since counts do not depend on order.
		 * @param reason The rejecting rule.
		 * @param n Number of rejections.
		 */
		void reject_n(const R reason, const std::uint64_t n) noexcept
		{
			m_tracker.reject_n(reason, n);
		}

		/**
		 * @brief Counts an array of reasons directly, bypassing the buffer.
		 * @param first Pointer to the first reason; read only during the call.
		 * @param count Number of reasons.
		 */
		void reject_many(const R* const first, const std::size_t count) noexcept
		{
			m_tracker.reject_many(first, count);
		}

		/**
		 * @brief Counts every buffered rejection and empties the buffer. Safe to call at any time.
		 */
		void flush() noexcept
		{
			m_tracker.reject_many(m_buffer.data(), m_size);
			m_size = 0;
		}

		/**
		 * @brief Flushes, then returns an independent copy of the counters.
		 * @return The snapshot, including every rejection recorded so far.
		 */
		[[nodiscard]] snapshot_type snapshot() noexcept
		{
			flush();
			return m_tracker.snapshot();
		}

		/**
		 * @brief Discards buffered rejections and sets every counter to zero.
		 */
		void reset() noexcept
		{
			m_size = 0;
			m_tracker.reset();
		}

		/**
		 * @brief Adds every field of a snapshot into this tracker.
		 * @param other Counters to add; left unchanged.
		 */
		void merge(const snapshot_type& other) noexcept
		{
			m_tracker.merge(other);
		}

	private:
		tracker<R, true> m_tracker{};
		std::array<R, Capacity> m_buffer;
		std::size_t m_size = 0;
	};

} // namespace whynot

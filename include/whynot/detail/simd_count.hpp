/**
 * @file detail/simd_count.hpp
 * @brief Explicit SIMD "count lanes equal to 0..N-1" kernels with a scalar fallback. Internal: not part of the public API.
 *
 * NEON is used on arm64 and SSE2 on x86; define WHYNOT_NO_SIMD to force the scalar fallback.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#if defined(WHYNOT_NO_SIMD)
// Scalar fallback only.
#elif defined(__ARM_NEON) || defined(_M_ARM64)
#include <arm_neon.h>
#define WHYNOT_SIMD_NEON 1
#elif defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && (_M_IX86_FP >= 2))
#include <emmintrin.h>
#define WHYNOT_SIMD_SSE2 1
#endif

namespace whynot::detail::simd
{
#if defined(WHYNOT_SIMD_NEON) || defined(WHYNOT_SIMD_SSE2)
	/**
	 * @brief True when this build has an explicit SIMD kernel.
	 */
	inline constexpr bool Available = true;
#else
	/**
	 * @brief True when this build has an explicit SIMD kernel.
	 */
	inline constexpr bool Available = false;
#endif

	/**
	 * @brief Reasons compared per pass over a chunk; bounds how many accumulator registers are live. Measured: 4, 8 and
	 *        16 perform alike, 8 avoids clang's slowdown at 32 reasons.
	 */
	inline constexpr std::size_t GroupSize = 8;

	/**
	 * @brief Scalar fallback and tail handler.
	 * @tparam Lane Unsigned type of the enum's width; signed negatives have the high bit set, so they are at least N.
	 * @tparam N Number of reasons.
	 * @param first First lane.
	 * @param count Number of lanes.
	 * @param counts Receives, for each reason, the number of lanes equal to it (added, not assigned).
	 * @return The number of lanes that were valid reasons; the rest are invalid.
	 * @note Lanes are read with memcpy: the enum's storage is reinterpreted as Lane, and this keeps that read within
	 *       the aliasing rules (it compiles to a plain load).
	 */
	template <class Lane, std::size_t N>
	inline std::uint64_t CountScalar(const Lane* const first, const std::size_t count, std::uint64_t* const counts) noexcept
	{
		std::uint64_t histogram[N + 1] = {};
		for (std::size_t i = 0; i < count; ++i)
		{
			Lane lane;
			std::memcpy(&lane, first + i, sizeof(Lane));
			const auto value = static_cast<std::uint64_t>(lane);
			++histogram[(value < N) ? value : N];
		}
		std::uint64_t valid = 0;
		for (std::size_t reason = 0; reason < N; ++reason)
		{
			counts[reason] += histogram[reason];
			valid += histogram[reason];
		}
		return valid;
	}

#if defined(WHYNOT_SIMD_NEON) || defined(WHYNOT_SIMD_SSE2)

	/**
	 * @brief Per-width vector operations.
	 * @tparam Lane std::uint8_t, std::uint16_t or std::uint32_t.
	 * @note Members: Vec; Lanes (lanes per vector); Chunk (vectors an accumulator lane can absorb before it must be
	 *       flushed); Load; Splat; Zero; SubEq (acc - (x == v), since a true comparison is the all-ones mask -1); Sum
	 *       (widening horizontal add to uint64).
	 */
	template <class Lane>
	struct Ops;

#if defined(WHYNOT_SIMD_NEON)

	template <>
	struct Ops<std::uint8_t>
	{
		using Vec = uint8x16_t;
		static constexpr std::size_t Lanes = 16;
		static constexpr std::size_t Chunk = 255;

		static Vec Load(const std::uint8_t* const p) noexcept
		{
			return vld1q_u8(p);
		}

		static Vec Splat(const std::uint8_t v) noexcept
		{
			return vdupq_n_u8(v);
		}

		static Vec Zero() noexcept
		{
			return vdupq_n_u8(0);
		}

		static Vec SubEq(const Vec acc, const Vec x, const Vec v) noexcept
		{
			return vsubq_u8(acc, vceqq_u8(x, v));
		}

		static std::uint64_t Sum(const Vec a) noexcept
		{
			return vaddlvq_u8(a);
		}
	};

	template <>
	struct Ops<std::uint16_t>
	{
		using Vec = uint16x8_t;
		static constexpr std::size_t Lanes = 8;
		static constexpr std::size_t Chunk = 65535;

		static Vec Load(const std::uint16_t* const p) noexcept
		{
			return vld1q_u16(p);
		}

		static Vec Splat(const std::uint16_t v) noexcept
		{
			return vdupq_n_u16(v);
		}

		static Vec Zero() noexcept
		{
			return vdupq_n_u16(0);
		}

		static Vec SubEq(const Vec acc, const Vec x, const Vec v) noexcept
		{
			return vsubq_u16(acc, vceqq_u16(x, v));
		}

		static std::uint64_t Sum(const Vec a) noexcept
		{
			return vaddlvq_u16(a);
		}
	};

	template <>
	struct Ops<std::uint32_t>
	{
		using Vec = uint32x4_t;
		static constexpr std::size_t Lanes = 4;
		static constexpr std::size_t Chunk = std::size_t{ 1 } << 20; // far below the 2^32-1 lane limit

		static Vec Load(const std::uint32_t* const p) noexcept
		{
			return vld1q_u32(p);
		}

		static Vec Splat(const std::uint32_t v) noexcept
		{
			return vdupq_n_u32(v);
		}

		static Vec Zero() noexcept
		{
			return vdupq_n_u32(0);
		}

		static Vec SubEq(const Vec acc, const Vec x, const Vec v) noexcept
		{
			return vsubq_u32(acc, vceqq_u32(x, v));
		}

		static std::uint64_t Sum(const Vec a) noexcept
		{
			return vaddlvq_u32(a);
		}
	};

#else // SSE2

	template <>
	struct Ops<std::uint8_t>
	{
		using Vec = __m128i;
		static constexpr std::size_t Lanes = 16;
		static constexpr std::size_t Chunk = 255;

		static Vec Load(const std::uint8_t* const p) noexcept
		{
			return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
		}

		static Vec Splat(const std::uint8_t v) noexcept
		{
			return _mm_set1_epi8(static_cast<char>(v));
		}

		static Vec Zero() noexcept
		{
			return _mm_setzero_si128();
		}

		static Vec SubEq(const Vec acc, const Vec x, const Vec v) noexcept
		{
			return _mm_sub_epi8(acc, _mm_cmpeq_epi8(x, v));
		}

		static std::uint64_t Sum(const Vec a) noexcept
		{
			alignas(16) std::uint64_t two[2];
			_mm_store_si128(reinterpret_cast<__m128i*>(two), _mm_sad_epu8(a, _mm_setzero_si128()));
			return two[0] + two[1];
		}
	};

	template <>
	struct Ops<std::uint16_t>
	{
		using Vec = __m128i;
		static constexpr std::size_t Lanes = 8;
		static constexpr std::size_t Chunk = 65535;

		static Vec Load(const std::uint16_t* const p) noexcept
		{
			return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
		}

		static Vec Splat(const std::uint16_t v) noexcept
		{
			return _mm_set1_epi16(static_cast<short>(v));
		}

		static Vec Zero() noexcept
		{
			return _mm_setzero_si128();
		}

		static Vec SubEq(const Vec acc, const Vec x, const Vec v) noexcept
		{
			return _mm_sub_epi16(acc, _mm_cmpeq_epi16(x, v));
		}

		static std::uint64_t Sum(const Vec a) noexcept
		{
			const auto zero = _mm_setzero_si128();
			// 8 x u16 -> 4 x u32 (each at most 2 * 65535) -> 2 x u64
			const auto sum32 = _mm_add_epi32(_mm_unpacklo_epi16(a, zero), _mm_unpackhi_epi16(a, zero));
			const auto sum64 = _mm_add_epi64(_mm_unpacklo_epi32(sum32, zero), _mm_unpackhi_epi32(sum32, zero));
			alignas(16) std::uint64_t two[2];
			_mm_store_si128(reinterpret_cast<__m128i*>(two), sum64);
			return two[0] + two[1];
		}
	};

	template <>
	struct Ops<std::uint32_t>
	{
		using Vec = __m128i;
		static constexpr std::size_t Lanes = 4;
		static constexpr std::size_t Chunk = std::size_t{ 1 } << 20;

		static Vec Load(const std::uint32_t* const p) noexcept
		{
			return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
		}

		static Vec Splat(const std::uint32_t v) noexcept
		{
			return _mm_set1_epi32(static_cast<int>(v));
		}

		static Vec Zero() noexcept
		{
			return _mm_setzero_si128();
		}

		static Vec SubEq(const Vec acc, const Vec x, const Vec v) noexcept
		{
			return _mm_sub_epi32(acc, _mm_cmpeq_epi32(x, v));
		}

		static std::uint64_t Sum(const Vec a) noexcept
		{
			const auto zero = _mm_setzero_si128();
			alignas(16) std::uint64_t two[2];
			_mm_store_si128(reinterpret_cast<__m128i*>(two), _mm_add_epi64(_mm_unpacklo_epi32(a, zero), _mm_unpackhi_epi32(a, zero)));
			return two[0] + two[1];
		}
	};

#endif

	/**
	 * @brief Compares `vectors` vectors starting at first with reasons First..First+Cnt-1 and adds the totals to
	 *        sums[First..First+Cnt).
	 * @tparam Lane Unsigned lane type.
	 * @tparam First First reason value in this block.
	 * @tparam Cnt Number of reasons in this block; their accumulators stay in registers.
	 * @param first First lane.
	 * @param vectors Number of full vectors to process; at most Ops<Lane>::Chunk.
	 * @param sums Per-reason totals.
	 */
	template <class Lane, std::size_t First, std::size_t Cnt>
	inline void Block(const Lane* const first, const std::size_t vectors, std::uint64_t* const sums) noexcept
	{
		using Op = Ops<Lane>;
		typename Op::Vec wanted[Cnt];
		typename Op::Vec accumulator[Cnt];
		for (std::size_t k = 0; k < Cnt; ++k)
		{
			wanted[k] = Op::Splat(static_cast<Lane>(First + k));
			accumulator[k] = Op::Zero();
		}
		for (std::size_t v = 0; v < vectors; ++v)
		{
			const auto x = Op::Load(first + (v * Op::Lanes));
			for (std::size_t k = 0; k < Cnt; ++k) { accumulator[k] = Op::SubEq(accumulator[k], x, wanted[k]); }
		}
		for (std::size_t k = 0; k < Cnt; ++k) { sums[First + k] += Op::Sum(accumulator[k]); }
	}

	/**
	 * @brief Runs Block over all N reasons in groups of G, recursively at compile time.
	 * @tparam Lane Unsigned lane type.
	 * @tparam N Total number of reasons.
	 * @tparam G Reasons per group.
	 * @tparam First First reason of the group being processed.
	 * @param first First lane.
	 * @param vectors Number of full vectors.
	 * @param sums Per-reason totals.
	 */
	template <class Lane, std::size_t N, std::size_t G, std::size_t First = 0>
	inline void Groups(const Lane* const first, const std::size_t vectors, std::uint64_t* const sums) noexcept
	{
		if constexpr (First < N)
		{
			constexpr std::size_t Cnt = ((N - First) < G) ? (N - First) : G;
			Block<Lane, First, Cnt>(first, vectors, sums);
			Groups<Lane, N, G, First + Cnt>(first, vectors, sums);
		}
	}

	/**
	 * @brief Adds to counts[0..N) how many lanes equal each of 0..N-1.
	 * @tparam Lane std::uint8_t, std::uint16_t or std::uint32_t; N must fit in Lane.
	 * @tparam N Number of reasons.
	 * @param first First lane. Unaligned is fine.
	 * @param count Number of lanes.
	 * @param counts Per-reason totals, added to.
	 * @return The number of lanes that were valid reasons; the rest are invalid.
	 */
	template <class Lane, std::size_t N>
	inline std::uint64_t CountEqual(const Lane* const first, const std::size_t count, std::uint64_t* const counts) noexcept
	{
		using Op = Ops<Lane>;
		std::uint64_t sums[N] = {};
		std::size_t done = 0;
		while ((count - done) >= Op::Lanes)
		{
			const auto available = (count - done) / Op::Lanes;
			const auto vectors = (available < Op::Chunk) ? available : Op::Chunk;
			Groups<Lane, N, GroupSize>(first + done, vectors, sums);
			done += vectors * Op::Lanes;
		}
		if (done < count)
		{
			CountScalar<Lane, N>(first + done, count - done, sums);
		}
		std::uint64_t valid = 0;
		for (std::size_t reason = 0; reason < N; ++reason)
		{
			counts[reason] += sums[reason];
			valid += sums[reason];
		}
		return valid;
	}

#else

	/**
	 * @brief Scalar-only build: same contract as the SIMD version.
	 */
	template <class Lane, std::size_t N>
	inline std::uint64_t CountEqual(const Lane* const first, const std::size_t count, std::uint64_t* const counts) noexcept
	{
		return CountScalar<Lane, N>(first, count, counts);
	}

#endif
} // namespace whynot::detail::simd

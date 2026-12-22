/**
 * @file report.hpp
 * @brief Text, JSON and CSV reports of a snapshot. Allocates: call it outside the hot loop.
 *
 * Does not include tracker.hpp; include both when you count and report.
 */
#pragma once

#include <whynot/detail/format.hpp>
#include <whynot/detail/utf8.hpp>
#include <whynot/reason_enum.hpp>
#include <whynot/snapshot.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace whynot
{
	namespace detail
	{
		/**
		 * @brief Sum of the per-reason counts, excluding invalid(); the denominator of the text shares.
		 * @param snap Snapshot to total.
		 */
		template <class R, bool E>
		std::uint64_t ValidReasonTotal(const snapshot<R, E>& snap)
		{
			std::uint64_t total = 0;
			for (std::size_t i = 0; i < reason_count<R>; ++i) { total += snap[static_cast<R>(i)]; }
			return total;
		}
	} // namespace detail

	/**
	 * @brief Human-readable report: totals, then each reason's count and share of rejections.
	 * @tparam R Reason enum.
	 * @tparam E Whether the snapshot is from an enabled tracker; a disabled one reports zeros.
	 * @param snap Snapshot to report.
	 * @param labels One label per reason, in enum order. The size is checked at compile time; labels are
	 *        copied immediately, so the views need not outlive the call.
	 * @return The report. Shares have one decimal and are of rejections with a valid reason (0.0% when there
	 *         are none); invalid() is shown on its own line.
	 * @throws std::invalid_argument when a label is not valid UTF-8.
	 */
	template <class R, bool E>
	[[nodiscard]] std::string to_text(const snapshot<R, E>& snap, const std::array<std::string_view, reason_count<R>>& labels)
	{
		detail::RequireUtf8(labels);
		const auto validTotal = detail::ValidReasonTotal(snap);
		std::string out = "evaluated: ";
		detail::AppendNumber(out, snap.evaluated());
		out += "\naccepted:  ";
		detail::AppendNumber(out, snap.accepted());
		out += "\nrejected:  ";
		detail::AppendNumber(out, snap.rejected());
		out += "\ninvalid:   ";
		detail::AppendNumber(out, snap.invalid());
		out += " (included in rejected, excluded from shares)\nrejections by first failing rule:\n";
		for (std::size_t i = 0; i < labels.size(); ++i)
		{
			const auto count = snap[static_cast<R>(i)];
			out += "  ";
			out += labels[i];
			out += ": ";
			detail::AppendNumber(out, count);
			out += " (";
			detail::AppendPercent(out, count, validTotal);
			out += ")\n";
		}
		return out;
	}

	/**
	 * @brief Machine-readable report as one JSON object:
	 *        {"schema_version":1,"evaluated":..,"accepted":..,"rejected":..,"invalid":..,
	 *         "reasons":[{"index":0,"label":"..","count":..},...]}
	 * @tparam R Reason enum.
	 * @tparam E Whether the snapshot is from an enabled tracker; a disabled one reports zeros.
	 * @param snap Snapshot to report.
	 * @param labels One label per reason, in enum order (size checked at compile time).
	 * @return Compact JSON with exact integer counts, zero buckets included, in enum order. Reasons are an array
	 *         of objects, so duplicate labels lose no data.
	 * @throws std::invalid_argument when a label is not valid UTF-8.
	 */
	template <class R, bool E>
	[[nodiscard]] std::string to_json(const snapshot<R, E>& snap, const std::array<std::string_view, reason_count<R>>& labels)
	{
		detail::RequireUtf8(labels);
		std::string out = "{\"schema_version\":1,\"evaluated\":";
		detail::AppendNumber(out, snap.evaluated());
		out += ",\"accepted\":";
		detail::AppendNumber(out, snap.accepted());
		out += ",\"rejected\":";
		detail::AppendNumber(out, snap.rejected());
		out += ",\"invalid\":";
		detail::AppendNumber(out, snap.invalid());
		out += ",\"reasons\":[";
		for (std::size_t i = 0; i < labels.size(); ++i)
		{
			if (i != 0)
			{
				out += ',';
			}
			out += "{\"index\":";
			detail::AppendNumber(out, i);
			out += ",\"label\":";
			detail::AppendJsonString(out, labels[i]);
			out += ",\"count\":";
			detail::AppendNumber(out, snap[static_cast<R>(i)]);
			out += '}';
		}
		out += "]}";
		return out;
	}

	/**
	 * @brief Machine-readable report as RFC 4180 CSV with "\n" line ends: the header "index,label,count", one row per
	 *        reason in enum order, then the totals as rows with an empty index (evaluated, accepted, rejected,
	 *        invalid).
	 * @tparam R Reason enum.
	 * @tparam E Whether the snapshot is from an enabled tracker; a disabled one reports zeros.
	 * @param snap Snapshot to report.
	 * @param labels One label per reason, in enum order (size checked at compile time).
	 * @return CSV with exact integer counts and zero buckets included. A label containing a comma, double quote, CR
	 *         or LF is quoted. Duplicate labels keep their own rows.
	 * @throws std::invalid_argument when a label is not valid UTF-8.
	 */
	template <class R, bool E>
	[[nodiscard]] std::string to_csv(const snapshot<R, E>& snap, const std::array<std::string_view, reason_count<R>>& labels)
	{
		detail::RequireUtf8(labels);
		std::string out = "index,label,count\n";
		for (std::size_t i = 0; i < labels.size(); ++i)
		{
			detail::AppendNumber(out, i);
			out += ',';
			detail::AppendCsvField(out, labels[i]);
			out += ',';
			detail::AppendNumber(out, snap[static_cast<R>(i)]);
			out += '\n';
		}
		out += ",evaluated,";
		detail::AppendNumber(out, snap.evaluated());
		out += "\n,accepted,";
		detail::AppendNumber(out, snap.accepted());
		out += "\n,rejected,";
		detail::AppendNumber(out, snap.rejected());
		out += "\n,invalid,";
		detail::AppendNumber(out, snap.invalid());
		out += '\n';
		return out;
	}

	/**
	 * @brief Counters in the Prometheus text exposition format: whynot_rejected_total{reason="..."} per reason in enum
	 *        order, then whynot_accepted_total and whynot_invalid_total.
	 * @tparam R Reason enum.
	 * @tparam E Whether the snapshot is from an enabled tracker; a disabled one reports zeros.
	 * @param snap Snapshot to report.
	 * @param labels One label per reason, in enum order (size checked at compile time).
	 * @return Text ending in "\n". Backslash, double quote and line feed in a label are escaped as the format requires.
	 * @throws std::invalid_argument when a label is not valid UTF-8.
	 */
	template <class R, bool E>
	[[nodiscard]] std::string to_prometheus(const snapshot<R, E>& snap, const std::array<std::string_view, reason_count<R>>& labels)
	{
		detail::RequireUtf8(labels);
		std::string out = "# TYPE whynot_rejected_total counter\n";
		for (std::size_t i = 0; i < labels.size(); ++i)
		{
			out += "whynot_rejected_total{reason=\"";
			for (const auto character : labels[i])
			{
				if ((character == '\\') || (character == '"'))
				{
					out += '\\';
					out += character;
				}
				else if (character == '\n')
				{
					out += "\\n";
				}
				else
				{
					out += character;
				}
			}
			out += "\"} ";
			detail::AppendNumber(out, snap[static_cast<R>(i)]);
			out += '\n';
		}
		out += "# TYPE whynot_accepted_total counter\nwhynot_accepted_total ";
		detail::AppendNumber(out, snap.accepted());
		out += "\n# TYPE whynot_invalid_total counter\nwhynot_invalid_total ";
		detail::AppendNumber(out, snap.invalid());
		out += '\n';
		return out;
	}

	/**
	 * @brief The n most frequent rejection reasons.
	 * @tparam R Reason enum.
	 * @tparam E Whether the snapshot is from an enabled tracker.
	 * @param snap Snapshot to read.
	 * @param n Most entries wanted; fewer are returned when fewer reasons have a non-zero count.
	 * @return Pairs of reason and count, largest count first; equal counts keep enum order. Allocates; not for the hot path.
	 */
	template <class R, bool E>
	[[nodiscard]] std::vector<std::pair<R, std::uint64_t>> top(const snapshot<R, E>& snap, const std::size_t n)
	{
		std::vector<std::pair<R, std::uint64_t>> all;
		for (std::size_t i = 0; i < reason_count<R>; ++i)
		{
			const auto reason = static_cast<R>(i);
			if (snap[reason] != 0)
			{
				all.emplace_back(reason, snap[reason]);
			}
		}
		std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
		if (all.size() > n)
		{
			all.resize(n);
		}
		return all;
	}

} // namespace whynot

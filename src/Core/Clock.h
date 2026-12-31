#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

// Game-independent time math for the menu, so it can be tested off the game.
namespace TOD::Core
{
	inline constexpr int kMinutesPerDay = 24 * 60;
	inline constexpr int kDialStepMinutes = 30;
	inline constexpr int kMaxDays = 24;

	inline constexpr std::array<const char*, 12> kMonths{
		"Morning Star", "Sun's Dawn", "First Seed", "Rain's Hand", "Second Seed", "Midyear",
		"Sun's Height", "Last Seed", "Hearthfire", "Frostfall", "Sun's Dusk", "Evening Star"
	};
	inline constexpr std::array<int, 12> kMonthDays{ 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	inline constexpr std::array<const char*, 7> kWeekdays{ "Sundas", "Morndas", "Tirdas", "Middas", "Turdas", "Fredas", "Loredas" };

	/** @brief A moment on the Tamrielic calendar. Month 0-11, day 1-31, minute 0-1439, weekday 0-6 (Sundas). */
	struct Moment
	{
		int year{ 201 };
		int month{ 0 };
		int day{ 1 };
		int minute{ 0 };
		int weekday{ 0 };
	};

	/** @brief The moment a_minutes after a_from. */
	[[nodiscard]] inline Moment Advance(Moment a_from, long long a_minutes)
	{
		long long total = a_from.minute + (std::max)(0LL, a_minutes);
		auto days = total / kMinutesPerDay;
		a_from.minute = static_cast<int>(total % kMinutesPerDay);
		a_from.weekday = static_cast<int>((a_from.weekday + days) % 7);
		while (days-- > 0) {
			if (++a_from.day > kMonthDays[static_cast<std::size_t>(a_from.month)]) {
				a_from.day = 1;
				if (++a_from.month == 12) {
					a_from.month = 0;
					++a_from.year;
				}
			}
		}
		return a_from;
	}

	[[nodiscard]] inline std::string Ordinal(int a_day)
	{
		const int tens = a_day % 100;
		const char* suffix = (tens >= 11 && tens <= 13) ? "th" : a_day % 10 == 1 ? "st" : a_day % 10 == 2 ? "nd" : a_day % 10 == 3 ? "rd" : "th";
		return std::to_string(a_day) + suffix;
	}

	/** @brief "6:30 PM" in 12-hour mode, "18:30" in 24-hour mode. */
	[[nodiscard]] inline std::string FormatTime(int a_minute, bool a_twelveHour)
	{
		const int hour = a_minute / 60;
		const int minute = a_minute % 60;
		char text[16]{};
		if (a_twelveHour) {
			const int shown = hour % 12 == 0 ? 12 : hour % 12;
			std::snprintf(text, sizeof(text), "%d:%02d %s", shown, minute, hour < 12 ? "AM" : "PM");
		} else {
			std::snprintf(text, sizeof(text), "%02d:%02d", hour, minute);
		}
		return text;
	}

	/** @brief "Morndas, 17th of Last Seed, 4E 201". */
	[[nodiscard]] inline std::string FormatDate(const Moment& a_moment)
	{
		return std::string(kWeekdays[static_cast<std::size_t>(a_moment.weekday)]) + ", " + Ordinal(a_moment.day) + " of " +
		       kMonths[static_cast<std::size_t>(a_moment.month)] + ", 4E " + std::to_string(a_moment.year);
	}

	/** @brief Minutes from a_now until the clock next reads a_target; a full day when they are equal. */
	[[nodiscard]] inline int MinutesUntil(int a_now, int a_target)
	{
		const int delta = ((a_target - a_now) % kMinutesPerDay + kMinutesPerDay) % kMinutesPerDay;
		return delta == 0 ? kMinutesPerDay : delta;
	}

	/** @brief Dial angle in turns (0 at the top, clockwise) to a time of day, snapped to the dial step. */
	[[nodiscard]] inline int DialToMinute(double a_turns)
	{
		a_turns -= std::floor(a_turns);
		const int steps = kMinutesPerDay / kDialStepMinutes;
		const int step = static_cast<int>(std::lround(a_turns * steps)) % steps;
		return step * kDialStepMinutes;
	}

	/** @brief Dial angle in turns to a whole number of days, 1 to kMaxDays. */
	[[nodiscard]] inline int DialToDays(double a_turns)
	{
		a_turns -= std::floor(a_turns);
		const int days = static_cast<int>(std::lround(a_turns * kMaxDays));
		return days == 0 ? kMaxDays : days;
	}

	/**
	 * @brief Typed digits to minutes of the day, or -1 while they are not a valid time.
	 * "630" or "0630" is 6:30; in 12-hour mode a_pm moves 1-11 into the afternoon and 12 AM is midnight.
	 */
	[[nodiscard]] inline int ParseTyped(const std::string& a_digits, bool a_twelveHour, bool a_pm)
	{
		if (a_digits.empty() || a_digits.size() > 4)
			return -1;
		int value = std::stoi(a_digits);
		int hour = a_digits.size() <= 2 ? value : value / 100;
		int minute = a_digits.size() <= 2 ? 0 : value % 100;
		if (minute > 59)
			return -1;
		if (a_twelveHour) {
			if (hour < 1 || hour > 12)
				return -1;
			hour %= 12;
			if (a_pm)
				hour += 12;
		} else if (hour > 23) {
			return -1;
		}
		return hour * 60 + minute;
	}

	/** @brief The look of the sky at a time of day. */
	struct Sky
	{
		std::uint32_t top;
		std::uint32_t horizon;
		double night;  ///< 0 in full day, 1 in full night: blends day and night artwork and fades in the stars.
	};

	[[nodiscard]] inline std::uint32_t Mix(std::uint32_t a_a, std::uint32_t a_b, double a_t)
	{
		a_t = std::clamp(a_t, 0.0, 1.0);
		std::uint32_t out = 0;
		for (int shift = 0; shift <= 16; shift += 8) {
			const double x = ((a_a >> shift) & 0xFF) * (1 - a_t) + ((a_b >> shift) & 0xFF) * a_t;
			out |= static_cast<std::uint32_t>(std::lround(x)) << shift;
		}
		return out;
	}

	/** @brief Sunrise, midday, golden glow, sunset, then black with stars. */
	[[nodiscard]] inline Sky SkyAt(int a_minute)
	{
		struct Key
		{
			double hour;
			std::uint32_t top, horizon;
			double night;
		};
		static constexpr std::array<Key, 10> keys{ {
			{ 0.0, 0x02030A, 0x080C1C, 1.0 },
			{ 4.5, 0x02030A, 0x0B1226, 1.0 },
			{ 5.5, 0x1C2350, 0xE0744A, 0.6 },   // sunrise
			{ 7.0, 0x4F7FC4, 0xF2B06A, 0.15 },
			{ 12.0, 0x2E6FD8, 0xA9D2F5, 0.0 },  // midday
			{ 16.5, 0x3C74C9, 0xE9C98A, 0.0 },
			{ 18.0, 0x5A5FA8, 0xF7A548, 0.1 },  // glow
			{ 19.5, 0x2A2257, 0xD9503A, 0.45 }, // sunset
			{ 21.0, 0x05060F, 0x141430, 1.0 },  // black with stars
			{ 24.0, 0x02030A, 0x080C1C, 1.0 },
		} };
		const double hour = a_minute / 60.0;
		for (std::size_t i = 1; i < keys.size(); ++i) {
			if (hour <= keys[i].hour) {
				const auto& a = keys[i - 1];
				const auto& b = keys[i];
				const double t = (hour - a.hour) / (b.hour - a.hour);
				return { Mix(a.top, b.top, t), Mix(a.horizon, b.horizon, t), a.night + (b.night - a.night) * t };
			}
		}
		return { keys[0].top, keys[0].horizon, 1.0 };
	}

	inline constexpr double kSunrise = 6.0;
	inline constexpr double kSunset = 20.0;

	/**
	 * @brief Where a body sits on the dial's upper half: 0 at the left horizon, 1 at the right, or < 0 below the horizon.
	 * The sun rises at 6:00 and sets at 20:00; the moons cross the night the other way round, Secunda a little behind Masser.
	 */
	[[nodiscard]] inline double SunArc(int a_minute)
	{
		const double hour = a_minute / 60.0;
		return hour < kSunrise || hour > kSunset ? -1.0 : (hour - kSunrise) / (kSunset - kSunrise);
	}

	[[nodiscard]] inline double MoonArc(int a_minute, double a_lagHours)
	{
		double hour = a_minute / 60.0 - a_lagHours;
		if (hour < kSunset)
			hour += 24.0;
		const double night = 24.0 - (kSunset - kSunrise);
		const double t = (hour - kSunset) / night;
		return t < 0.0 || t > 1.0 ? -1.0 : t;
	}
}

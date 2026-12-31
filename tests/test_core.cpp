#include "Core/Clock.h"

#include <cstdio>
#include <cstdlib>

using namespace TOD::Core;

static int failures = 0;
#define CHECK(x)                                                    \
	do {                                                            \
		if (!(x)) {                                                 \
			std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); \
			++failures;                                             \
		}                                                           \
	} while (0)

int main()
{
	CHECK(FormatTime(0, true) == "12:00 AM");
	CHECK(FormatTime(12 * 60, true) == "12:00 PM");
	CHECK(FormatTime(18 * 60 + 30, true) == "6:30 PM");
	CHECK(FormatTime(18 * 60 + 30, false) == "18:30");
	CHECK(FormatTime(5, false) == "00:05");

	CHECK(MinutesUntil(600, 660) == 60);
	CHECK(MinutesUntil(660, 600) == 23 * 60);
	CHECK(MinutesUntil(600, 600) == kMinutesPerDay);

	CHECK(DialToMinute(0.0) == 0);
	CHECK(DialToMinute(0.5) == 12 * 60);
	CHECK(DialToMinute(0.25 + 0.001) == 6 * 60);
	CHECK(DialToMinute(0.999) == 0);
	CHECK(DialToMinute(-0.25) == 18 * 60);
	CHECK(DialToMinute(1.0 / 48.0) == 30);
	CHECK(DialToDays(0.5) == 12);
	CHECK(DialToDays(0.0) == kMaxDays);
	CHECK(DialToDays(1.0 / 24.0) == 1);

	CHECK(ParseTyped("630", true, false) == 6 * 60 + 30);
	CHECK(ParseTyped("630", true, true) == 18 * 60 + 30);
	CHECK(ParseTyped("12", true, false) == 0);
	CHECK(ParseTyped("12", true, true) == 12 * 60);
	CHECK(ParseTyped("1345", false, false) == 13 * 60 + 45);
	CHECK(ParseTyped("2400", false, false) == -1);
	CHECK(ParseTyped("0", true, false) == -1);
	CHECK(ParseTyped("1260", true, false) == -1);
	CHECK(ParseTyped("", true, false) == -1);

	Moment m{ 201, 7, 31, 23 * 60, 1 };  // Morndas, 31st of Last Seed, 23:00
	auto n = Advance(m, 120);
	CHECK(n.month == 8 && n.day == 1 && n.minute == 60 && n.weekday == 2);
	CHECK(FormatDate(n) == "Tirdas, 1st of Hearthfire, 4E 201");
	Moment e{ 201, 11, 31, 0, 0 };
	auto y = Advance(e, kMinutesPerDay);
	CHECK(y.year == 202 && y.month == 0 && y.day == 1 && y.weekday == 1);
	CHECK(Ordinal(11) == "11th" && Ordinal(22) == "22nd" && Ordinal(23) == "23rd" && Ordinal(21) == "21st");

	CHECK(SunArc(6 * 60) == 0.0);
	CHECK(SunArc(13 * 60) == 0.5);
	CHECK(SunArc(3 * 60) < 0);
	CHECK(MoonArc(20 * 60, 0) == 0.0);
	CHECK(MoonArc(13 * 60, 0) < 0);
	CHECK(MoonArc(1 * 60, 0) == 0.5);
	CHECK(SkyAt(0).night == 1.0 && SkyAt(12 * 60).night == 0.0);

	if (failures == 0)
		std::printf("all passed\n");
	return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

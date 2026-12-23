// Copyright (c) 2026 MishMashTrader
// Licensed under the MIT License. See the LICENSE file or https://opensource.org/licenses/MIT
//
// Anchored VbP: an anchored volume / delta profile drawn at the right edge
// of the chart.
//
// The profile covers the bars from an anchor bar to the last bar, and the
// anchor comes from the Calculation Method:
//
//   Rotation          the most recent swing of at least Rotation Size points
//                     (Swing Mode 1), or that many swings back. It re-anchors
//                     when a counter-rotation of that size prints. Optionally
//                     the size scales with volatility: the larger of Rotation
//                     Size and ATR Multiple x the 1-minute ATR, built from
//                     the chart's trades.
//   Time Based        Day, RTH, Globex, the active session (RTH or Globex),
//                     Week, Month or Quarter.
//   Rolling Lookback  the last N trading days, including today.
//   Manual Line       a vertical line the user drags to the anchor bar.
//
// Each row of the profile covers Ticks Per Bar ticks. In Volume mode the
// row length is its volume and the POC and value area rows get their own
// colors. In Delta mode the length is |Ask - Bid volume|, blue for positive
// and red for negative, and rows under Threshold get a third color. Split
// mode draws delta to the left of a centre line and volume to the right.
// POC, VAH and VAL are also drawn as subgraphs from the anchor, and an
// optional label names the profile above it, below it, or both.
//
// On a Trade DOM the profile can fill one of the DOM's General Purpose
// columns instead of the chart's right edge.

#include "sierrachart.h"

#include <math.h>
#include <stdint.h>
#include <string.h>
#include <vector>

SCDLLName("MishMashTrader Studies: Anchored VbP")

enum VbPCalculationMethodEnum
{
	VBP_METHOD_ROTATION = 0,
	VBP_METHOD_TIME_BASED = 1,
	VBP_METHOD_ROLLING_LOOKBACK = 2,
	VBP_METHOD_MANUAL_LINE = 3
};

enum VbPTimePeriodEnum
{
	VBP_PERIOD_DAY = 0,
	VBP_PERIOD_RTH = 1,
	VBP_PERIOD_GLOBEX = 2,
	VBP_PERIOD_ACTIVE_SESSION = 3,
	VBP_PERIOD_WEEK = 4,
	VBP_PERIOD_MONTH = 5,
	VBP_PERIOD_QUARTER = 6
};

enum VbPDisplayModeEnum
{
	VBP_DISPLAY_VOLUME = 0,
	VBP_DISPLAY_DELTA = 1,
	VBP_DISPLAY_SPLIT = 2
};

enum VbPTextAlignmentEnum
{
	VBP_TEXT_LEFT = 0,
	VBP_TEXT_CENTER = 1,
	VBP_TEXT_RIGHT = 2
};

enum VbPLabelPositionEnum
{
	VBP_LABEL_TOP = 0,
	VBP_LABEL_BOTTOM = 1,
	VBP_LABEL_TOP_AND_BOTTOM = 2
};

enum VbPLegProfileEnum
{
	VBP_LEG_CURRENT = 0,
	VBP_LEG_CURRENT_AND_PREVIOUS = 1,
	VBP_LEG_PREVIOUS_ONLY = 2
};

// Input numbers. Each chart saves its inputs by number, so a number never
// changes once given, and a new input takes a number above the highest. The
// order the inputs are listed in is set separately, in
// VBP_INPUT_DISPLAY_ORDER.
enum VbPInputEnum
{
	VBP_IN_CALCULATION_METHOD = 0,
	VBP_IN_ROTATION_SIZE = 1,
	VBP_IN_SWING_MODE = 2,
	VBP_IN_TIME_PERIOD = 3,
	VBP_IN_GLOBEX_OPEN_TIME = 4,
	VBP_IN_RTH_OPEN_TIME = 5,
	VBP_IN_RTH_CLOSE_TIME = 6,
	VBP_IN_LOOKBACK_DAYS = 7,
	VBP_IN_DISPLAY_MODE = 11,
	VBP_IN_TICKS_PER_BAR = 12,
	VBP_IN_PROFILE_WIDTH = 13,
	VBP_IN_POSITION_OFFSET = 14,
	VBP_IN_SHOW_NUMBERS = 15,
	VBP_IN_THRESHOLD = 16,
	VBP_IN_VALUE_AREA_PERCENT = 17,
	VBP_IN_FONT_SIZE = 18,
	VBP_IN_TEXT_ALIGNMENT = 19,
	VBP_IN_BOLD = 20,
	VBP_IN_OUTLINE = 21,
	VBP_IN_DOM_COLUMN = 22,
	VBP_IN_VERTICAL_ADJUST = 23,
	VBP_IN_FILL_SPACE_BARS = 24,
	VBP_IN_OPACITY = 25,
	VBP_IN_COLOR_BY_PERCENT_OF_POC = 26,
	VBP_IN_LOW_VOLUME_COLOR = 27,
	VBP_IN_HIGH_VOLUME_COLOR = 36,
	VBP_IN_ANCHOR_DATE_TIME = 37,
	VBP_IN_BOXED_DELTA = 38,
	VBP_IN_ANCHOR_HEADER = 39,
	VBP_IN_PROFILE_HEADER = 40,
	VBP_IN_POSITION_HEADER = 41,
	VBP_IN_BAR_STYLE_HEADER = 42,
	VBP_IN_NUMBERS_HEADER = 43,
	VBP_IN_POC_COLORS_HEADER = 44,
	VBP_IN_VOLUME_TICKS_PER_BAR = 45,
	VBP_IN_DELTA_SIDE_WIDTH = 46,
	VBP_IN_VOLUME_SIDE_WIDTH = 47,
	VBP_IN_SPLIT_HEADER = 48,
	VBP_IN_ATR_MULTIPLE = 50,
	VBP_IN_ATR_LENGTH = 51,
	VBP_IN_LEG_PROFILE = 52,
	VBP_IN_ROTATION_HEADER = 53,
	VBP_IN_DELTA_HEADER = 54,
	VBP_IN_SPLIT_GAP = 55,
	VBP_IN_LABELS_HEADER = 56,
	VBP_IN_LABEL_POSITION = 57,
	VBP_IN_CURRENT_LEG_LABEL = 58,
	VBP_IN_PREVIOUS_LEG_LABEL = 59
};

// The inputs as listed on the Settings and Inputs tab, grouped under their
// header rows.
const int VBP_INPUT_DISPLAY_ORDER[] =
{
	VBP_IN_ANCHOR_HEADER,
	VBP_IN_CALCULATION_METHOD, VBP_IN_TIME_PERIOD, VBP_IN_GLOBEX_OPEN_TIME, VBP_IN_RTH_OPEN_TIME,
	VBP_IN_RTH_CLOSE_TIME, VBP_IN_LOOKBACK_DAYS, VBP_IN_ANCHOR_DATE_TIME,

	VBP_IN_ROTATION_HEADER,
	VBP_IN_ROTATION_SIZE, VBP_IN_SWING_MODE, VBP_IN_ATR_MULTIPLE, VBP_IN_ATR_LENGTH, VBP_IN_LEG_PROFILE,

	VBP_IN_PROFILE_HEADER,
	VBP_IN_DISPLAY_MODE, VBP_IN_TICKS_PER_BAR, VBP_IN_VALUE_AREA_PERCENT,

	VBP_IN_DELTA_HEADER,
	VBP_IN_THRESHOLD, VBP_IN_BOXED_DELTA,

	VBP_IN_SPLIT_HEADER,
	VBP_IN_VOLUME_TICKS_PER_BAR, VBP_IN_DELTA_SIDE_WIDTH, VBP_IN_VOLUME_SIDE_WIDTH, VBP_IN_SPLIT_GAP,

	VBP_IN_POSITION_HEADER,
	VBP_IN_PROFILE_WIDTH, VBP_IN_POSITION_OFFSET, VBP_IN_FILL_SPACE_BARS, VBP_IN_DOM_COLUMN, VBP_IN_VERTICAL_ADJUST,

	VBP_IN_BAR_STYLE_HEADER,
	VBP_IN_OPACITY, VBP_IN_OUTLINE,

	VBP_IN_NUMBERS_HEADER,
	VBP_IN_SHOW_NUMBERS, VBP_IN_FONT_SIZE, VBP_IN_TEXT_ALIGNMENT, VBP_IN_BOLD,

	VBP_IN_LABELS_HEADER,
	VBP_IN_LABEL_POSITION, VBP_IN_CURRENT_LEG_LABEL, VBP_IN_PREVIOUS_LEG_LABEL,

	VBP_IN_POC_COLORS_HEADER,
	VBP_IN_COLOR_BY_PERCENT_OF_POC, VBP_IN_LOW_VOLUME_COLOR, VBP_IN_HIGH_VOLUME_COLOR,
};

// Subgraphs. The first three are the POC and value area lines; the rest only
// hold colors and styles for the drawing.
enum VbPSubgraphEnum
{
	VBP_SG_POC = 0,
	VBP_SG_VAH = 1,
	VBP_SG_VAL = 2,
	VBP_SG_VOLUME_COLOR = 3,
	VBP_SG_VALUE_AREA_COLOR = 4,
	VBP_SG_POC_COLOR = 5,
	VBP_SG_POSITIVE_DELTA_COLOR = 6,
	VBP_SG_NEGATIVE_DELTA_COLOR = 7,
	VBP_SG_THRESHOLD_COLOR = 8,
	VBP_SG_TEXT_COLOR = 9,
	VBP_SG_OUTLINE_COLOR = 10,
	VBP_SG_ANCHOR_LINE = 11,
	VBP_SG_LABEL_COLOR = 12,
	VBP_NUM_SUBGRAPHS = 13
};

const int VBP_NUM_LINE_SUBGRAPHS = 3;

// Trade DOM General Purpose columns 1 to 5, in the order of the input list.
const n_ACSIL::DOMColumnTypeEnum VBP_DOM_COLUMNS[5] =
{
	n_ACSIL::DOM_COLUMN_GENERAL_PURPOSE_1,
	n_ACSIL::DOM_COLUMN_GENERAL_PURPOSE_2,
	n_ACSIL::DOM_COLUMN_GENERAL_PURPOSE_3,
	n_ACSIL::DOM_COLUMN_GENERAL_PURPOSE_4,
	n_ACSIL::DOM_COLUMN_GENERAL_PURPOSE_5
};

const int VBP_MAX_PIVOTS = 32;
const int VBP_MAX_DAY_STARTS = 256;  // covers the 250 day lookback limit

const int VBP_PREVIOUS_LEG_GAP = 10;  // pixels between the two profiles
const int VBP_LABEL_GAP = 4;  // pixels between a profile and its label
const int VBP_MAX_ATR_LENGTH = 240;

const int VBP_PERSISTENT_POINTER_STATE = 1;
const int VBP_PERSISTENT_INT_ANCHOR_LINE = 1;
const int VBP_PERSISTENT_DOUBLE_ANCHOR_LINE_TIME = 1;

// Extra ticks reserved when a profile grows downward, so a falling market
// doesn't shift the whole array on every new low.
const int VBP_PROFILE_GROW_MARGIN = 64;

struct s_VbPLevel
{
	double Volume = 0;
	double BidVolume = 0;
	double AskVolume = 0;
};

// Volume at each tick, stored densely from LowTick upward. Ticks with no
// trades stay at zero.
struct s_VbPProfile
{
	int LowTick = 0;
	std::vector<s_VbPLevel> Levels;

	void Clear()
	{
		Levels.clear();
	}

	s_VbPLevel& At(int Tick)
	{
		if (Levels.empty())
		{
			LowTick = Tick;
			Levels.resize(1);
		}
		else if (Tick < LowTick)
		{
			const int NewLowTick = Tick - VBP_PROFILE_GROW_MARGIN;
			Levels.insert(Levels.begin(), LowTick - NewLowTick, s_VbPLevel());
			LowTick = NewLowTick;
		}
		else if (Tick - LowTick >= static_cast<int>(Levels.size()))
		{
			Levels.resize(Tick - LowTick + 1);
		}

		return Levels[Tick - LowTick];
	}
};

// Everything needed to find the anchor, updated one bar at a time. Fixed
// size arrays keep it cheap to copy for the bar that is still forming.
struct s_VbPAnchorState
{
	// Rotation (zig zag)
	int Direction = 0;  // 1 = up leg, -1 = down leg, 0 = no leg yet
	double Extreme = 0;
	int ExtremeIndex = -1;
	double FirstHigh = 0, FirstLow = 0;
	int FirstHighIndex = -1, FirstLowIndex = -1;
	int Pivots[VBP_MAX_PIVOTS] = {};
	int NumPivots = 0;

	// Time based and rolling lookback
	int PreviousKey = 0;
	bool HasPreviousKey = false;
	int PeriodStartIndex = -1;
	int DayStarts[VBP_MAX_DAY_STARTS] = {};
	int NumDayStarts = 0;
};

// One drawn row of the profile, already grouped by Ticks Per Bar.
struct s_VbPRow
{
	int LowTick = 0;
	double Volume = 0;
	double Delta = 0;
	bool IsPOC = false;
	bool InValueArea = false;
};

// The 1-minute ATR for the volatility scaled rotation, built from the
// chart's trades as they are read, and the rotation size of each bar.
struct s_VbPAtrState
{
	int NextBar = 0;            // the bar being read
	int NextSub = 0;            // its next trade record
	bool BarStarted = false;    // its rotation size is set

	bool HaveMinute = false;
	int64_t MinuteKey = 0;
	int MinuteHigh = 0, MinuteLow = 0, MinuteClose = 0;
	bool HavePreviousClose = false;
	int PreviousClose = 0;
	int TrueRanges[VBP_MAX_ATR_LENGTH] = {};  // ticks
	int TrueRangeNext = 0, TrueRangeCount = 0;
	int64_t TrueRangeSum = 0;

	std::vector<double> BarRotation;  // points, 0 = not known yet
	bool Warned = false;
};

struct s_VbPState
{
	int NextAnchorBar = 0;
	s_VbPAnchorState Anchor;
	s_VbPAtrState Atr;

	int ProfileAnchor = -1;
	int NextProfileBar = 0;
	s_VbPProfile ClosedProfile;
	s_VbPProfile LiveProfile;  // closed bars plus the forming bar, reused each call

	double WrittenPOC = 0, WrittenVAH = 0, WrittenVAL = 0;
	int WrittenThroughIndex = -1;

	// Read by the drawing function.
	std::vector<s_VbPRow> Rows;
	int TicksPerRow = 1;

	// Split mode's volume rows when they use a different Ticks Per Bar;
	// empty otherwise.
	std::vector<s_VbPRow> VolumeRows;
	int VolumeTicksPerRow = 1;

	// The previous Rotation leg's profile, from the pivot before the anchor
	// through the anchor bar. Built once per leg; empty when the option is
	// off.
	int PrevLegStart = -1, PrevLegEnd = -1;
	std::vector<s_VbPRow> PrevRows;
	std::vector<s_VbPRow> PrevVolumeRows;

	// Leg Profile set to Previous Leg Only: the previous leg is drawn in
	// the current profile's place.
	bool PrevLegOnly = false;

	// The numbers collected while drawing the bars and written after them,
	// so no bar is painted over a number. Reused to avoid allocating.
	struct s_Number
	{
		int Top;
		double Value;
		COLORREF Color;
	};
	std::vector<s_Number> Numbers;

	// The last bar as of the previous call, to tell calls with no new trade
	// apart from real updates.
	int SeenArraySize = 0;
	double SeenLastVolume = -1;
};

/*==========================================================================*/
// Returns the date a bar's time belongs to, moving weekend dates to Monday.
// With NextDayFrom = Globex open, Sunday 18:00 belongs to Monday.
int VbP_ShiftedDate(const SCDateTime& BarDateTime, int NextDayFromTime)
{
	int Date = BarDateTime.GetDate();

	if (BarDateTime.GetTimeInSeconds() >= NextDayFromTime)
		++Date;

	const int DayOfWeek = SCDateTime(Date, 0).GetDayOfWeek();
	if (DayOfWeek == SATURDAY)
		Date += 2;
	else if (DayOfWeek == SUNDAY)
		Date += 1;

	return Date;
}

bool VbP_IsInRTH(SCStudyInterfaceRef sc, int BarIndex)
{
	const int Time = sc.BaseDateTimeIn[BarIndex].GetTimeInSeconds();
	return Time >= sc.Input[VBP_IN_RTH_OPEN_TIME].GetTime() && Time < sc.Input[VBP_IN_RTH_CLOSE_TIME].GetTime();
}

int VbP_TradingDate(SCStudyInterfaceRef sc, int BarIndex)
{
	return VbP_ShiftedDate(sc.BaseDateTimeIn[BarIndex], sc.Input[VBP_IN_GLOBEX_OPEN_TIME].GetTime());
}

// Key that changes at every RTH open and every RTH close. Bars after the RTH
// close belong to the next day's Globex session.
int VbP_SessionKey(SCStudyInterfaceRef sc, int BarIndex)
{
	const int SessionDate = VbP_ShiftedDate(sc.BaseDateTimeIn[BarIndex], sc.Input[VBP_IN_RTH_CLOSE_TIME].GetTime());
	return SessionDate * 2 + (VbP_IsInRTH(sc, BarIndex) ? 1 : 0);
}

int VbP_PeriodKey(SCStudyInterfaceRef sc, int BarIndex, int TimePeriod)
{
	const int TradingDate = VbP_TradingDate(sc, BarIndex);

	switch (TimePeriod)
	{
	case VBP_PERIOD_RTH:
	case VBP_PERIOD_GLOBEX:
	case VBP_PERIOD_ACTIVE_SESSION:
		return VbP_SessionKey(sc, BarIndex);

	case VBP_PERIOD_WEEK:
		return TradingDate - SCDateTime(TradingDate, 0).GetDayOfWeekMondayBased();

	case VBP_PERIOD_MONTH:
	{
		const SCDateTime Date(TradingDate, 0);
		return Date.GetYear() * 12 + Date.GetMonth();
	}

	case VBP_PERIOD_QUARTER:
	{
		const SCDateTime Date(TradingDate, 0);
		return Date.GetYear() * 4 + (Date.GetMonth() - 1) / 3;
	}

	default:
		return TradingDate;
	}
}

// Whether a bar's volume goes into the profile. Only the RTH and Globex
// periods leave bars out, so that during Globex the RTH profile stays as the
// last RTH session and the other way around.
bool VbP_IncludeBar(SCStudyInterfaceRef sc, int BarIndex)
{
	if (sc.Input[VBP_IN_CALCULATION_METHOD].GetIndex() != VBP_METHOD_TIME_BASED)
		return true;

	const int TimePeriod = sc.Input[VBP_IN_TIME_PERIOD].GetIndex();

	if (TimePeriod == VBP_PERIOD_RTH)
		return VbP_IsInRTH(sc, BarIndex);

	if (TimePeriod == VBP_PERIOD_GLOBEX)
		return !VbP_IsInRTH(sc, BarIndex);

	return true;
}

/*==========================================================================*/
// Appends to a fixed size list, dropping the oldest entry when it is full.
void VbP_PushIndex(int* p_List, int& r_Count, int MaxCount, int BarIndex)
{
	if (r_Count == MaxCount)
	{
		memmove(p_List, p_List + 1, (MaxCount - 1) * sizeof(int));
		--r_Count;
	}

	p_List[r_Count++] = BarIndex;
}

void VbP_AddPivot(s_VbPAnchorState& State, int BarIndex)
{
	VbP_PushIndex(State.Pivots, State.NumPivots, VBP_MAX_PIVOTS, BarIndex);
}

void VbP_ApplyRotationBar(SCStudyInterfaceRef sc, int BarIndex, s_VbPAnchorState& State, double RotationSize)
{
	const double High = sc.High[BarIndex];
	const double Low = sc.Low[BarIndex];

	if (State.Direction == 0)
	{
		if (State.FirstHighIndex < 0 || High > State.FirstHigh)
		{
			State.FirstHigh = High;
			State.FirstHighIndex = BarIndex;
		}

		if (State.FirstLowIndex < 0 || Low < State.FirstLow)
		{
			State.FirstLow = Low;
			State.FirstLowIndex = BarIndex;
		}

		if (State.FirstHigh - State.FirstLow < RotationSize)
			return;

		// The first leg runs from whichever extreme came first.
		if (State.FirstLowIndex <= State.FirstHighIndex)
		{
			VbP_AddPivot(State, State.FirstLowIndex);
			State.Direction = 1;
			State.Extreme = State.FirstHigh;
			State.ExtremeIndex = State.FirstHighIndex;
		}
		else
		{
			VbP_AddPivot(State, State.FirstHighIndex);
			State.Direction = -1;
			State.Extreme = State.FirstLow;
			State.ExtremeIndex = State.FirstLowIndex;
		}

		return;
	}

	if (State.Direction == 1)
	{
		if (High >= State.Extreme)
		{
			State.Extreme = High;
			State.ExtremeIndex = BarIndex;
		}
		else if (State.Extreme - Low >= RotationSize)
		{
			VbP_AddPivot(State, State.ExtremeIndex);
			State.Direction = -1;
			State.Extreme = Low;
			State.ExtremeIndex = BarIndex;
		}
	}
	else
	{
		if (Low <= State.Extreme)
		{
			State.Extreme = Low;
			State.ExtremeIndex = BarIndex;
		}
		else if (High - State.Extreme >= RotationSize)
		{
			VbP_AddPivot(State, State.ExtremeIndex);
			State.Direction = 1;
			State.Extreme = High;
			State.ExtremeIndex = BarIndex;
		}
	}
}

void VbP_ApplyAnchorBar(SCStudyInterfaceRef sc, int BarIndex, s_VbPAnchorState& State, double RotationSize)
{
	switch (sc.Input[VBP_IN_CALCULATION_METHOD].GetIndex())
	{
	case VBP_METHOD_ROTATION:
		VbP_ApplyRotationBar(sc, BarIndex, State, RotationSize);
		break;

	case VBP_METHOD_TIME_BASED:
	{
		const int TimePeriod = sc.Input[VBP_IN_TIME_PERIOD].GetIndex();
		const int Key = VbP_PeriodKey(sc, BarIndex, TimePeriod);
		const bool NewPeriod = !State.HasPreviousKey || Key != State.PreviousKey;

		State.PreviousKey = Key;
		State.HasPreviousKey = true;

		if (!NewPeriod)
			break;

		// For RTH and Globex, only a period of that kind moves the anchor.
		if ((TimePeriod == VBP_PERIOD_RTH || TimePeriod == VBP_PERIOD_GLOBEX) && !VbP_IncludeBar(sc, BarIndex))
			break;

		State.PeriodStartIndex = BarIndex;
		break;
	}

	case VBP_METHOD_ROLLING_LOOKBACK:
	{
		const int Key = VbP_TradingDate(sc, BarIndex);

		if (!State.HasPreviousKey || Key != State.PreviousKey)
			VbP_PushIndex(State.DayStarts, State.NumDayStarts, VBP_MAX_DAY_STARTS, BarIndex);

		State.PreviousKey = Key;
		State.HasPreviousKey = true;
		break;
	}
	}
}

/*==========================================================================*/
// Tick math, shared by the profile rows and the ATR.

int VbP_ToTick(double Price, double TickSize)
{
	return static_cast<int>(floor(Price / TickSize + 0.5));
}

int64_t VbP_FloorDiv(int64_t Value, int64_t Divisor)
{
	int64_t Result = Value / Divisor;
	if ((Value % Divisor != 0) && ((Value < 0) != (Divisor < 0)))
		--Result;
	return Result;
}

/*==========================================================================*/
// Volatility scaled rotation.

// One trade (or a whole bar read as one) into the 1-minute bars. A minute
// is closed, and its true range counted, when the first trade of the next
// minute arrives.
void VbP_AtrAddTrade(s_VbPAtrState& a, int Length, int64_t TimeUs, int High, int Low, int Close)
{
	const int64_t MinuteKey = VbP_FloorDiv(TimeUs, 60000000);

	if (!a.HaveMinute || MinuteKey != a.MinuteKey)
	{
		if (a.HaveMinute)
		{
			const int PreviousClose = a.HavePreviousClose ? a.PreviousClose : a.MinuteClose;
			int TrueRange = a.MinuteHigh - a.MinuteLow;
			if (abs(a.MinuteHigh - PreviousClose) > TrueRange)
				TrueRange = abs(a.MinuteHigh - PreviousClose);
			if (abs(a.MinuteLow - PreviousClose) > TrueRange)
				TrueRange = abs(a.MinuteLow - PreviousClose);

			if (a.TrueRangeCount == Length)
				a.TrueRangeSum -= a.TrueRanges[a.TrueRangeNext];
			else
				++a.TrueRangeCount;
			a.TrueRanges[a.TrueRangeNext] = TrueRange;
			a.TrueRangeSum += TrueRange;
			a.TrueRangeNext = (a.TrueRangeNext + 1) % Length;

			a.PreviousClose = a.MinuteClose;
			a.HavePreviousClose = true;
		}

		a.HaveMinute = true;
		a.MinuteKey = MinuteKey;
		a.MinuteHigh = High;
		a.MinuteLow = Low;
	}
	else
	{
		if (High > a.MinuteHigh)
			a.MinuteHigh = High;
		if (Low < a.MinuteLow)
			a.MinuteLow = Low;
	}

	a.MinuteClose = Close;
}

// The rotation size for a bar, from the minutes completed before its first
// trade: the larger of Rotation Size and ATR Multiple x the ATR. The ATR
// divides by ATR Length even before that many minutes exist.
double VbP_AtrRotation(SCStudyInterfaceRef sc, const s_VbPAtrState& a, int Length)
{
	const double MinimumSize = sc.Input[VBP_IN_ROTATION_SIZE].GetDouble();
	const double Atr = static_cast<double>(a.TrueRangeSum) / Length * sc.TickSize;
	const double Scaled = sc.Input[VBP_IN_ATR_MULTIPLE].GetDouble() * Atr;
	return Scaled > MinimumSize ? Scaled : MinimumSize;
}

// Reads the chart's new trades into the 1-minute ATR and sets the rotation
// size of each bar as its first trade comes in. Each trade is read once.
void VbP_UpdateAtr(SCStudyInterfaceRef sc, s_VbPAtrState& a)
{
	int Length = sc.Input[VBP_IN_ATR_LENGTH].GetInt();
	if (Length < 1)
		Length = 1;
	if (Length > VBP_MAX_ATR_LENGTH)
		Length = VBP_MAX_ATR_LENGTH;

	const int LastIndex = sc.ArraySize - 1;
	const double TickSize = sc.TickSize;
	if (TickSize <= 0)
		return;

	a.BarRotation.resize(sc.ArraySize, 0.0);

	for (int BarIndex = a.NextBar; BarIndex <= LastIndex; ++BarIndex)
	{
		if (BarIndex != a.NextBar)
		{
			a.NextBar = BarIndex;
			a.NextSub = 0;
			a.BarStarted = false;
		}

		s_IntradayRecord Record;
		int Sub = a.NextSub;
		for (;; ++Sub)
		{
			const IntradayFileLockActionEnum LockAction = (Sub == a.NextSub) ? IFLA_LOCK_READ_HOLD : IFLA_NO_CHANGE;
			if (!sc.ReadIntradayFileRecordForBarIndexAndSubIndex(BarIndex, Sub, Record, LockAction))
				break;
			if (Record.TotalVolume == 0)
				continue;  // bid / ask only

			int Close = VbP_ToTick(Record.GetClose(), TickSize);
			int High = VbP_ToTick(Record.GetHigh(), TickSize);
			int Low = VbP_ToTick(Record.GetLow(), TickSize);
			if (High < Low || Close > High || Close < Low)
				High = Low = Close;

			VbP_AtrAddTrade(a, Length, Record.DateTime.AsMicrosecondsSinceBaseDate(), High, Low, Close);
			if (!a.BarStarted)
			{
				a.BarRotation[BarIndex] = VbP_AtrRotation(sc, a, Length);
				a.BarStarted = true;
			}
		}
		sc.ReadIntradayFileRecordForBarIndexAndSubIndex(-1, -1, Record, IFLA_RELEASE_AFTER_READ);
		a.NextSub = Sub;

		// A closed bar with no readable trades is read whole.
		if (!a.BarStarted && BarIndex < LastIndex)
		{
			if (!a.Warned)
			{
				sc.AddMessageToLog("Anchored VbP: some bars have no trade records to read for the ATR rotation, so those bars are read whole. Store tick data (Intraday Data Storage Time Unit = 1 Tick) for an exact ATR.", 0);
				a.Warned = true;
			}

			VbP_AtrAddTrade(a, Length, sc.BaseDateTimeIn[BarIndex].AsMicrosecondsSinceBaseDate(),
				VbP_ToTick(sc.High[BarIndex], TickSize), VbP_ToTick(sc.Low[BarIndex], TickSize), VbP_ToTick(sc.Close[BarIndex], TickSize));
			a.BarRotation[BarIndex] = VbP_AtrRotation(sc, a, Length);
			a.BarStarted = true;
		}
	}
}

// Returns the anchor bar index, or -1 if there is no profile yet. Manual
// Line's anchor comes from its line instead (VbP_UpdateAnchorLine).
int VbP_GetAnchorIndex(SCStudyInterfaceRef sc, const s_VbPAnchorState& State)
{
	switch (sc.Input[VBP_IN_CALCULATION_METHOD].GetIndex())
	{
	case VBP_METHOD_ROTATION:
	{
		const int SwingsBack = sc.Input[VBP_IN_SWING_MODE].GetInt();

		if (State.NumPivots == 0)
			return -1;

		if (SwingsBack > State.NumPivots)
			return State.Pivots[0];

		return State.Pivots[State.NumPivots - SwingsBack];
	}

	case VBP_METHOD_TIME_BASED:
		return State.PeriodStartIndex;

	case VBP_METHOD_ROLLING_LOOKBACK:
	{
		const int NumDays = sc.Input[VBP_IN_LOOKBACK_DAYS].GetInt();

		if (State.NumDayStarts == 0)
			return -1;

		if (NumDays >= State.NumDayStarts)
			return State.DayStarts[0];

		return State.DayStarts[State.NumDayStarts - NumDays];
	}
	}

	return -1;
}

/*==========================================================================*/
// Adds a bar's volume at price to a profile.
void VbP_AddBarToProfile(SCStudyInterfaceRef sc, int BarIndex, s_VbPProfile& Profile)
{
	if (sc.TickSize <= 0)
		return;

	if (sc.VolumeAtPriceForBars != nullptr
		&& static_cast<int>(sc.VolumeAtPriceForBars->GetNumberOfBars()) > BarIndex)
	{
		const int NumElements = sc.VolumeAtPriceForBars->GetSizeAtBarIndex(BarIndex);

		if (NumElements > 0)
		{
			const s_VolumeAtPriceV2* p_VolumeAtPrice = nullptr;

			for (int ElementIndex = 0; ElementIndex < NumElements; ++ElementIndex)
			{
				if (!sc.VolumeAtPriceForBars->GetVAPElementAtIndex(BarIndex, ElementIndex, &p_VolumeAtPrice))
					continue;

				s_VbPLevel& Level = Profile.At(p_VolumeAtPrice->PriceInTicks);
				Level.Volume += p_VolumeAtPrice->Volume;
				Level.BidVolume += p_VolumeAtPrice->BidVolume;
				Level.AskVolume += p_VolumeAtPrice->AskVolume;
			}

			return;
		}
	}

	// No volume at price data: spread the bar's volume evenly over its range,
	// using the bar's bid and ask volume for the delta.
	const double Volume = sc.Volume[BarIndex];
	if (Volume <= 0)
		return;

	const int LowTick = static_cast<int>(sc.Low[BarIndex] / sc.TickSize + 0.5);
	const int HighTick = static_cast<int>(sc.High[BarIndex] / sc.TickSize + 0.5);
	const int NumTicks = HighTick - LowTick + 1;

	if (NumTicks <= 0)
		return;

	for (int Tick = LowTick; Tick <= HighTick; ++Tick)
	{
		s_VbPLevel& Level = Profile.At(Tick);
		Level.Volume += Volume / NumTicks;
		Level.BidVolume += sc.BidVolume[BarIndex] / NumTicks;
		Level.AskVolume += sc.AskVolume[BarIndex] / NumTicks;
	}
}

/*==========================================================================*/
// Groups a profile into rows of TicksPerRow ticks and marks the POC and
// value area rows. Returns false if the profile is empty.
bool VbP_BuildRows(SCStudyInterfaceRef sc, const s_VbPProfile& Profile, int TicksPerRow, double ValueAreaPercent, std::vector<s_VbPRow>& r_Rows, double& r_POC, double& r_VAH, double& r_VAL)
{
	r_Rows.clear();

	// The traded range, skipping the empty ticks at either end.
	const int NumLevels = static_cast<int>(Profile.Levels.size());
	int FirstLevel = 0;
	int LastLevel = NumLevels - 1;

	while (FirstLevel <= LastLevel && Profile.Levels[FirstLevel].Volume <= 0)
		++FirstLevel;
	while (LastLevel >= FirstLevel && Profile.Levels[LastLevel].Volume <= 0)
		--LastLevel;

	if (FirstLevel > LastLevel)
		return false;

	// Rows are centred on multiples of TicksPerRow rather than starting at
	// them, which lines the rows up with how other delta profiles group price.
	const int RowShift = TicksPerRow / 2;

	// Floor division, so negative prices group correctly.
	auto RowOfTick = [TicksPerRow, RowShift](int Tick)
	{
		return static_cast<int>(VbP_FloorDiv(Tick + RowShift, TicksPerRow));
	};

	const int FirstRow = RowOfTick(Profile.LowTick + FirstLevel);
	const int LastRow = RowOfTick(Profile.LowTick + LastLevel);
	const int NumRows = LastRow - FirstRow + 1;

	r_Rows.resize(NumRows);
	double TotalVolume = 0;

	for (int RowIndex = 0; RowIndex < NumRows; ++RowIndex)
		r_Rows[RowIndex].LowTick = (FirstRow + RowIndex) * TicksPerRow - RowShift;

	for (int LevelIndex = FirstLevel; LevelIndex <= LastLevel; ++LevelIndex)
	{
		const s_VbPLevel& Level = Profile.Levels[LevelIndex];
		s_VbPRow& Row = r_Rows[RowOfTick(Profile.LowTick + LevelIndex) - FirstRow];
		Row.Volume += Level.Volume;
		Row.Delta += Level.AskVolume - Level.BidVolume;
		TotalVolume += Level.Volume;
	}

	if (TotalVolume <= 0)
	{
		r_Rows.clear();
		return false;
	}

	// The POC is the row with the most volume. Ties go to the row closest to
	// the middle of the range.
	const double MiddleIndex = (NumRows - 1) / 2.0;
	int POCIndex = 0;

	for (int Index = 1; Index < NumRows; ++Index)
	{
		if (r_Rows[Index].Volume > r_Rows[POCIndex].Volume
			|| (r_Rows[Index].Volume == r_Rows[POCIndex].Volume && fabs(Index - MiddleIndex) < fabs(POCIndex - MiddleIndex)))
		{
			POCIndex = Index;
		}
	}

	// Grow the value area from the POC, one row at a time, toward the side
	// with more volume.
	const double TargetVolume = TotalVolume * ValueAreaPercent / 100.0;
	double AreaVolume = r_Rows[POCIndex].Volume;
	int AreaLow = POCIndex;
	int AreaHigh = POCIndex;

	while (AreaVolume < TargetVolume && (AreaLow > 0 || AreaHigh < NumRows - 1))
	{
		const double VolumeAbove = (AreaHigh < NumRows - 1) ? r_Rows[AreaHigh + 1].Volume : -1.0;
		const double VolumeBelow = (AreaLow > 0) ? r_Rows[AreaLow - 1].Volume : -1.0;

		if (VolumeAbove >= VolumeBelow)
		{
			++AreaHigh;
			AreaVolume += VolumeAbove;
		}
		else
		{
			--AreaLow;
			AreaVolume += VolumeBelow;
		}
	}

	r_Rows[POCIndex].IsPOC = true;
	for (int Index = AreaLow; Index <= AreaHigh; ++Index)
		r_Rows[Index].InValueArea = true;

	// POC at the middle of its row, VAH and VAL at the outer ticks of the
	// value area.
	r_POC = (r_Rows[POCIndex].LowTick + (TicksPerRow - 1) / 2.0) * sc.TickSize;
	r_VAH = (r_Rows[AreaHigh].LowTick + TicksPerRow - 1) * sc.TickSize;
	r_VAL = r_Rows[AreaLow].LowTick * sc.TickSize;

	return true;
}

/*==========================================================================*/
// The Trade DOM column chosen in Trade DOM: Draw in Column, as its left and
// right pixel. False when the input is Off, the chart isn't a Trade DOM, or
// the column isn't on the DOM.
bool VbP_GetDOMColumn(SCStudyInterfaceRef sc, int& r_Left, int& r_Right)
{
	const int DOMColumn = sc.Input[VBP_IN_DOM_COLUMN].GetIndex();

	if (DOMColumn <= 0 || DOMColumn > 5 || !sc.IsTradingDOMMode())
		return false;

	r_Left = sc.GetDOMColumnLeftCoordinate(VBP_DOM_COLUMNS[DOMColumn - 1]);
	r_Right = sc.GetDOMColumnRightCoordinate(VBP_DOM_COLUMNS[DOMColumn - 1]);
	return r_Right - r_Left > 2;
}

// The chart's own text font (Arial is the ACSIL default), so the profile's
// text matches the rest of the chart at the same point size.
n_ACSIL::s_GraphicsFont VbP_ChartFont(SCStudyInterfaceRef sc, int Height, int Weight, bool Italic)
{
	n_ACSIL::s_GraphicsFont Font;
	const SCString ChartFontFace = sc.GetChartTextFontFaceName();
	if (!ChartFontFace.IsEmpty())
		Font.m_FaceName = ChartFontFace;
	Font.m_Height = Height;
	Font.m_Weight = Weight;
	Font.m_IsItalic = Italic;
	return Font;
}

n_ACSIL::s_GraphicsColor VbP_Color(COLORREF Color)
{
	n_ACSIL::s_GraphicsColor GraphicsColor;
	GraphicsColor.SetColorValue(Color);
	return GraphicsColor;
}

// Writes a profile's label centred over it, above its top edge, below its
// bottom edge, or both, as the Label Position input says.
void VbP_DrawProfileLabel(SCStudyInterfaceRef sc, const char* Label, int Left, int Right, int TopY, int BottomY)
{
	if (Label == nullptr || Label[0] == '\0')
		return;

	// Small, italic and muted, so it names the profile without competing
	// with the numbers in it.
	sc.Graphics.SetTextFont(VbP_ChartFont(sc, sc.Input[VBP_IN_FONT_SIZE].GetInt(), FW_NORMAL, true));
	sc.Graphics.SetBackgroundMode(TRANSPARENT);
	sc.Graphics.SetTextColor(VbP_Color(sc.Subgraph[VBP_SG_LABEL_COLOR].PrimaryColor & 0xFFFFFF));
	sc.Graphics.SetTextAlign(TA_CENTER | TA_TOP | TA_NOUPDATECP);

	const SCString Text = Label;
	const int X = (Left + Right) / 2;
	const int Position = sc.Input[VBP_IN_LABEL_POSITION].GetIndex();

	if (Position != VBP_LABEL_BOTTOM)
		sc.Graphics.DrawTextAt(Text, X, TopY - VBP_LABEL_GAP - sc.Graphics.GetTextHeight());
	if (Position != VBP_LABEL_TOP)
		sc.Graphics.DrawTextAt(Text, X, BottomY + VBP_LABEL_GAP);

	sc.Graphics.ResetTextFont();
	sc.Graphics.ResetTextColor();
	sc.Graphics.ResetBackgroundMode();
	sc.Graphics.ResetTextAlign();
}

// Draws one profile from its rows, ExtraOffset pixels further left than the
// position inputs put it, with Label above or below it. SplitVolumeRows,
// when not empty, are Split mode's volume rows of their own size. Returns
// the width drawn, 0 if nothing.
int VbP_DrawRowSets(SCStudyInterfaceRef sc, s_VbPState* p_State, const std::vector<s_VbPRow>& Rows, int TicksPerRow, const std::vector<s_VbPRow>& SplitVolumeRows, int SplitVolumeTicks, int ExtraOffset, bool AllowDOMColumn, const char* Label)
{
	if (Rows.empty())
		return 0;

	const int DisplayMode = sc.Input[VBP_IN_DISPLAY_MODE].GetIndex();
	const bool SplitMode = DisplayMode == VBP_DISPLAY_SPLIT;
	const bool ShowsVolumeBars = DisplayMode != VBP_DISPLAY_DELTA;
	const bool ShowsDeltaBars = DisplayMode != VBP_DISPLAY_VOLUME;

	// Split mode can group volume into rows of a different size. Delta always
	// uses the main rows.
	const bool SeparateVolumeRows = SplitMode && !SplitVolumeRows.empty();
	const std::vector<s_VbPRow>& DeltaRows = Rows;
	const int DeltaTicks = TicksPerRow;
	const std::vector<s_VbPRow>& VolumeRowSet = SeparateVolumeRows ? SplitVolumeRows : Rows;
	const int VolumeTicks = SeparateVolumeRows ? SplitVolumeTicks : TicksPerRow;
	const int ProfileWidth = sc.Input[VBP_IN_PROFILE_WIDTH].GetInt();
	const int PositionOffset = sc.Input[VBP_IN_POSITION_OFFSET].GetInt();
	const bool ShowNumbers = sc.Input[VBP_IN_SHOW_NUMBERS].GetYesNo() != 0;
	const double Threshold = sc.Input[VBP_IN_THRESHOLD].GetDouble();
	const int FontSize = sc.Input[VBP_IN_FONT_SIZE].GetInt();
	const int TextAlignment = sc.Input[VBP_IN_TEXT_ALIGNMENT].GetIndex();
	const bool Bold = sc.Input[VBP_IN_BOLD].GetYesNo() != 0;
	const bool Outline = sc.Input[VBP_IN_OUTLINE].GetYesNo() != 0;
	const bool BoxedDeltaBars = sc.Input[VBP_IN_BOXED_DELTA].GetYesNo() != 0;
	const int VerticalAdjust = sc.Input[VBP_IN_VERTICAL_ADJUST].GetInt();
	const int OpacityPercent = sc.Input[VBP_IN_OPACITY].GetInt();
	const bool ColorByPercentOfPOC = sc.Input[VBP_IN_COLOR_BY_PERCENT_OF_POC].GetYesNo() != 0;
	const COLORREF LowVolumeColor = sc.Input[VBP_IN_LOW_VOLUME_COLOR].GetColor();
	const COLORREF HighVolumeColor = sc.Input[VBP_IN_HIGH_VOLUME_COLOR].GetColor();

	// Sierra draws with plain Windows GDI, which has no alpha. Below 100% the
	// bars are dimmed to that percentage and merged (bitwise OR) with what is
	// already drawn, so candles show through. This looks right on dark
	// backgrounds; on a light background the bars fade toward white.
	const bool Translucent = OpacityPercent < 100;
	const double OpacityFactor = (OpacityPercent < 1 ? 1 : OpacityPercent) / 100.0;

	// The chart region to draw in. If the study region isn't filled in, fall
	// back to chart region 1.
	int RegionLeft = sc.StudyRegionLeftCoordinate;
	int RegionRight = sc.StudyRegionRightCoordinate;
	int RegionTop = sc.StudyRegionTopCoordinate;
	int RegionBottom = sc.StudyRegionBottomCoordinate;

	if (RegionRight <= RegionLeft)
	{
		RegionLeft = sc.ChartRegion1LeftCoordinate;
		RegionRight = sc.ChartRegion1RightCoordinate;
	}
	if (RegionBottom <= RegionTop)
	{
		RegionTop = sc.ChartRegion1TopCoordinate;
		RegionBottom = sc.ChartRegion1BottomCoordinate;
	}

	int Right = RegionRight - PositionOffset - ExtraOffset;
	int Width = ProfileWidth;

	// Split mode: each side can have its own width; 0 is half the Profile
	// Width.
	int DeltaWidth = Width;
	int VolumeWidth = Width;

	// Split mode: empty pixels between the centre line and the volume bars,
	// so the delta side and its numbers stay where they are.
	int Gap = 0;

	if (SplitMode)
	{
		const int DeltaSideInput = sc.Input[VBP_IN_DELTA_SIDE_WIDTH].GetInt();
		const int VolumeSideInput = sc.Input[VBP_IN_VOLUME_SIDE_WIDTH].GetInt();
		DeltaWidth = DeltaSideInput > 0 ? DeltaSideInput : ProfileWidth / 2;
		VolumeWidth = VolumeSideInput > 0 ? VolumeSideInput : ProfileWidth - ProfileWidth / 2;
		Gap = sc.Input[VBP_IN_SPLIT_GAP].GetInt();
		if (Gap < 0)
			Gap = 0;
		Width = DeltaWidth + Gap + VolumeWidth;
	}

	// On a Trade DOM, fill the chosen General Purpose column instead. If the
	// column isn't on the DOM, draw at the chart's right edge as usual.
	int ColumnLeft = 0, ColumnRight = 0;
	if (AllowDOMColumn && VbP_GetDOMColumn(sc, ColumnLeft, ColumnRight))
	{
		Right = ColumnRight - 1;
		const int ColumnWidth = ColumnRight - ColumnLeft - 2;

		// The two sides keep their proportions in the column, and the gap
		// keeps its pixels.
		if (SplitMode && Width > Gap)
		{
			if (Gap > ColumnWidth / 2)
				Gap = ColumnWidth / 2;

			const int SidesWidth = ColumnWidth - Gap;
			DeltaWidth = DeltaWidth * SidesWidth / (DeltaWidth + VolumeWidth);
			VolumeWidth = SidesWidth - DeltaWidth;
		}
		else
			DeltaWidth = VolumeWidth = ColumnWidth;

		Width = ColumnWidth;
	}

	const int Left = Right - Width;

	// The Y pixel of a row's lower edge. A row's upper edge is the next row's
	// lower edge, so each row needs only one conversion.
	auto RowEdgeY = [&](int LowTick)
	{
		return sc.RegionValueToYPixelCoordinate(static_cast<float>((LowTick - 0.5) * sc.TickSize), sc.GraphRegion) + VerticalAdjust;
	};

	// The longest row on screen sets the scale, so the bars stay readable
	// when the longest one in the profile is scrolled out of view. Volume and
	// delta are scaled separately, since Split mode draws both. The POC row's
	// volume sets the % of POC color bands.
	const double VisibleHigh = sc.YPixelCoordinateToGraphValue(RegionTop - VerticalAdjust);
	const double VisibleLow = sc.YPixelCoordinateToGraphValue(RegionBottom - VerticalAdjust);
	const bool HasVisibleRange = VisibleHigh > VisibleLow;

	auto IsVisible = [&](const s_VbPRow& Row, int RowTicks)
	{
		return HasVisibleRange
			&& (Row.LowTick + RowTicks - 0.5) * sc.TickSize >= VisibleLow
			&& (Row.LowTick - 0.5) * sc.TickSize <= VisibleHigh;
	};

	double MaxVolume = 0, MaxVolumeAll = 0;
	double MaxDelta = 0, MaxDeltaAll = 0;
	for (const s_VbPRow& Row : VolumeRowSet)
	{
		if (Row.Volume > MaxVolumeAll)
			MaxVolumeAll = Row.Volume;
		if (Row.Volume > MaxVolume && IsVisible(Row, VolumeTicks))
			MaxVolume = Row.Volume;
	}
	const double POCVolume = MaxVolumeAll;

	for (const s_VbPRow& Row : DeltaRows)
	{
		const double AbsDelta = fabs(Row.Delta);

		if (AbsDelta > MaxDeltaAll)
			MaxDeltaAll = AbsDelta;
		if (AbsDelta > MaxDelta && IsVisible(Row, DeltaTicks))
			MaxDelta = AbsDelta;
	}

	if (MaxVolume <= 0)
		MaxVolume = MaxVolumeAll;
	if (MaxDelta <= 0)
		MaxDelta = MaxDeltaAll;

	if (Width <= 0 || Right <= RegionLeft || (ShowsVolumeBars ? MaxVolume : MaxDelta) <= 0)
		return 0;

	// In Split mode delta grows left from a centre line and volume grows
	// right from it. Otherwise the one kind of bar grows left from the right
	// edge.
	const int Axis = SplitMode ? Left + DeltaWidth : Right;
	const int VolumeStart = Axis + Gap;  // where Split mode's volume bars start

	// Outlines are hollow rectangles drawn over the filled rows.
	if (Outline)
	{
		n_ACSIL::s_GraphicsBrush HollowBrush;
		HollowBrush.m_BrushType = n_ACSIL::s_GraphicsBrush::BRUSH_TYPE_STOCK;
		HollowBrush.m_BrushStockType = NULL_BRUSH;
		sc.Graphics.SetBrush(HollowBrush);
	}

	// Text is anchored at a point on the row's middle, so each row's number
	// stays on its own row. In Split mode only delta rows get numbers, which
	// sit right-aligned against the centre line.
	int TextHeight = 0;
	int TextX = Right - 2;
	unsigned int TextAlign = TA_RIGHT | TA_TOP | TA_NOUPDATECP;

	if (SplitMode)
		TextX = Axis - 2;
	else if (TextAlignment == VBP_TEXT_LEFT)
	{
		TextX = Left + 2;
		TextAlign = TA_LEFT | TA_TOP | TA_NOUPDATECP;
	}
	else if (TextAlignment == VBP_TEXT_CENTER)
	{
		TextX = (Left + Right) / 2;
		TextAlign = TA_CENTER | TA_TOP | TA_NOUPDATECP;
	}

	if (ShowNumbers)
	{
		sc.Graphics.SetTextFont(VbP_ChartFont(sc, FontSize, Bold ? FW_BOLD : FW_NORMAL, false));
		sc.Graphics.SetBackgroundMode(TRANSPARENT);
		sc.Graphics.SetTextAlign(TextAlign);
		TextHeight = sc.Graphics.GetTextHeight();
	}

	// Translucent rows are drawn as lines in merge mode, and outlines (drawn
	// normally) switch the mode off around them. A pen is only created when
	// the color changes.
	COLORREF CurrentPenColor = 0;
	bool HasPen = false;

	auto UsePen = [&](COLORREF PenColor)
	{
		if (HasPen && PenColor == CurrentPenColor)
			return;

		n_ACSIL::s_GraphicsPen Pen;
		Pen.m_PenStyle = n_ACSIL::s_GraphicsPen::e_PenStyle::PEN_STYLE_SOLID;
		Pen.m_PenColor = VbP_Color(PenColor);
		Pen.m_Width = 1;
		sc.Graphics.SetPen(Pen);

		CurrentPenColor = PenColor;
		HasPen = true;
	};

	const COLORREF OutlineColor = sc.Subgraph[VBP_SG_OUTLINE_COLOR].PrimaryColor & 0xFFFFFF;
	const COLORREF TextColor = sc.Subgraph[VBP_SG_TEXT_COLOR].PrimaryColor & 0xFFFFFF;

	// One bar from BarLeft up to, not including, BarRight.
	auto DrawBar = [&](int BarLeft, int BarRight, int Top, int Bottom, COLORREF Color, bool Boxed)
	{
		if (Translucent)
		{
			// One horizontal line per pixel row, merged with what is below.
			UsePen(RGB(
				static_cast<int>(GetRValue(Color) * OpacityFactor + 0.5),
				static_cast<int>(GetGValue(Color) * OpacityFactor + 0.5),
				static_cast<int>(GetBValue(Color) * OpacityFactor + 0.5)));

			for (int Y = Top; Y < Bottom; ++Y)
			{
				sc.Graphics.MoveTo(BarLeft, Y);
				sc.Graphics.LineTo(BarRight, Y);
			}
		}
		else
		{
			n_ACSIL::s_GraphicsRectangle BarRectangle;
			BarRectangle.Left = BarLeft;
			BarRectangle.Right = BarRight;
			BarRectangle.Top = Top;
			BarRectangle.Bottom = Bottom;
			sc.Graphics.FillRectangleWithColor(BarRectangle, VbP_Color(Color));
		}

		if (Boxed)
		{
			if (Translucent)
				sc.Graphics.ResetMixMode();

			// A lighter shade of the bar's color.
			UsePen(RGB(
				(GetRValue(Color) * 60 + 255 * 40) / 100,
				(GetGValue(Color) * 60 + 255 * 40) / 100,
				(GetBValue(Color) * 60 + 255 * 40) / 100));

			sc.Graphics.MoveTo(BarLeft, Top);
			sc.Graphics.LineTo(BarRight - 1, Top);
			sc.Graphics.LineTo(BarRight - 1, Bottom - 1);
			sc.Graphics.LineTo(BarLeft, Bottom - 1);
			sc.Graphics.LineTo(BarLeft, Top);

			if (Translucent)
				sc.Graphics.SetMixMode(R2_MERGEPEN);
		}
		else if (Outline && Bottom - Top >= 3)
		{
			if (Translucent)
				sc.Graphics.ResetMixMode();

			UsePen(OutlineColor);
			sc.Graphics.DrawRectangle(BarLeft, Top, BarRight, Bottom);

			if (Translucent)
				sc.Graphics.SetMixMode(R2_MERGEPEN);
		}
	};

	// The Text Color tinted toward a bar's color.
	auto TintedTextColor = [&](COLORREF BarColor)
	{
		return RGB(
			(GetRValue(TextColor) * 65 + GetRValue(BarColor) * 35) / 100,
			(GetGValue(TextColor) * 65 + GetGValue(BarColor) * 35) / 100,
			(GetBValue(TextColor) * 65 + GetBValue(BarColor) * 35) / 100);
	};

	if (Translucent)
		sc.Graphics.SetMixMode(R2_MERGEPEN);

	p_State->Numbers.clear();

	// Rows run from the lowest price up, so up the screen. Rows below the
	// region are skipped and the loop stops at the first row above it.
	const bool WantNumbers = ShowNumbers && TextHeight > 0;

	auto DrawRows = [&](const std::vector<s_VbPRow>& RowSet, int RowTicks, bool DrawVolume, bool DrawDelta)
	{
		if (RowSet.empty())
			return;

		int NextRowBottom = RowEdgeY(RowSet.front().LowTick);

		for (const s_VbPRow& Row : RowSet)
		{
			const int RowBottom = NextRowBottom;
			const int RowTop = RowEdgeY(Row.LowTick + RowTicks);
			NextRowBottom = RowTop;

			if (RowBottom < RegionTop)
				break;

			if (RowTop > RegionBottom)
				continue;

			int Top = RowTop;
			int Bottom = RowBottom;

			// Rows fill from Top up to, not including, Bottom. A row shorter than a
			// pixel still gets one, and rows of 4 pixels or more get a 1 pixel gap.
			if (Bottom - Top >= 4)
				Bottom -= 1;
			if (Bottom <= Top)
				Bottom = Top + 1;

			// Centred on its own row. On rows shorter than the text, numbers
			// overlap their neighbours rather than drifting off their bars.
			const int NumberTop = (RowTop + RowBottom - TextHeight) / 2;

			if (DrawVolume && Row.Volume > 0)
			{
				int Length = static_cast<int>(VolumeWidth * Row.Volume / MaxVolume + 0.5);
				if (Length > VolumeWidth)
					Length = VolumeWidth;

				COLORREF Color;
				if (ColorByPercentOfPOC)
				{
					// A fade from the low color to the high color by the
					// row's volume as a fraction of the POC volume.
					double Fraction = (POCVolume > 0) ? Row.Volume / POCVolume : 0;
					if (Fraction > 1)
						Fraction = 1;
					if (Fraction < 0)
						Fraction = 0;

					Color = RGB(
						static_cast<int>(GetRValue(LowVolumeColor) + (GetRValue(HighVolumeColor) - GetRValue(LowVolumeColor)) * Fraction + 0.5),
						static_cast<int>(GetGValue(LowVolumeColor) + (GetGValue(HighVolumeColor) - GetGValue(LowVolumeColor)) * Fraction + 0.5),
						static_cast<int>(GetBValue(LowVolumeColor) + (GetBValue(HighVolumeColor) - GetBValue(LowVolumeColor)) * Fraction + 0.5));
				}
				else if (Row.IsPOC)
					Color = sc.Subgraph[VBP_SG_POC_COLOR].PrimaryColor;
				else if (Row.InValueArea)
					Color = sc.Subgraph[VBP_SG_VALUE_AREA_COLOR].PrimaryColor;
				else
					Color = sc.Subgraph[VBP_SG_VOLUME_COLOR].PrimaryColor;

				Color &= 0xFFFFFF;

				if (Length > 0)
				{
					if (SplitMode)
						DrawBar(VolumeStart, VolumeStart + Length, Top, Bottom, Color, false);
					else
						DrawBar(Right - Length, Right, Top, Bottom, Color, false);
				}

				// In Split mode only the delta side gets numbers.
				if (WantNumbers && !SplitMode)
					p_State->Numbers.push_back({NumberTop, Row.Volume, TintedTextColor(Color)});
			}

			if (DrawDelta && Row.Delta != 0)
			{
				const double AbsDelta = fabs(Row.Delta);
				int Length = static_cast<int>(DeltaWidth * AbsDelta / MaxDelta + 0.5);
				if (Length > DeltaWidth)
					Length = DeltaWidth;

				// Delta rows under the threshold are grey and get no number.
				const bool BelowThreshold = Threshold > 0 && AbsDelta < Threshold;

				const int DeltaColorSubgraph = Row.Delta > 0 ? VBP_SG_POSITIVE_DELTA_COLOR : VBP_SG_NEGATIVE_DELTA_COLOR;

				COLORREF Color;
				if (BelowThreshold)
					Color = sc.Subgraph[VBP_SG_THRESHOLD_COLOR].PrimaryColor;
				else
					Color = sc.Subgraph[DeltaColorSubgraph].PrimaryColor;

				Color &= 0xFFFFFF;

				// Boxed delta bars: the normal fill inside a 1 pixel outline in a
				// lighter shade of the bar's color.
				const bool Boxed = BoxedDeltaBars && !BelowThreshold && Bottom - Top >= 3 && Length >= 3;

				if (Length > 0)
					DrawBar(Axis - Length, Axis, Top, Bottom, Color, Boxed);

				if (WantNumbers && !BelowThreshold)
				{
					// The second color of the delta color subgraph, or the tinted
					// Text Color if that was left at black.
					COLORREF NumberColor = sc.Subgraph[DeltaColorSubgraph].SecondaryColor & 0xFFFFFF;
					if (NumberColor == 0)
						NumberColor = TintedTextColor(Color);

					p_State->Numbers.push_back({NumberTop, Row.Delta, NumberColor});
				}
			}
		}
	};

	// With separate volume rows (Split mode), each side is drawn from its
	// own rows; otherwise one pass draws both from the same rows.
	if (SeparateVolumeRows)
	{
		DrawRows(DeltaRows, DeltaTicks, false, true);
		DrawRows(VolumeRowSet, VolumeTicks, true, false);
	}
	else
		DrawRows(Rows, TicksPerRow, ShowsVolumeBars, ShowsDeltaBars);

	COLORREF CurrentTextColor = 0;
	bool HasTextColor = false;

	for (const auto& Number : p_State->Numbers)
	{
		if (Number.Top + TextHeight < RegionTop || Number.Top > RegionBottom)
			continue;

		if (!HasTextColor || Number.Color != CurrentTextColor)
		{
			sc.Graphics.SetTextColor(VbP_Color(Number.Color));
			CurrentTextColor = Number.Color;
			HasTextColor = true;
		}

		SCString Text;
		Text.Format("%.0f", Number.Value);
		sc.Graphics.DrawTextAt(Text, TextX, Number.Top);
	}

	if (Translucent)
		sc.Graphics.ResetMixMode();
	if (Outline)
		sc.Graphics.ResetBrush();
	if (HasPen)
		sc.Graphics.ResetPen();
	if (ShowNumbers)
	{
		sc.Graphics.ResetTextFont();
		sc.Graphics.ResetTextColor();
		sc.Graphics.ResetBackgroundMode();
		sc.Graphics.ResetTextAlign();
	}

	// The profile's top and bottom edges, over every row drawn.
	int LowTick = Rows.front().LowTick;
	int HighTick = Rows.back().LowTick + TicksPerRow;
	if (SeparateVolumeRows)
	{
		if (VolumeRowSet.front().LowTick < LowTick)
			LowTick = VolumeRowSet.front().LowTick;
		if (VolumeRowSet.back().LowTick + VolumeTicks > HighTick)
			HighTick = VolumeRowSet.back().LowTick + VolumeTicks;
	}

	VbP_DrawProfileLabel(sc, Label, Left, Right, RowEdgeY(HighTick), RowEdgeY(LowTick));

	return Width;
}

// Sierra's drawing callback: the current profile, with the previous leg's
// profile just to its right when that option is on. With Previous Leg Only,
// the previous leg takes the current profile's place.
void VbP_DrawProfile(HWND WindowHandle, HDC DeviceContext, SCStudyInterfaceRef sc)
{
	s_VbPState* p_State = static_cast<s_VbPState*>(sc.GetPersistentPointer(VBP_PERSISTENT_POINTER_STATE));

	if (p_State == nullptr || sc.TickSize <= 0)
		return;

	const char* CurrentLabel = sc.Input[VBP_IN_CURRENT_LEG_LABEL].GetString();
	const char* PreviousLabel = sc.Input[VBP_IN_PREVIOUS_LEG_LABEL].GetString();

	if (p_State->PrevLegOnly)
	{
		VbP_DrawRowSets(sc, p_State, p_State->PrevRows, p_State->TicksPerRow,
			p_State->PrevVolumeRows, p_State->VolumeTicksPerRow, 0, true, PreviousLabel);
		return;
	}

	// A Trade DOM column holds one profile, the current one.
	int ColumnLeft = 0, ColumnRight = 0;
	const bool InDOMColumn = VbP_GetDOMColumn(sc, ColumnLeft, ColumnRight);

	// The previous leg takes the usual spot and the current leg sits just to
	// its left.
	int PreviousWidth = 0;
	if (!InDOMColumn && !p_State->PrevRows.empty())
	{
		PreviousWidth = VbP_DrawRowSets(sc, p_State, p_State->PrevRows, p_State->TicksPerRow,
			p_State->PrevVolumeRows, p_State->VolumeTicksPerRow, 0, false, PreviousLabel);
	}

	VbP_DrawRowSets(sc, p_State, p_State->Rows, p_State->TicksPerRow, p_State->VolumeRows, p_State->VolumeTicksPerRow,
		PreviousWidth > 0 ? PreviousWidth + VBP_PREVIOUS_LEG_GAP : 0, true, CurrentLabel);
}

/*==========================================================================*/
// The draggable anchor line for the Manual Line method. Its date-time is kept
// in an input, so it is saved with the Chartbook; the line itself is redrawn
// from that input when the chart loads.
void VbP_DeleteAnchorLine(SCStudyInterfaceRef sc)
{
	int& r_LineNumber = sc.GetPersistentInt(VBP_PERSISTENT_INT_ANCHOR_LINE);

	if (r_LineNumber != 0 && sc.UserDrawnChartDrawingExists(sc.ChartNumber, r_LineNumber) > 0)
		sc.DeleteUserDrawnACSDrawing(sc.ChartNumber, r_LineNumber);

	r_LineNumber = 0;
	sc.GetPersistentDouble(VBP_PERSISTENT_DOUBLE_ANCHOR_LINE_TIME) = 0.0;
}

// Draws or reads the anchor line and returns the anchor bar index.
int VbP_UpdateAnchorLine(SCStudyInterfaceRef sc, SCInputRef Input_AnchorDateTime, SCSubgraphRef Subgraph_LineStyle)
{
	int& r_LineNumber = sc.GetPersistentInt(VBP_PERSISTENT_INT_ANCHOR_LINE);
	double& r_LastSetTime = sc.GetPersistentDouble(VBP_PERSISTENT_DOUBLE_ANCHOR_LINE_TIME);

	const int LastIndex = sc.ArraySize - 1;

	// The user deleted the line: draw it again where it was.
	if (r_LineNumber != 0 && sc.UserDrawnChartDrawingExists(sc.ChartNumber, r_LineNumber) == 0)
		r_LineNumber = 0;

	SCDateTime AnchorDateTime = Input_AnchorDateTime.GetDateTime();

	// First use: start the line 60 bars back.
	if (AnchorDateTime.GetAsDouble() <= 0.0)
	{
		AnchorDateTime = sc.BaseDateTimeIn[LastIndex >= 60 ? LastIndex - 60 : 0];
		Input_AnchorDateTime.SetDateTime(AnchorDateTime);
	}

	bool MoveLine = r_LineNumber == 0;

	if (r_LineNumber != 0)
	{
		s_UseTool Line;
		if (sc.GetUserDrawnDrawingByLineNumber(sc.ChartNumber, r_LineNumber, Line) != 0)
		{
			const SCDateTime LineDateTime = Line.BeginDateTime;

			if (LineDateTime.GetAsDouble() != r_LastSetTime)
			{
				// Dragged on the chart: save the new position in the input.
				AnchorDateTime = LineDateTime;
				Input_AnchorDateTime.SetDateTime(AnchorDateTime);
				r_LastSetTime = LineDateTime.GetAsDouble();
			}
			else if (AnchorDateTime.GetAsDouble() != r_LastSetTime)
			{
				// Typed into the input: move the line there.
				MoveLine = true;
			}
		}
	}

	int AnchorIndex = sc.GetContainingIndexForSCDateTime(sc.ChartNumber, AnchorDateTime);
	if (AnchorIndex < 0)
		AnchorIndex = 0;
	if (AnchorIndex > LastIndex)
		AnchorIndex = LastIndex;

	if (MoveLine)
	{
		s_UseTool Tool;
		Tool.Clear();
		Tool.ChartNumber = sc.ChartNumber;
		Tool.DrawingType = DRAWING_VERTICALLINE;
		Tool.Region = sc.GraphRegion;
		Tool.AddMethod = UTAM_ADD_OR_ADJUST;
		Tool.AddAsUserDrawnDrawing = 1;
		Tool.AllowSaveToChartbook = 0;
		Tool.BeginDateTime = AnchorDateTime;
		Tool.Color = Subgraph_LineStyle.PrimaryColor;
		Tool.LineWidth = static_cast<uint16_t>(Subgraph_LineStyle.LineWidth < 1 ? 1 : Subgraph_LineStyle.LineWidth);
		Tool.LineStyle = Subgraph_LineStyle.LineStyle;
		Tool.Text = "VbP Anchor";

		if (r_LineNumber != 0)
			Tool.LineNumber = r_LineNumber;

		if (sc.UseTool(Tool) > 0)
		{
			r_LineNumber = Tool.LineNumber;
			r_LastSetTime = AnchorDateTime.GetAsDouble();
		}
	}

	return AnchorIndex;
}

/*==========================================================================*/
// Zeroes the POC, VAH and VAL lines from FromIndex to the last bar.
void VbP_ClearLines(SCStudyInterfaceRef sc, int FromIndex)
{
	for (int SubgraphIndex = 0; SubgraphIndex < VBP_NUM_LINE_SUBGRAPHS; ++SubgraphIndex)
	{
		for (int BarIndex = FromIndex; BarIndex < sc.ArraySize; ++BarIndex)
			sc.Subgraph[SubgraphIndex][BarIndex] = 0;
	}
}

// A header row in the inputs list: a name and no setting.
void VbP_SetHeaderInput(SCInputRef Input, const char* Name)
{
	Input.Name = Name;
	Input.SetCustomInputStrings(" ");
	Input.SetCustomInputIndex(0);
}

/*==========================================================================*/
SCSFExport scsf_VolumeByPrice(SCStudyInterfaceRef sc)
{
	SCSubgraphRef Subgraph_POC = sc.Subgraph[VBP_SG_POC];
	SCSubgraphRef Subgraph_VAH = sc.Subgraph[VBP_SG_VAH];
	SCSubgraphRef Subgraph_VAL = sc.Subgraph[VBP_SG_VAL];
	SCSubgraphRef Subgraph_AnchorLine = sc.Subgraph[VBP_SG_ANCHOR_LINE];

	SCInputRef Input_CalculationMethod = sc.Input[VBP_IN_CALCULATION_METHOD];
	SCInputRef Input_RotationSize = sc.Input[VBP_IN_ROTATION_SIZE];
	SCInputRef Input_SwingMode = sc.Input[VBP_IN_SWING_MODE];
	SCInputRef Input_DisplayMode = sc.Input[VBP_IN_DISPLAY_MODE];
	SCInputRef Input_TicksPerBar = sc.Input[VBP_IN_TICKS_PER_BAR];
	SCInputRef Input_ValueAreaPercent = sc.Input[VBP_IN_VALUE_AREA_PERCENT];
	SCInputRef Input_FillSpaceBars = sc.Input[VBP_IN_FILL_SPACE_BARS];
	SCInputRef Input_AnchorDateTime = sc.Input[VBP_IN_ANCHOR_DATE_TIME];
	SCInputRef Input_VolumeTicksPerBar = sc.Input[VBP_IN_VOLUME_TICKS_PER_BAR];
	SCInputRef Input_AtrMultiple = sc.Input[VBP_IN_ATR_MULTIPLE];
	SCInputRef Input_LegProfile = sc.Input[VBP_IN_LEG_PROFILE];

	if (sc.SetDefaults)
	{
		sc.GraphName = "Anchored VbP";
		sc.StudyDescription = "Anchored volume or delta profile at the right edge of the chart. Anchors to rotations, sessions and periods, a rolling lookback, or a draggable line.";

		sc.AutoLoop = 0;
		sc.GraphRegion = 0;
		sc.MaintainVolumeAtPriceData = 1;

		// Sierra's own "Draw Study Underneath Main Price Graph" setting
		// controls whether candles draw over the profile.
		sc.DrawStudyUnderneathMainPriceGraph = 0;
		sc.ValueFormat = VALUEFORMAT_INHERITED;

		// Subgraphs

		Subgraph_POC.Name = "POC";
		Subgraph_POC.PrimaryColor = RGB(255, 215, 0);

		Subgraph_VAH.Name = "VAH";
		Subgraph_VAH.PrimaryColor = RGB(160, 160, 160);

		Subgraph_VAL.Name = "VAL";
		Subgraph_VAL.PrimaryColor = RGB(160, 160, 160);

		for (int SubgraphIndex = 0; SubgraphIndex < VBP_NUM_LINE_SUBGRAPHS; ++SubgraphIndex)
			sc.Subgraph[SubgraphIndex].LineWidth = 1;

		// The remaining subgraphs only hold profile colors.
		sc.Subgraph[VBP_SG_VOLUME_COLOR].Name = "Profile: Volume Color";
		sc.Subgraph[VBP_SG_VOLUME_COLOR].PrimaryColor = RGB(90, 90, 110);

		sc.Subgraph[VBP_SG_VALUE_AREA_COLOR].Name = "Profile: Value Area Color";
		sc.Subgraph[VBP_SG_VALUE_AREA_COLOR].PrimaryColor = RGB(110, 130, 170);

		sc.Subgraph[VBP_SG_POC_COLOR].Name = "Profile: POC Color";
		sc.Subgraph[VBP_SG_POC_COLOR].PrimaryColor = RGB(255, 215, 0);

		// The second color of each delta color is the text color for
		// numbers on those bars.
		SCSubgraphRef Subgraph_PositiveDeltaColor = sc.Subgraph[VBP_SG_POSITIVE_DELTA_COLOR];
		Subgraph_PositiveDeltaColor.Name = "Profile: Positive Delta Color";
		Subgraph_PositiveDeltaColor.PrimaryColor = RGB(0, 86, 128);
		Subgraph_PositiveDeltaColor.SecondaryColor = RGB(128, 214, 255);
		Subgraph_PositiveDeltaColor.SecondaryColorUsed = 1;

		SCSubgraphRef Subgraph_NegativeDeltaColor = sc.Subgraph[VBP_SG_NEGATIVE_DELTA_COLOR];
		Subgraph_NegativeDeltaColor.Name = "Profile: Negative Delta Color";
		Subgraph_NegativeDeltaColor.PrimaryColor = RGB(128, 64, 64);
		Subgraph_NegativeDeltaColor.SecondaryColor = RGB(226, 199, 199);
		Subgraph_NegativeDeltaColor.SecondaryColorUsed = 1;

		sc.Subgraph[VBP_SG_THRESHOLD_COLOR].Name = "Profile: Below Threshold Color";
		sc.Subgraph[VBP_SG_THRESHOLD_COLOR].PrimaryColor = RGB(110, 110, 110);

		sc.Subgraph[VBP_SG_TEXT_COLOR].Name = "Profile: Text Color";
		sc.Subgraph[VBP_SG_TEXT_COLOR].PrimaryColor = RGB(255, 255, 255);

		sc.Subgraph[VBP_SG_OUTLINE_COLOR].Name = "Profile: Outline Color";
		sc.Subgraph[VBP_SG_OUTLINE_COLOR].PrimaryColor = RGB(30, 30, 30);

		sc.Subgraph[VBP_SG_LABEL_COLOR].Name = "Profile: Label Color";
		sc.Subgraph[VBP_SG_LABEL_COLOR].PrimaryColor = RGB(140, 146, 165);

		Subgraph_AnchorLine.Name = "Manual Line: Anchor Line";
		Subgraph_AnchorLine.PrimaryColor = RGB(110, 110, 120);
		Subgraph_AnchorLine.LineWidth = 1;
		Subgraph_AnchorLine.LineStyle = LINESTYLE_DOT;

		// Every subgraph starts hidden. The color subgraphs also stay out of
		// the chart's value windows.
		for (int SubgraphIndex = 0; SubgraphIndex < VBP_NUM_SUBGRAPHS; ++SubgraphIndex)
		{
			sc.Subgraph[SubgraphIndex].DrawStyle = DRAWSTYLE_IGNORE;
			sc.Subgraph[SubgraphIndex].DrawZeros = false;

			if (SubgraphIndex >= VBP_NUM_LINE_SUBGRAPHS)
				sc.Subgraph[SubgraphIndex].DisplayNameValueInWindowsFlags = 0;
		}

		// Anchor

		Input_CalculationMethod.Name = "Calculation Method";
		Input_CalculationMethod.SetCustomInputStrings("Rotation;Time Based;Rolling Lookback;Manual Line");
		Input_CalculationMethod.SetCustomInputIndex(VBP_METHOD_ROTATION);

		sc.Input[VBP_IN_TIME_PERIOD].Name = "Time Based: Period";
		sc.Input[VBP_IN_TIME_PERIOD].SetCustomInputStrings("Day (Globex + RTH);RTH;Globex;Active Session (RTH or Globex);Week;Month;Quarter");
		sc.Input[VBP_IN_TIME_PERIOD].SetCustomInputIndex(VBP_PERIOD_ACTIVE_SESSION);

		sc.Input[VBP_IN_GLOBEX_OPEN_TIME].Name = "Globex Open Time (Chart Time Zone)";
		sc.Input[VBP_IN_GLOBEX_OPEN_TIME].SetTime(18 * SECONDS_PER_HOUR);

		sc.Input[VBP_IN_RTH_OPEN_TIME].Name = "RTH Open Time (Chart Time Zone)";
		sc.Input[VBP_IN_RTH_OPEN_TIME].SetTime(9 * SECONDS_PER_HOUR + 30 * SECONDS_PER_MINUTE);

		sc.Input[VBP_IN_RTH_CLOSE_TIME].Name = "RTH Close Time (Chart Time Zone)";
		sc.Input[VBP_IN_RTH_CLOSE_TIME].SetTime(16 * SECONDS_PER_HOUR);

		sc.Input[VBP_IN_LOOKBACK_DAYS].Name = "Rolling Lookback: Trading Days";
		sc.Input[VBP_IN_LOOKBACK_DAYS].SetInt(5);
		sc.Input[VBP_IN_LOOKBACK_DAYS].SetIntLimits(1, 250);

		// Set by dragging the anchor line; 0 = not placed yet.
		Input_AnchorDateTime.Name = "Manual Line: Anchor Date-Time";
		Input_AnchorDateTime.SetDateTime(0.0);

		// Rotation

		Input_RotationSize.Name = "Rotation Size (Points)";
		Input_RotationSize.SetDouble(50.0);
		Input_RotationSize.SetDoubleLimits(0.000001, 1000000.0);

		Input_SwingMode.Name = "Swing Mode (Swings Back to Anchor)";
		Input_SwingMode.SetInt(1);
		Input_SwingMode.SetIntLimits(1, 20);

		Input_AtrMultiple.Name = "Scale With Volatility: ATR Multiple (0 = Off)";
		Input_AtrMultiple.SetDouble(0.0);
		Input_AtrMultiple.SetDoubleLimits(0.0, 1000.0);

		sc.Input[VBP_IN_ATR_LENGTH].Name = "ATR Length (1-Minute Bars)";
		sc.Input[VBP_IN_ATR_LENGTH].SetInt(30);
		sc.Input[VBP_IN_ATR_LENGTH].SetIntLimits(1, VBP_MAX_ATR_LENGTH);

		Input_LegProfile.Name = "Leg Profile";
		Input_LegProfile.SetCustomInputStrings("Current Leg;Current + Previous Leg;Previous Leg Only");
		Input_LegProfile.SetCustomInputIndex(VBP_LEG_CURRENT);

		// Profile

		Input_DisplayMode.Name = "Display Mode";
		Input_DisplayMode.SetCustomInputStrings("Volume;Delta;Volume + Delta (Split)");
		Input_DisplayMode.SetCustomInputIndex(VBP_DISPLAY_SPLIT);

		Input_TicksPerBar.Name = "Ticks Per Bar";
		Input_TicksPerBar.SetInt(10);
		Input_TicksPerBar.SetIntLimits(1, 1000);

		Input_ValueAreaPercent.Name = "Value Area %";
		Input_ValueAreaPercent.SetDouble(70.0);
		Input_ValueAreaPercent.SetDoubleLimits(1.0, 100.0);

		// Delta

		sc.Input[VBP_IN_THRESHOLD].Name = "Threshold (Delta and Split, 0 = Off)";
		sc.Input[VBP_IN_THRESHOLD].SetDouble(25.0);
		sc.Input[VBP_IN_THRESHOLD].SetDoubleLimits(0.0, 100000000.0);

		sc.Input[VBP_IN_BOXED_DELTA].Name = "Outlined Box Style Over Threshold";
		sc.Input[VBP_IN_BOXED_DELTA].SetYesNo(false);

		// Split Mode

		Input_VolumeTicksPerBar.Name = "Volume Ticks Per Bar (0 = Same)";
		Input_VolumeTicksPerBar.SetInt(1);
		Input_VolumeTicksPerBar.SetIntLimits(0, 1000);

		sc.Input[VBP_IN_DELTA_SIDE_WIDTH].Name = "Delta Side Width (Pixels, 0 = Half)";
		sc.Input[VBP_IN_DELTA_SIDE_WIDTH].SetInt(0);
		sc.Input[VBP_IN_DELTA_SIDE_WIDTH].SetIntLimits(0, 2000);

		sc.Input[VBP_IN_VOLUME_SIDE_WIDTH].Name = "Volume Side Width (Pixels, 0 = Half)";
		sc.Input[VBP_IN_VOLUME_SIDE_WIDTH].SetInt(0);
		sc.Input[VBP_IN_VOLUME_SIDE_WIDTH].SetIntLimits(0, 2000);

		sc.Input[VBP_IN_SPLIT_GAP].Name = "Gap Between Sides (Pixels)";
		sc.Input[VBP_IN_SPLIT_GAP].SetInt(6);
		sc.Input[VBP_IN_SPLIT_GAP].SetIntLimits(0, 200);

		// Position

		sc.Input[VBP_IN_PROFILE_WIDTH].Name = "Profile Width (Pixels)";
		sc.Input[VBP_IN_PROFILE_WIDTH].SetInt(100);
		sc.Input[VBP_IN_PROFILE_WIDTH].SetIntLimits(10, 2000);

		sc.Input[VBP_IN_POSITION_OFFSET].Name = "Position Offset (Pixels From Right Edge)";
		sc.Input[VBP_IN_POSITION_OFFSET].SetInt(250);
		sc.Input[VBP_IN_POSITION_OFFSET].SetIntLimits(0, 5000);

		Input_FillSpaceBars.Name = "Right Side Space for Profile (Bars, 0 = Off)";
		Input_FillSpaceBars.SetInt(0);
		Input_FillSpaceBars.SetIntLimits(0, 500);

		sc.Input[VBP_IN_DOM_COLUMN].Name = "Trade DOM: Draw in Column";
		sc.Input[VBP_IN_DOM_COLUMN].SetCustomInputStrings("Off (Chart Right Edge);General Purpose 1;General Purpose 2;General Purpose 3;General Purpose 4;General Purpose 5");
		sc.Input[VBP_IN_DOM_COLUMN].SetCustomInputIndex(0);

		sc.Input[VBP_IN_VERTICAL_ADJUST].Name = "Vertical Adjust (Pixels, + = Down)";
		sc.Input[VBP_IN_VERTICAL_ADJUST].SetInt(0);
		sc.Input[VBP_IN_VERTICAL_ADJUST].SetIntLimits(-100, 100);

		// Bar Style

		sc.Input[VBP_IN_OPACITY].Name = "Opacity % (100 = Solid)";
		sc.Input[VBP_IN_OPACITY].SetInt(100);
		sc.Input[VBP_IN_OPACITY].SetIntLimits(1, 100);

		sc.Input[VBP_IN_OUTLINE].Name = "Outline Bars";
		sc.Input[VBP_IN_OUTLINE].SetYesNo(false);

		// Numbers

		sc.Input[VBP_IN_SHOW_NUMBERS].Name = "Show Numbers";
		sc.Input[VBP_IN_SHOW_NUMBERS].SetYesNo(true);

		sc.Input[VBP_IN_FONT_SIZE].Name = "Font Size";
		sc.Input[VBP_IN_FONT_SIZE].SetInt(8);
		sc.Input[VBP_IN_FONT_SIZE].SetIntLimits(4, 48);

		sc.Input[VBP_IN_TEXT_ALIGNMENT].Name = "Text Alignment";
		sc.Input[VBP_IN_TEXT_ALIGNMENT].SetCustomInputStrings("Left;Center;Right");
		sc.Input[VBP_IN_TEXT_ALIGNMENT].SetCustomInputIndex(VBP_TEXT_RIGHT);

		sc.Input[VBP_IN_BOLD].Name = "Bold Text";
		sc.Input[VBP_IN_BOLD].SetYesNo(false);

		// Labels: the profile's name above or below it. Empty = no label.

		sc.Input[VBP_IN_LABEL_POSITION].Name = "Label Position";
		sc.Input[VBP_IN_LABEL_POSITION].SetCustomInputStrings("Top;Bottom;Top & Bottom");
		sc.Input[VBP_IN_LABEL_POSITION].SetCustomInputIndex(VBP_LABEL_TOP_AND_BOTTOM);

		sc.Input[VBP_IN_CURRENT_LEG_LABEL].Name = "Current Leg Label";
		sc.Input[VBP_IN_CURRENT_LEG_LABEL].SetString("Current Leg");

		sc.Input[VBP_IN_PREVIOUS_LEG_LABEL].Name = "Previous Leg Label";
		sc.Input[VBP_IN_PREVIOUS_LEG_LABEL].SetString("Previous Leg");

		// Volume Colors by % of POC: a fade from the low color (0%) to the
		// high color (100%).

		sc.Input[VBP_IN_COLOR_BY_PERCENT_OF_POC].Name = "Color Volume Bars by % of POC";
		sc.Input[VBP_IN_COLOR_BY_PERCENT_OF_POC].SetYesNo(false);

		sc.Input[VBP_IN_LOW_VOLUME_COLOR].Name = "Low Volume Color (0% of POC)";
		sc.Input[VBP_IN_LOW_VOLUME_COLOR].SetColor(RGB(52, 57, 65));

		sc.Input[VBP_IN_HIGH_VOLUME_COLOR].Name = "High Volume Color (100% of POC)";
		sc.Input[VBP_IN_HIGH_VOLUME_COLOR].SetColor(RGB(227, 228, 232));

		// Header rows

		VbP_SetHeaderInput(sc.Input[VBP_IN_ANCHOR_HEADER], "========== Anchor ==========");
		VbP_SetHeaderInput(sc.Input[VBP_IN_ROTATION_HEADER], "========== Rotation ==========");
		VbP_SetHeaderInput(sc.Input[VBP_IN_PROFILE_HEADER], "========== Profile ==========");
		VbP_SetHeaderInput(sc.Input[VBP_IN_DELTA_HEADER], "========== Delta ==========");
		VbP_SetHeaderInput(sc.Input[VBP_IN_SPLIT_HEADER], "========== Split Mode ==========");
		VbP_SetHeaderInput(sc.Input[VBP_IN_POSITION_HEADER], "========== Position ==========");
		VbP_SetHeaderInput(sc.Input[VBP_IN_BAR_STYLE_HEADER], "========== Bar Style ==========");
		VbP_SetHeaderInput(sc.Input[VBP_IN_NUMBERS_HEADER], "========== Numbers ==========");
		VbP_SetHeaderInput(sc.Input[VBP_IN_LABELS_HEADER], "========== Labels ==========");
		VbP_SetHeaderInput(sc.Input[VBP_IN_POC_COLORS_HEADER], "========== Volume Colors by % of POC ==========");

		uint16_t Position = 1;
		for (int InputIndex : VBP_INPUT_DISPLAY_ORDER)
			sc.Input[InputIndex].DisplayOrder = Position++;

		return;
	}

	s_VbPState*& rp_State = reinterpret_cast<s_VbPState*&>(sc.GetPersistentPointer(VBP_PERSISTENT_POINTER_STATE));

	if (sc.LastCallToFunction)
	{
		delete rp_State;
		rp_State = nullptr;

		VbP_DeleteAnchorLine(sc);

		if (Input_FillSpaceBars.GetInt() > 0)
		{
			sc.PreserveFillSpace = 0;
			sc.NumFillSpaceBars = 0;
		}

		return;
	}

	// The optional right side space keeps the newest bars clear of the
	// profile.
	if (Input_FillSpaceBars.GetInt() > 0)
	{
		sc.PreserveFillSpace = 1;
		sc.NumFillSpaceBars = Input_FillSpaceBars.GetInt();
	}

	// Set every call so it survives the DLL being reloaded.
	sc.p_GDIFunction = VbP_DrawProfile;

	if (rp_State == nullptr || sc.UpdateStartIndex == 0)
	{
		delete rp_State;
		rp_State = new s_VbPState;
		VbP_ClearLines(sc, 0);
	}

	s_VbPState& State = *rp_State;

	if (sc.ArraySize == 0)
		return;

	const int LastIndex = sc.ArraySize - 1;
	const int Method = Input_CalculationMethod.GetIndex();
	const bool ManualLine = Method == VBP_METHOD_MANUAL_LINE;
	const int TicksPerRow = Input_TicksPerBar.GetInt() < 1 ? 1 : Input_TicksPerBar.GetInt();
	const double ValueAreaPercent = Input_ValueAreaPercent.GetDouble();

	// A call with no new trade and no full recalculation can't change the
	// profile, so it does nothing; the drawing function still redraws the
	// last result. The exception is Manual Line, where Sierra saves a dragged
	// line's new position when the mouse button is released, and that call
	// reads it.
	const bool NewData = sc.ArraySize != State.SeenArraySize || sc.Volume[LastIndex] != State.SeenLastVolume;
	State.SeenArraySize = sc.ArraySize;
	State.SeenLastVolume = sc.Volume[LastIndex];

	if (!NewData && sc.UpdateStartIndex != 0
		&& !(ManualLine && sc.PointerEventType == SC_POINTER_BUTTON_UP))
	{
		return;
	}

	// The rotation size: fixed, or scaled with the 1-minute ATR bar by bar.
	const bool ScaleRotation = Method == VBP_METHOD_ROTATION && Input_AtrMultiple.GetDouble() > 0;

	if (ScaleRotation)
		VbP_UpdateAtr(sc, State.Atr);

	auto RotationAt = [&](int BarIndex)
	{
		if (ScaleRotation && BarIndex < static_cast<int>(State.Atr.BarRotation.size()))
		{
			// The forming bar before its first trade is read uses the size
			// of the bar before it.
			for (int Index = BarIndex; Index >= 0 && Index >= BarIndex - 1; --Index)
			{
				if (State.Atr.BarRotation[Index] > 0)
					return State.Atr.BarRotation[Index];
			}
		}
		return Input_RotationSize.GetDouble();
	};

	// Closed bars go into the anchor state for good. The bar that is still
	// forming is applied to a copy, so its changing values aren't counted
	// more than once.
	for (int BarIndex = State.NextAnchorBar; BarIndex < LastIndex; ++BarIndex)
		VbP_ApplyAnchorBar(sc, BarIndex, State.Anchor, RotationAt(BarIndex));

	if (State.NextAnchorBar < LastIndex)
		State.NextAnchorBar = LastIndex;

	s_VbPAnchorState LiveAnchor = State.Anchor;
	VbP_ApplyAnchorBar(sc, LastIndex, LiveAnchor, RotationAt(LastIndex));

	// The study is called on mouse events while the anchor line is in use, so
	// the profile follows the line as soon as it is dropped. See the early
	// return above for how those calls are kept cheap.
	sc.ReceivePointerEvents = ManualLine ? ACS_RECEIVE_POINTER_EVENTS_ALWAYS_FOR_ALL_TOOLS : ACS_RECEIVE_NO_POINTER_EVENTS;

	if (!ManualLine && sc.GetPersistentInt(VBP_PERSISTENT_INT_ANCHOR_LINE) != 0)
		VbP_DeleteAnchorLine(sc);

	const int AnchorIndex = ManualLine ? VbP_UpdateAnchorLine(sc, Input_AnchorDateTime, Subgraph_AnchorLine) : VbP_GetAnchorIndex(sc, LiveAnchor);

	if (AnchorIndex != State.ProfileAnchor)
	{
		// Clear the lines of the previous profile. The new profile redraws
		// them from its anchor.
		if (State.ProfileAnchor >= 0)
		{
			VbP_ClearLines(sc, (AnchorIndex >= 0 && AnchorIndex < State.ProfileAnchor) ? AnchorIndex : State.ProfileAnchor);
		}

		State.ProfileAnchor = AnchorIndex;
		State.NextProfileBar = AnchorIndex;
		State.ClosedProfile.Clear();
		State.WrittenThroughIndex = -1;
	}

	if (AnchorIndex < 0)
	{
		State.Rows.clear();
		State.VolumeRows.clear();
		State.PrevRows.clear();
		State.PrevVolumeRows.clear();
		State.PrevLegStart = State.PrevLegEnd = -1;
		return;
	}

	// Add closed bars to the profile.
	for (int BarIndex = State.NextProfileBar; BarIndex < LastIndex; ++BarIndex)
	{
		if (VbP_IncludeBar(sc, BarIndex))
			VbP_AddBarToProfile(sc, BarIndex, State.ClosedProfile);
	}

	if (State.NextProfileBar < LastIndex)
		State.NextProfileBar = LastIndex;

	// The profile as of now: the closed bars plus the forming bar. Copying
	// into the reused LiveProfile needs no new memory once it has grown.
	State.LiveProfile = State.ClosedProfile;

	if (VbP_IncludeBar(sc, LastIndex))
		VbP_AddBarToProfile(sc, LastIndex, State.LiveProfile);

	double POC = 0, VAH = 0, VAL = 0;
	State.TicksPerRow = TicksPerRow;

	if (!VbP_BuildRows(sc, State.LiveProfile, TicksPerRow, ValueAreaPercent, State.Rows, POC, VAH, VAL))
		return;

	// Split mode with its own volume row size: build the volume rows too.
	// POC and the value area are volume levels, so their lines follow them.
	const int VolumeTicksPerRow = Input_VolumeTicksPerBar.GetInt();

	if (Input_DisplayMode.GetIndex() == VBP_DISPLAY_SPLIT && VolumeTicksPerRow > 0 && VolumeTicksPerRow != TicksPerRow)
	{
		State.VolumeTicksPerRow = VolumeTicksPerRow;
		VbP_BuildRows(sc, State.LiveProfile, VolumeTicksPerRow, ValueAreaPercent, State.VolumeRows, POC, VAH, VAL);
	}
	else
		State.VolumeRows.clear();

	// The previous Rotation leg, from the pivot before the anchor through the
	// anchor bar. Its bars are closed, so it is built once per leg, unless
	// the anchor is the bar still forming.
	const int LegChoice = Method == VBP_METHOD_ROTATION ? static_cast<int>(Input_LegProfile.GetIndex()) : VBP_LEG_CURRENT;
	State.PrevLegOnly = LegChoice == VBP_LEG_PREVIOUS_ONLY;

	int PrevLegStart = -1;
	if (LegChoice != VBP_LEG_CURRENT)
	{
		const int AnchorPivot = LiveAnchor.NumPivots - Input_SwingMode.GetInt();
		if (AnchorPivot >= 1)
			PrevLegStart = LiveAnchor.Pivots[AnchorPivot - 1];
	}

	if (PrevLegStart < 0 || PrevLegStart >= AnchorIndex)
	{
		State.PrevRows.clear();
		State.PrevVolumeRows.clear();
		State.PrevLegStart = State.PrevLegEnd = -1;
	}
	else if (PrevLegStart != State.PrevLegStart || AnchorIndex != State.PrevLegEnd || AnchorIndex >= LastIndex)
	{
		s_VbPProfile LegProfile;
		for (int BarIndex = PrevLegStart; BarIndex <= AnchorIndex; ++BarIndex)
		{
			if (VbP_IncludeBar(sc, BarIndex))
				VbP_AddBarToProfile(sc, BarIndex, LegProfile);
		}

		double LegPOC = 0, LegVAH = 0, LegVAL = 0;
		VbP_BuildRows(sc, LegProfile, TicksPerRow, ValueAreaPercent, State.PrevRows, LegPOC, LegVAH, LegVAL);

		if (!State.VolumeRows.empty())
			VbP_BuildRows(sc, LegProfile, State.VolumeTicksPerRow, ValueAreaPercent, State.PrevVolumeRows, LegPOC, LegVAH, LegVAL);
		else
			State.PrevVolumeRows.clear();

		State.PrevLegStart = PrevLegStart;
		State.PrevLegEnd = AnchorIndex;
	}

	// The POC and value area lines run from the anchor to the last bar. Only
	// rewrite the whole span when a level moved.
	int WriteFrom = State.WrittenThroughIndex + 1;
	if (POC != State.WrittenPOC || VAH != State.WrittenVAH || VAL != State.WrittenVAL || WriteFrom < AnchorIndex)
		WriteFrom = AnchorIndex;

	for (int BarIndex = WriteFrom; BarIndex <= LastIndex; ++BarIndex)
	{
		Subgraph_POC[BarIndex] = static_cast<float>(POC);
		Subgraph_VAH[BarIndex] = static_cast<float>(VAH);
		Subgraph_VAL[BarIndex] = static_cast<float>(VAL);
	}

	State.WrittenPOC = POC;
	State.WrittenVAH = VAH;
	State.WrittenVAL = VAL;
	State.WrittenThroughIndex = LastIndex;
}

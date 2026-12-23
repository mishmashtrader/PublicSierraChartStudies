// MishMashTrader Studies: Risk Entry, VWAP Extensions, MTF VWAP Levels, Daily MGI, Anchored VbP, RTH VWAP
// Copyright (c) 2026 MishMashTrader
// Licensed under the MIT License. See the LICENSE file or https://opensource.org/licenses/MIT
//
// All 6 studies in one file. Copy it into Sierra Chart's ACS_Source folder and
// build it with Analysis >> Build Custom Studies DLL >> Remote Build.
// Each study is in its own namespace so helper names can't clash.

#include "sierrachart.h"
#include <vector>
#include <math.h>
#include <stdint.h>
#include <string.h>

SCDLLName("MishMashTrader Studies")

// ==========================================================================
// Risk Entry
// ==========================================================================
namespace study_RiskEntry {
// ----- RiskEntry/RiskEntry.cpp
// Risk Entry - MishMashTrader Studies
// Copyright (c) 2026 MishMashTrader
// Licensed under the MIT License. See the LICENSE file or https://opensource.org/licenses/MIT

// (moved to top) #include "sierrachart.h"

#pragma comment(lib, "user32.lib")  // GetKeyState, for the hotkey modifiers

// (replaced by the shared SCDLLName) SCDLLName("MishMashTrader Studies: Risk Entry")

/*============================================================================
	Risk Entry

	Driven by hotkeys (set in the inputs, Ctrl+Shift by default). Sierra sends key
	presses only to the chart that has focus, so the study can be on any number of
	charts and only the chart you are on acts.
	The hotkeys are off while the study is hidden.
	Change Direction toggles between Long (the default) and Short. Execute submits
	a market order for the selected side, sized so that
	a stop just beyond the most recent swing low (long) or swing high (short)
	risks the specified dollar amount.
	The entry carries up to 4 limit targets at R multiples of the stop distance,
	each paired OCO with its own stop, or all covered by one common stop.
	Execute 0.5X does the same with the stop twice as far from the entry, so the
	same risk buys half the size, and the targets are R multiples of that wider stop.
	Add 1, while in a position, buys (sells) 1 contract at market and, once it
	fills, adds it to the target with the fewest contracts (the farthest on a tie)
	and to the stop. Reduce 1 takes 1 contract
	off the target with the most contracts and off the stop, then closes it at market.
	If no swing qualifies, the lowest low / highest high of recent bars is used.

	The stop for the selected side is shown as a horizontal line the user can drag.
	The line follows the swing until it is moved; once moved, its price is used
	as the stop until Default Stop is pressed or an entry is sent. While a
	position is open the line is hidden and the status text shows the position.
----------------------------------------------------------------------------*/

const int NUM_TARGETS = 4;

// Input numbers are fixed so settings saved on a chart carry over; DisplayOrder sets the order shown.
enum InputIndexEnum : int
{
	INPUT_ENABLED = 0,
	INPUT_RISK_AMOUNT = 1,
	INPUT_COMMISSION = 2,
	INPUT_SWING_STRENGTH = 3,
	INPUT_MAX_BARS_BACK = 4,
	INPUT_STOP_OFFSET = 5,
	INPUT_MIN_SWING_DISTANCE = 6,
	INPUT_MAX_QUANTITY = 7,
	INPUT_TARGET1_R = 8,
	INPUT_TARGET2_R = 9,
	INPUT_TARGET3_R = 10,
	INPUT_TARGET1_PERCENT = 11,
	INPUT_TARGET2_PERCENT = 12,
	// 13 and 14 were the Toggle / Execute button numbers; left unused so saved settings still line up.
	INPUT_ALLOW_ENTRY_WITH_POSITION = 15,
	INPUT_TEXT_HORIZONTAL = 16,
	INPUT_TEXT_VERTICAL = 17,
	INPUT_FIXED_LINE_BARS = 18,
	INPUT_DRAGGABLE_LINES = 19,
	// 20 was the Reset button number.
	INPUT_RESET_AFTER_ENTRY = 21,
	INPUT_TARGET4_R = 22,
	INPUT_TARGET3_PERCENT = 23,
	INPUT_COMMON_STOP = 24,
	INPUT_HEADING_GENERAL = 25,
	INPUT_HEADING_RISK = 26,
	INPUT_HEADING_STOP = 27,
	INPUT_HEADING_TARGETS = 28,
	INPUT_HEADING_HOTKEYS = 29,
	INPUT_HEADING_DISPLAY = 30,
	INPUT_TEXT_RIGHT_SIDE = 31,
	INPUT_FALLBACK_STOP = 32,
	INPUT_FALLBACK_BARS = 33,
	// 34 and 35 were the Execute 0.5X / Add 1 button numbers.
	INPUT_HOTKEY_MODIFIER = 36,
	INPUT_KEY_TOGGLE = 37,
	INPUT_KEY_EXECUTE = 38,
	INPUT_KEY_HALF_SIZE = 39,
	INPUT_KEY_ADD = 40,
	INPUT_KEY_RESET = 41,
	INPUT_KEY_REDUCE = 42,
};

// Persistent variable keys.
enum PersistentIntEnum : int
{
	PI_STATUS_TEXT_LINE = 1,
	PI_LONG_LINE_NUMBER = 2,
	PI_SHORT_LINE_NUMBER = 3,
	PI_LONG_LINE_IS_MANUAL = 4,
	PI_SHORT_LINE_IS_MANUAL = 5,
	PI_SELECTED_DIRECTION = 6,
	PI_ENTRY_DIRECTION = 7,
	PI_WAS_IN_POSITION = 8,
	PI_ADD_TARGETS_BEFORE = 9,  // the targets' total when Add 1 was sent, to see if Sierra Chart already grew them
};

enum PersistentDoubleEnum : int
{
	PD_LONG_LINE_LAST_PRICE = 1,
	PD_SHORT_LINE_LAST_PRICE = 2,
	PD_ENTRY_STOP = 3,
	PD_LAST_ORDER_KEY_TIME = 6,  // when an order hotkey last fired, to ignore key auto-repeat
	PD_LAST_IGNORED_LOG_TIME = 7,  // when an ignored repeat was last logged, so a held key logs once
};

const int PS_LAST_STATUS_TEXT = 1;  // persistent SCString key
const int PI64_PENDING_ADD_ORDER = 1;  // persistent Int64 key: the Add 1 order waiting to fill, 0 if none

enum TradeDirectionEnum : int
{
	DIRECTION_LONG = 1,
	DIRECTION_SHORT = -1
};

struct s_RiskEntryPlan
{
	bool IsValid = false;
	SCString InvalidReason;

	bool HasStop = false;  // StopPrice is set, even if the plan can't be sent (so the line can still be dragged)
	bool IsManualStop = false;
	bool IsFallbackStop = false;  // no swing found, so the lowest low / highest high of recent bars is used
	double EntryPrice = 0.0;
	double SwingPrice = 0.0;
	double StopPrice = 0.0;
	double RiskPerContract = 0.0;
	int TotalQuantity = 0;

	double TargetPrices[NUM_TARGETS] = {};
	int TargetQuantities[NUM_TARGETS] = {};
};

/*==========================================================================*/
// Returns the bar index of the most recent swing low (FindLow = true) or swing
// high whose price is beyond EntryPrice by at least MinimumDistance. A swing low
// is a bar whose Low is strictly lower than the Strength bars before it and no
// higher than the Strength bars after it. Returns -1 if none is found.
int RiskEntry_FindSwing(SCStudyInterfaceRef sc, bool FindLow, int Strength, int MaxBarsBack, double EntryPrice, double MinimumDistance)
{
	const int LastIndex = sc.ArraySize - 1;
	const int EarliestIndex = max(Strength, LastIndex - MaxBarsBack);

	for (int BarIndex = LastIndex - Strength; BarIndex >= EarliestIndex; --BarIndex)
	{
		const double Price = FindLow ? sc.Low[BarIndex] : sc.High[BarIndex];

		if (FindLow && Price > EntryPrice - MinimumDistance)
			continue;

		if (!FindLow && Price < EntryPrice + MinimumDistance)
			continue;

		bool IsSwing = true;

		for (int Offset = 1; Offset <= Strength && IsSwing; ++Offset)
		{
			const double Before = FindLow ? sc.Low[BarIndex - Offset] : sc.High[BarIndex - Offset];
			const double After = FindLow ? sc.Low[BarIndex + Offset] : sc.High[BarIndex + Offset];

			if (FindLow)
				IsSwing = Price < Before && Price <= After;
			else
				IsSwing = Price > Before && Price >= After;
		}

		if (IsSwing)
			return BarIndex;
	}

	return -1;
}

/*==========================================================================*/
// FixedStopPrice is the stop line's price, or 0 to find the swing now. IsDraggedLine
// marks it as a stop the user moved, which the status and log show as "(line)".
// StopMultiplier widens the stop: 2 puts it twice as far from the entry as the line (Execute 0.5X).
s_RiskEntryPlan RiskEntry_BuildPlan(SCStudyInterfaceRef sc, int Direction, double FixedStopPrice, bool IsDraggedLine, int StopMultiplier = 1)
{
	SCInputRef Input_RiskAmount = sc.Input[INPUT_RISK_AMOUNT];
	SCInputRef Input_CommissionPerContract = sc.Input[INPUT_COMMISSION];
	SCInputRef Input_SwingStrength = sc.Input[INPUT_SWING_STRENGTH];
	SCInputRef Input_MaxBarsBack = sc.Input[INPUT_MAX_BARS_BACK];
	SCInputRef Input_StopOffsetInTicks = sc.Input[INPUT_STOP_OFFSET];
	SCInputRef Input_MinimumStopDistanceInTicks = sc.Input[INPUT_MIN_SWING_DISTANCE];
	SCInputRef Input_MaximumQuantity = sc.Input[INPUT_MAX_QUANTITY];
	SCInputRef Input_Target1RMultiple = sc.Input[INPUT_TARGET1_R];
	SCInputRef Input_Target2RMultiple = sc.Input[INPUT_TARGET2_R];
	SCInputRef Input_Target3RMultiple = sc.Input[INPUT_TARGET3_R];
	SCInputRef Input_Target1Percent = sc.Input[INPUT_TARGET1_PERCENT];
	SCInputRef Input_Target2Percent = sc.Input[INPUT_TARGET2_PERCENT];
	SCInputRef Input_Target4RMultiple = sc.Input[INPUT_TARGET4_R];
	SCInputRef Input_Target3Percent = sc.Input[INPUT_TARGET3_PERCENT];
	SCInputRef Input_UseFallbackStop = sc.Input[INPUT_FALLBACK_STOP];
	SCInputRef Input_FallbackLookback = sc.Input[INPUT_FALLBACK_BARS];

	s_RiskEntryPlan Plan;

	const double TickSize = sc.TickSize;
	const double CurrencyValuePerTick = sc.CurrencyValuePerTick;

	if (TickSize <= 0.0 || CurrencyValuePerTick <= 0.0)
	{
		Plan.InvalidReason = "Tick size or currency value per tick is not set for the symbol";
		return Plan;
	}

	// A market buy fills near the Ask and a market sell near the Bid.
	Plan.EntryPrice = (Direction == DIRECTION_LONG) ? sc.Ask : sc.Bid;
	if (Plan.EntryPrice == 0.0)
		Plan.EntryPrice = sc.LastTradePrice;

	if (Plan.EntryPrice == 0.0)
	{
		Plan.InvalidReason = "No current price";
		return Plan;
	}

	if (FixedStopPrice > 0.0)
	{
		Plan.IsManualStop = IsDraggedLine;
		Plan.StopPrice = sc.RoundToTickSize(FixedStopPrice);
	}
	else
	{
		const double MinimumDistance = Input_MinimumStopDistanceInTicks.GetInt() * TickSize;

		const int SwingIndex = RiskEntry_FindSwing(sc, Direction == DIRECTION_LONG, Input_SwingStrength.GetInt(), Input_MaxBarsBack.GetInt(), Plan.EntryPrice, MinimumDistance);

		if (SwingIndex >= 0)
			Plan.SwingPrice = (Direction == DIRECTION_LONG) ? sc.Low[SwingIndex] : sc.High[SwingIndex];
		else if (Input_UseFallbackStop.GetYesNo())
		{
			// Lowest low (long) or highest high (short) of the recent bars, kept at
			// least the minimum distance beyond price.
			const int FirstIndex = max(0, sc.ArraySize - Input_FallbackLookback.GetInt());

			Plan.SwingPrice = (Direction == DIRECTION_LONG)
				? sc.GetLowest(sc.Low, sc.ArraySize - 1, sc.ArraySize - FirstIndex)
				: sc.GetHighest(sc.High, sc.ArraySize - 1, sc.ArraySize - FirstIndex);

			if (Direction == DIRECTION_LONG)
				Plan.SwingPrice = min(Plan.SwingPrice, Plan.EntryPrice - MinimumDistance);
			else
				Plan.SwingPrice = max(Plan.SwingPrice, Plan.EntryPrice + MinimumDistance);

			Plan.IsFallbackStop = true;
		}
		else
		{
			Plan.InvalidReason = (Direction == DIRECTION_LONG) ? "No swing low found below price" : "No swing high found above price";
			return Plan;
		}

		const double StopOffset = Input_StopOffsetInTicks.GetInt() * TickSize;
		Plan.StopPrice = sc.RoundToTickSize(Plan.SwingPrice - Direction * StopOffset);
	}

	Plan.HasStop = true;

	double StopDistance = (Plan.EntryPrice - Plan.StopPrice) * Direction;

	if (StopDistance / TickSize < 0.5)
	{
		Plan.InvalidReason = (Direction == DIRECTION_LONG) ? "Stop is not below price" : "Stop is not above price";
		return Plan;
	}

	if (StopMultiplier > 1)
	{
		Plan.StopPrice = sc.RoundToTickSize(Plan.EntryPrice - Direction * StopMultiplier * StopDistance);
		StopDistance = (Plan.EntryPrice - Plan.StopPrice) * Direction;
	}

	const double StopDistanceInTicks = StopDistance / TickSize;

	Plan.RiskPerContract = StopDistanceInTicks * CurrencyValuePerTick + Input_CommissionPerContract.GetFloat();

	if (Plan.RiskPerContract <= 0.0)
	{
		Plan.InvalidReason = "Risk per contract is zero";
		return Plan;
	}

	// Small epsilon so that an exact division is not lost to floating point error.
	Plan.TotalQuantity = static_cast<int>(floor(Input_RiskAmount.GetFloat() / Plan.RiskPerContract + 1e-9));

	if (Plan.TotalQuantity > Input_MaximumQuantity.GetInt())
		Plan.TotalQuantity = Input_MaximumQuantity.GetInt();

	if (Plan.TotalQuantity < 1)
	{
		Plan.InvalidReason.Format("Risk amount is less than the risk of 1 contract (%.2f)", Plan.RiskPerContract);
		return Plan;
	}

	const float RMultiples[NUM_TARGETS] = { Input_Target1RMultiple.GetFloat(), Input_Target2RMultiple.GetFloat(), Input_Target3RMultiple.GetFloat(), Input_Target4RMultiple.GetFloat() };

	for (int TargetIndex = 0; TargetIndex < NUM_TARGETS; ++TargetIndex)
		Plan.TargetPrices[TargetIndex] = sc.RoundToTickSize(Plan.EntryPrice + Direction * RMultiples[TargetIndex] * StopDistance);

	// Split the quantity by percentage, rounding down, then hand any remainder
	// to the nearest targets first so small positions still have a target.
	// The last target gets whatever percentage the others leave. If the others
	// add up to more than 100, the later ones are cut back.
	int Percents[NUM_TARGETS] = { Input_Target1Percent.GetInt(), Input_Target2Percent.GetInt(), Input_Target3Percent.GetInt(), 0 };

	int RemainingPercent = 100;
	for (int TargetIndex = 0; TargetIndex < NUM_TARGETS - 1; ++TargetIndex)
	{
		Percents[TargetIndex] = min(Percents[TargetIndex], RemainingPercent);
		RemainingPercent -= Percents[TargetIndex];
	}
	Percents[NUM_TARGETS - 1] = RemainingPercent;

	int AssignedQuantity = 0;
	for (int TargetIndex = 0; TargetIndex < NUM_TARGETS; ++TargetIndex)
	{
		Plan.TargetQuantities[TargetIndex] = Plan.TotalQuantity * Percents[TargetIndex] / 100;
		AssignedQuantity += Plan.TargetQuantities[TargetIndex];
	}

	for (int TargetIndex = 0; AssignedQuantity < Plan.TotalQuantity; TargetIndex = (TargetIndex + 1) % NUM_TARGETS)
	{
		if (Percents[TargetIndex] <= 0)
			continue;

		++Plan.TargetQuantities[TargetIndex];
		++AssignedQuantity;
	}

	Plan.IsValid = true;
	return Plan;
}

/*==========================================================================*/
// Only calls UseTool when the text changed, since the study runs on every chart update.
void RiskEntry_DrawStatusText(SCStudyInterfaceRef sc, const SCString& Text)
{
	SCSubgraphRef Subgraph_StatusText = sc.Subgraph[2];
	SCInputRef Input_TextHorizontalPosition = sc.Input[INPUT_TEXT_HORIZONTAL];
	SCInputRef Input_TextVerticalPosition = sc.Input[INPUT_TEXT_VERTICAL];
	SCInputRef Input_TextOnRightSide = sc.Input[INPUT_TEXT_RIGHT_SIDE];

	int& r_TextLineNumber = sc.GetPersistentInt(PI_STATUS_TEXT_LINE);
	SCString& r_LastText = sc.GetPersistentSCString(PS_LAST_STATUS_TEXT);

	// Drawn again if it was deleted from the chart.
	if (r_TextLineNumber != 0 && sc.ChartDrawingExists(sc.ChartNumber, r_TextLineNumber) == 0)
		r_TextLineNumber = 0;

	if (r_TextLineNumber != 0 && !sc.IsFullRecalculation && r_LastText == Text)
		return;

	s_UseTool Tool;
	Tool.Clear();
	Tool.ChartNumber = sc.ChartNumber;
	Tool.DrawingType = DRAWING_TEXT;
	Tool.Region = sc.GraphRegion;
	// On the right side the position is counted in from the right edge and the text is right-aligned.
	if (Input_TextOnRightSide.GetYesNo())
	{
		Tool.BeginDateTime = static_cast<int>(CHART_DRAWING_MAX_HORIZONTAL_AXIS_RELATIVE_POSITION) + 1 - Input_TextHorizontalPosition.GetInt();
		Tool.TextAlignment = DT_RIGHT;
	}
	else
	{
		Tool.BeginDateTime = Input_TextHorizontalPosition.GetInt();
		Tool.TextAlignment = DT_LEFT;
	}

	Tool.BeginValue = static_cast<float>(Input_TextVerticalPosition.GetInt());
	Tool.UseRelativeVerticalValues = true;
	Tool.Color = Subgraph_StatusText.PrimaryColor;
	Tool.FontSize = Subgraph_StatusText.LineWidth;
	Tool.FontBold = true;
	Tool.Text = Text;
	Tool.AddMethod = UTAM_ADD_OR_ADJUST;

	if (r_TextLineNumber != 0)
		Tool.LineNumber = r_TextLineNumber;

	if (sc.UseTool(Tool) > 0)
	{
		r_TextLineNumber = Tool.LineNumber;
		r_LastText = Text;
	}
}

/*==========================================================================*/
void RiskEntry_DeleteStatusText(SCStudyInterfaceRef sc)
{
	int& r_TextLineNumber = sc.GetPersistentInt(PI_STATUS_TEXT_LINE);

	if (r_TextLineNumber != 0)
		sc.DeleteACSChartDrawing(sc.ChartNumber, TOOL_DELETE_CHARTDRAWING, r_TextLineNumber);

	r_TextLineNumber = 0;
	sc.GetPersistentSCString(PS_LAST_STATUS_TEXT) = "";
}

/*==========================================================================*/
// IncludeTargets adds the target prices and quantities, used for the Message Log.
SCString RiskEntry_DescribePlan(SCStudyInterfaceRef sc, const char* Label, const s_RiskEntryPlan& Plan, bool IncludeTargets)
{
	SCString Text;

	if (!Plan.IsValid)
	{
		Text.Format("%s: %s", Label, Plan.InvalidReason.GetChars());

		if (Plan.HasStop)
		{
			SCString StopText;
			StopText.Format("\nStop %s%s", sc.FormatGraphValue(Plan.StopPrice, sc.BaseGraphValueFormat).GetChars(), Plan.IsManualStop ? " (line)" : "");
			Text += StopText;
		}

		return Text;
	}

	SCString StopSource;
	if (Plan.IsManualStop)
		StopSource = " (line)";
	else if (Plan.IsFallbackStop)
	{
		const int FallbackBars = sc.Input[INPUT_FALLBACK_BARS].GetInt();
		const char* Side = Plan.EntryPrice > Plan.StopPrice ? "low" : "high";
		if (FallbackBars == 1)
			StopSource.Format(" (no swing, candle %s)", Side);
		else
			StopSource.Format(" (no swing, %d-bar %s)", FallbackBars, Side);
	}

	Text.Format("%s: %d @ ~%s  Stop %s%s  Risk $%.2f"
		, Label
		, Plan.TotalQuantity
		, sc.FormatGraphValue(Plan.EntryPrice, sc.BaseGraphValueFormat).GetChars()
		, sc.FormatGraphValue(Plan.StopPrice, sc.BaseGraphValueFormat).GetChars()
		, StopSource.GetChars()
		, Plan.TotalQuantity * Plan.RiskPerContract);

	if (!IncludeTargets)
		return Text;

	SCString Targets;
	Targets.Format("  T %s / %s / %s / %s (%d/%d/%d/%d)"
		, sc.FormatGraphValue(Plan.TargetPrices[0], sc.BaseGraphValueFormat).GetChars()
		, sc.FormatGraphValue(Plan.TargetPrices[1], sc.BaseGraphValueFormat).GetChars()
		, sc.FormatGraphValue(Plan.TargetPrices[2], sc.BaseGraphValueFormat).GetChars()
		, sc.FormatGraphValue(Plan.TargetPrices[3], sc.BaseGraphValueFormat).GetChars()
		, Plan.TargetQuantities[0], Plan.TargetQuantities[1], Plan.TargetQuantities[2], Plan.TargetQuantities[3]);

	Text += Targets;
	return Text;
}

/*==========================================================================*/
// Returns true if the order was accepted.
bool RiskEntry_SubmitEntry(SCStudyInterfaceRef sc, int Direction, double FixedStopPrice, bool IsDraggedLine, int StopMultiplier)
{
	SCInputRef Input_AllowEntryWithPosition = sc.Input[INPUT_ALLOW_ENTRY_WITH_POSITION];

	const bool IsHalfSize = StopMultiplier > 1;
	const char* Label = (Direction == DIRECTION_LONG) ? (IsHalfSize ? "Buy 0.5X" : "Buy") : (IsHalfSize ? "Sell 0.5X" : "Sell");

	if (sc.ChartIsDownloadingHistoricalData(sc.ChartNumber))
	{
		sc.AddMessageToLog("Risk Entry: not sending order while historical data is downloading.", 1);
		return false;
	}

	s_SCPositionData PositionData;
	sc.GetTradePosition(PositionData);

	if (!Input_AllowEntryWithPosition.GetYesNo()
		&& (PositionData.PositionQuantity != 0 || PositionData.WorkingOrdersExist))
	{
		sc.AddMessageToLog("Risk Entry: position or working orders exist. Entry not sent.", 1);
		return false;
	}

	const s_RiskEntryPlan Plan = RiskEntry_BuildPlan(sc, Direction, FixedStopPrice, IsDraggedLine, StopMultiplier);

	if (!Plan.IsValid)
	{
		SCString Message;
		Message.Format("Risk Entry: %s not sent. %s", Label, Plan.InvalidReason.GetChars());
		sc.AddMessageToLog(Message, 1);
		return false;
	}

	s_SCNewOrder NewOrder;
	NewOrder.OrderQuantity = Plan.TotalQuantity;
	NewOrder.OrderType = SCT_ORDERTYPE_MARKET;
	NewOrder.TimeInForce = SCT_TIF_GOOD_TILL_CANCELED;
	NewOrder.TextTag = "Risk Entry";

	// Each OCO group pairs one limit target with a stop at the swing price,
	// or, with the common stop input on, all targets share one Stop All order.
	// Groups with zero quantity are left out and the later groups move up.
	const bool UseCommonStop = sc.Input[INPUT_COMMON_STOP].GetYesNo() != 0;

	double* TargetPriceFields[NUM_TARGETS] = { &NewOrder.Target1Price, &NewOrder.Target2Price, &NewOrder.Target3Price, &NewOrder.Target4Price };
	double* StopPriceFields[NUM_TARGETS] = { &NewOrder.Stop1Price, &NewOrder.Stop2Price, &NewOrder.Stop3Price, &NewOrder.Stop4Price };
	double* GroupQuantityFields[NUM_TARGETS] = { &NewOrder.OCOGroup1Quantity, &NewOrder.OCOGroup2Quantity, &NewOrder.OCOGroup3Quantity, &NewOrder.OCOGroup4Quantity };

	int GroupIndex = 0;
	for (int TargetIndex = 0; TargetIndex < NUM_TARGETS; ++TargetIndex)
	{
		if (Plan.TargetQuantities[TargetIndex] == 0)
			continue;

		*TargetPriceFields[GroupIndex] = Plan.TargetPrices[TargetIndex];
		if (!UseCommonStop)
			*StopPriceFields[GroupIndex] = Plan.StopPrice;
		*GroupQuantityFields[GroupIndex] = Plan.TargetQuantities[TargetIndex];
		++GroupIndex;
	}

	NewOrder.AttachedOrderTarget1Type = SCT_ORDERTYPE_LIMIT;
	NewOrder.AttachedOrderTarget2Type = SCT_ORDERTYPE_LIMIT;
	NewOrder.AttachedOrderTarget3Type = SCT_ORDERTYPE_LIMIT;
	NewOrder.AttachedOrderTarget4Type = SCT_ORDERTYPE_LIMIT;

	if (UseCommonStop)
	{
		NewOrder.StopAllPrice = Plan.StopPrice;
		NewOrder.AttachedOrderStopAllType = SCT_ORDERTYPE_STOP;
	}
	else
	{
		NewOrder.AttachedOrderStop1Type = SCT_ORDERTYPE_STOP;
		NewOrder.AttachedOrderStop2Type = SCT_ORDERTYPE_STOP;
		NewOrder.AttachedOrderStop3Type = SCT_ORDERTYPE_STOP;
		NewOrder.AttachedOrderStop4Type = SCT_ORDERTYPE_STOP;
	}

	sc.MaximumPositionAllowed = Plan.TotalQuantity + static_cast<int>(fabs(PositionData.PositionQuantity));

	const int Result = static_cast<int>(Direction == DIRECTION_LONG ? sc.BuyEntry(NewOrder) : sc.SellEntry(NewOrder));

	SCString Message;
	if (Result > 0)
	{
		// The stop at entry sets 1R for the position status text.
		sc.GetPersistentDouble(PD_ENTRY_STOP) = Plan.StopPrice;
		sc.GetPersistentInt(PI_ENTRY_DIRECTION) = Direction;

		Message = "Risk Entry: sent ";
		Message += RiskEntry_DescribePlan(sc, Label, Plan, true);
	}
	else
		Message.Format("Risk Entry: %s order error. %s", Label, sc.GetTradingErrorTextMessage(Result));

	sc.AddMessageToLog(Message, Result > 0 ? 0 : 1);

	return Result > 0;
}

/*==========================================================================*/
// Persistent variables for the draggable stop line of one direction.
struct s_StopLineState
{
	int& r_LineNumber;
	int& r_IsManual;
	double& r_LastSetPrice;
};

s_StopLineState RiskEntry_GetStopLineState(SCStudyInterfaceRef sc, int Direction)
{
	if (Direction == DIRECTION_LONG)
		return { sc.GetPersistentInt(PI_LONG_LINE_NUMBER), sc.GetPersistentInt(PI_LONG_LINE_IS_MANUAL), sc.GetPersistentDouble(PD_LONG_LINE_LAST_PRICE) };

	return { sc.GetPersistentInt(PI_SHORT_LINE_NUMBER), sc.GetPersistentInt(PI_SHORT_LINE_IS_MANUAL), sc.GetPersistentDouble(PD_SHORT_LINE_LAST_PRICE) };
}

/*==========================================================================*/
void RiskEntry_DeleteStopLine(SCStudyInterfaceRef sc, int Direction)
{
	s_StopLineState State = RiskEntry_GetStopLineState(sc, Direction);

	if (State.r_LineNumber != 0 && sc.UserDrawnChartDrawingExists(sc.ChartNumber, State.r_LineNumber) > 0)
		sc.DeleteUserDrawnACSDrawing(sc.ChartNumber, State.r_LineNumber);

	State.r_LineNumber = 0;
	State.r_IsManual = 0;
	State.r_LastSetPrice = 0.0;
}

/*==========================================================================*/
// Returns the stop price the user dragged the line to, or 0 if the line is
// still following the swing. A line counts as moved once its price differs
// from the price this study last set it to.
double RiskEntry_ReadStopLine(SCStudyInterfaceRef sc, int Direction)
{
	s_StopLineState State = RiskEntry_GetStopLineState(sc, Direction);

	// The user deleted the line: go back to following the swing.
	if (State.r_LineNumber != 0 && sc.UserDrawnChartDrawingExists(sc.ChartNumber, State.r_LineNumber) == 0)
	{
		State.r_LineNumber = 0;
		State.r_IsManual = 0;
	}

	if (State.r_LineNumber == 0)
		return 0.0;

	s_UseTool Line;
	if (sc.GetUserDrawnDrawingByLineNumber(sc.ChartNumber, State.r_LineNumber, Line) == 0)
		return State.r_IsManual ? State.r_LastSetPrice : 0.0;

	const double LinePrice = sc.RoundToTickSize(static_cast<double>(Line.BeginValue));

	if (fabs(LinePrice - State.r_LastSetPrice) >= sc.TickSize * 0.5)
	{
		State.r_IsManual = 1;
		State.r_LastSetPrice = LinePrice;
	}

	return State.r_IsManual ? State.r_LastSetPrice : 0.0;
}

/*==========================================================================*/
// Draws the line at the plan's stop, or moves it there if it is following the swing.
void RiskEntry_UpdateStopLine(SCStudyInterfaceRef sc, int Direction, const s_RiskEntryPlan& Plan)
{
	SCSubgraphRef Subgraph_LineStyle = (Direction == DIRECTION_LONG) ? sc.Subgraph[0] : sc.Subgraph[1];

	s_StopLineState State = RiskEntry_GetStopLineState(sc, Direction);

	if (State.r_IsManual && State.r_LineNumber != 0)
		return;

	// The line stays while the plan can't be sent (risk too high, stop on the wrong
	// side), so it can be dragged to a stop that works. It only goes when no stop is known.
	if (!Plan.HasStop)
	{
		RiskEntry_DeleteStopLine(sc, Direction);
		return;
	}

	if (State.r_LineNumber != 0 && fabs(Plan.StopPrice - State.r_LastSetPrice) < sc.TickSize * 0.5)
		return;

	s_UseTool Tool;
	Tool.Clear();
	Tool.ChartNumber = sc.ChartNumber;
	Tool.DrawingType = DRAWING_HORIZONTALLINE;
	Tool.Region = sc.GraphRegion;
	Tool.AddMethod = UTAM_ADD_OR_ADJUST;
	Tool.AddAsUserDrawnDrawing = 1;
	// Not saved with the Chartbook: the study recreates the lines when it loads.
	Tool.AllowSaveToChartbook = 0;
	Tool.BeginDateTime = sc.BaseDateTimeIn[sc.ArraySize - 1];
	Tool.BeginValue = static_cast<float>(Plan.StopPrice);
	Tool.EndValue = Tool.BeginValue;
	Tool.Color = Subgraph_LineStyle.PrimaryColor;
	Tool.LineWidth = static_cast<uint16_t>(max(1, static_cast<int>(Subgraph_LineStyle.LineWidth)));
	Tool.LineStyle = Subgraph_LineStyle.LineStyle;
	Tool.DisplayHorizontalLineValue = 1;
	Tool.Text = (Direction == DIRECTION_LONG) ? "Long Stop" : "Short Stop";

	if (State.r_LineNumber != 0)
		Tool.LineNumber = State.r_LineNumber;

	if (sc.UseTool(Tool) > 0)
	{
		State.r_LineNumber = Tool.LineNumber;
		State.r_LastSetPrice = Plan.StopPrice;
	}
}

/*==========================================================================*/
// The working stop of the open position.
struct s_RiskEntryPositionStop
{
	double Price = 0.0;  // nearest working stop, 0 if none
	double Quantity = 0.0;
};

// Finds the working stop order on the exit side of the position for the chart's
// symbol and account. Separate stops at the same price are added together.
s_RiskEntryPositionStop RiskEntry_GetPositionStop(SCStudyInterfaceRef sc, int PositionDirection, double AveragePrice)
{
	s_RiskEntryPositionStop Stop;
	const BuySellEnum ExitSide = (PositionDirection == DIRECTION_LONG) ? BSE_SELL : BSE_BUY;

	s_SCTradeOrder Order;
	for (int OrderIndex = 0; sc.GetOrderByIndex(OrderIndex, Order) != SCTRADING_ORDER_ERROR; ++OrderIndex)
	{
		if (!IsWorkingOrderStatus(Order.OrderStatusCode) || Order.BuySell != ExitSide)
			continue;

		if (Order.OrderTypeAsInt != SCT_ORDERTYPE_STOP && Order.OrderTypeAsInt != SCT_ORDERTYPE_STOP_LIMIT)
			continue;

		const double Quantity = Order.OrderQuantity - Order.FilledQuantity;

		if (Stop.Price == 0.0 || fabs(Order.Price1 - AveragePrice) < fabs(Stop.Price - AveragePrice) - sc.TickSize / 2)
		{
			Stop.Price = Order.Price1;
			Stop.Quantity = Quantity;
		}
		else if (sc.FormattedEvaluateUsingDoubles(Order.Price1, sc.BaseGraphValueFormat, EQUAL_OPERATOR, Stop.Price, sc.BaseGraphValueFormat))
			Stop.Quantity += Quantity;
	}

	return Stop;
}

/*==========================================================================*/
// The study's trading settings, put back when this goes out of scope, so Add 1 and
// Reduce 1 can change them for their one order.
struct s_RiskEntryTradingSettings
{
	SCStudyInterfaceRef sc;
	int ScaleIn, ScaleOut, AttachedOrders, GUIAttachedOrders, CancelOnEntry,
		MultipleEntries, EntryWithWorkingOrders, MaximumPosition, Reversals;

	explicit s_RiskEntryTradingSettings(SCStudyInterfaceRef Study)
		: sc(Study)
		, ScaleIn(Study.SupportTradingScaleIn)
		, ScaleOut(Study.SupportTradingScaleOut)
		, AttachedOrders(Study.SupportAttachedOrdersForTrading)
		, GUIAttachedOrders(Study.UseGUIAttachedOrderSetting)
		, CancelOnEntry(Study.CancelAllOrdersOnEntriesAndReversals)
		, MultipleEntries(Study.AllowMultipleEntriesInSameDirection)
		, EntryWithWorkingOrders(Study.AllowEntryWithWorkingOrders)
		, MaximumPosition(Study.MaximumPositionAllowed)
		, Reversals(Study.SupportReversals)
	{
	}

	~s_RiskEntryTradingSettings()
	{
		sc.SupportTradingScaleIn = ScaleIn;
		sc.SupportTradingScaleOut = ScaleOut;
		sc.SupportAttachedOrdersForTrading = AttachedOrders;
		sc.UseGUIAttachedOrderSetting = GUIAttachedOrders;
		sc.CancelAllOrdersOnEntriesAndReversals = CancelOnEntry;
		sc.AllowMultipleEntriesInSameDirection = MultipleEntries;
		sc.AllowEntryWithWorkingOrders = EntryWithWorkingOrders;
		sc.MaximumPositionAllowed = MaximumPosition;
		sc.SupportReversals = Reversals;
	}
};

/*==========================================================================*/
// The total of the working targets' remaining contracts.
int RiskEntry_GetTargetsTotal(SCStudyInterfaceRef sc, int PositionDirection)
{
	const BuySellEnum ExitSide = PositionDirection == DIRECTION_LONG ? BSE_SELL : BSE_BUY;
	int Total = 0;

	s_SCTradeOrder Order;
	for (int Index = 0; sc.GetOrderByIndex(Index, Order) != SCTRADING_ORDER_ERROR; ++Index)
	{
		if (IsWorkingOrderStatus(Order.OrderStatusCode) && Order.BuySell == ExitSide && Order.OrderTypeAsInt == SCT_ORDERTYPE_LIMIT)
			Total += static_cast<int>(Order.OrderQuantity - Order.FilledQuantity);
	}

	return Total;
}

/*==========================================================================*/
// Add 1: one contract at market on the position's side, sent on its own with no
// attached orders. When it fills, RiskEntry_GrowBracketAfterAdd adds it to the
// bracket. Sierra Chart's scale in isn't used: on some charts it put the Trade
// Window's attached orders on the add and rejected it. Needs a working stop.
// Returns true if the order was accepted.
bool RiskEntry_SubmitAdd(SCStudyInterfaceRef sc, int PositionDirection, const s_SCPositionData& PositionData)
{
	const int Quantity = static_cast<int>(fabs(PositionData.PositionQuantity));
	SCString Message;

	if (RiskEntry_GetPositionStop(sc, PositionDirection, PositionData.AveragePrice).Price == 0.0)
	{
		sc.AddMessageToLog("Risk Entry: Add 1 not sent. No working stop.", 1);
		return false;
	}

	int64_t& r_PendingAddOrderID = sc.GetPersistentInt64(PI64_PENDING_ADD_ORDER);
	if (r_PendingAddOrderID != 0)
	{
		sc.AddMessageToLog("Risk Entry: Add 1 not sent. The previous Add 1 hasn't filled yet.", 1);
		return false;
	}

	const int TargetsBefore = RiskEntry_GetTargetsTotal(sc, PositionDirection);

	const s_RiskEntryTradingSettings Restore(sc);
	sc.SupportTradingScaleIn = 0;
	sc.SupportTradingScaleOut = 0;
	sc.SupportAttachedOrdersForTrading = 0;
	sc.UseGUIAttachedOrderSetting = 0;
	sc.CancelAllOrdersOnEntriesAndReversals = 0;
	sc.AllowMultipleEntriesInSameDirection = 1;
	sc.AllowEntryWithWorkingOrders = 1;
	sc.SupportReversals = 0;
	sc.MaximumPositionAllowed = Quantity + 1;

	const bool IsLong = PositionDirection == DIRECTION_LONG;

	s_SCNewOrder NewOrder;
	NewOrder.OrderQuantity = 1;
	NewOrder.OrderType = SCT_ORDERTYPE_MARKET;
	NewOrder.TimeInForce = SCT_TIF_GOOD_TILL_CANCELED;
	NewOrder.TextTag = "Risk Entry Add";
	const int Result = static_cast<int>(IsLong ? sc.BuyEntry(NewOrder) : sc.SellEntry(NewOrder));

	if (Result > 0)
	{
		r_PendingAddOrderID = static_cast<int64_t>(NewOrder.InternalOrderID);
		sc.GetPersistentInt(PI_ADD_TARGETS_BEFORE) = TargetsBefore;
		Message.Format("Risk Entry: sent Add 1 %s: position %d to %d", IsLong ? "Buy" : "Sell", Quantity, Quantity + 1);
	}
	else
		Message.Format("Risk Entry: Add 1 order error. %s", sc.GetTradingErrorTextMessage(Result));

	sc.AddMessageToLog(Message, Result > 0 ? 0 : 1);
	return Result > 0;
}

/*==========================================================================*/
// Once the Add 1 order has filled, adds its contract to the bracket:
// - the target with the fewest contracts (the farthest from the entry on a tie)
//   gets 1 more, and
// - so does its stop (its own, or the common stop).
// The stop grows after the fill, so it is never bigger than the position. If the
// targets grew already (Sierra Chart scaled it in), nothing is changed. Called on
// every update.
void RiskEntry_GrowBracketAfterAdd(SCStudyInterfaceRef sc, int PositionDirection, const s_SCPositionData& PositionData)
{
	int64_t& r_PendingAddOrderID = sc.GetPersistentInt64(PI64_PENDING_ADD_ORDER);
	if (r_PendingAddOrderID == 0)
		return;

	s_SCTradeOrder AddOrder;
	if (sc.GetOrderByOrderID(static_cast<uint64_t>(r_PendingAddOrderID), AddOrder) == SCTRADING_ORDER_ERROR)
	{
		r_PendingAddOrderID = 0;
		return;
	}

	if (IsWorkingOrderStatus(AddOrder.OrderStatusCode))
		return;  // not filled yet

	r_PendingAddOrderID = 0;

	if (AddOrder.OrderStatusCode != SCT_OSC_FILLED)
	{
		sc.AddMessageToLog("Risk Entry: Add 1 order didn't fill, so the bracket wasn't changed.", 1);
		return;
	}

	if (PositionDirection == 0)
		return;

	const BuySellEnum ExitSide = PositionDirection == DIRECTION_LONG ? BSE_SELL : BSE_BUY;
	const double AveragePrice = PositionData.AveragePrice;

	// The working targets (limit orders) and stops on the exit side. The order
	// fields needed are kept, since Sierra Chart 2990+ orders can't be copied.
	struct s_BracketOrder
	{
		uint64_t ID = 0;
		uint64_t ParentID = 0;
		double Price = 0.0;
		double OrderQuantity = 0.0;
		double FilledQuantity = 0.0;

		void Set(const s_SCTradeOrder& Order)
		{
			ID = Order.InternalOrderID;
			ParentID = Order.ParentInternalOrderID;
			Price = Order.Price1;
			OrderQuantity = Order.OrderQuantity;
			FilledQuantity = Order.FilledQuantity;
		}
	};

	s_SCTradeOrder Order;
	s_BracketOrder Target;
	bool HasTarget = false;
	int TargetQuantity = 0;
	int TargetsTotal = 0;
	int NumStops = 0;
	for (int Index = 0; sc.GetOrderByIndex(Index, Order) != SCTRADING_ORDER_ERROR; ++Index)
	{
		if (!IsWorkingOrderStatus(Order.OrderStatusCode) || Order.BuySell != ExitSide)
			continue;

		if (Order.OrderTypeAsInt == SCT_ORDERTYPE_STOP || Order.OrderTypeAsInt == SCT_ORDERTYPE_STOP_LIMIT)
		{
			++NumStops;
			continue;
		}

		if (Order.OrderTypeAsInt != SCT_ORDERTYPE_LIMIT)
			continue;

		const int Remaining = static_cast<int>(Order.OrderQuantity - Order.FilledQuantity);
		TargetsTotal += Remaining;
		if (!HasTarget || Remaining < TargetQuantity
			|| (Remaining == TargetQuantity && fabs(Order.Price1 - AveragePrice) > fabs(Target.Price - AveragePrice)))
		{
			Target.Set(Order);
			TargetQuantity = Remaining;
			HasTarget = true;
		}
	}

	if (TargetsTotal > sc.GetPersistentInt(PI_ADD_TARGETS_BEFORE))
		return;  // Sierra Chart already scaled it in

	// The stop to grow: the only stop (a common stop), or the target's own stop,
	// which was placed with it and has the same parent order.
	s_BracketOrder Stop;
	bool HasStop = false;
	for (int Index = 0; sc.GetOrderByIndex(Index, Order) != SCTRADING_ORDER_ERROR; ++Index)
	{
		if (!IsWorkingOrderStatus(Order.OrderStatusCode) || Order.BuySell != ExitSide
			|| (Order.OrderTypeAsInt != SCT_ORDERTYPE_STOP && Order.OrderTypeAsInt != SCT_ORDERTYPE_STOP_LIMIT))
			continue;

		if (NumStops == 1 || (HasTarget && Order.ParentInternalOrderID != 0 && Order.ParentInternalOrderID == Target.ParentID))
		{
			Stop.Set(Order);
			HasStop = true;
			break;
		}
	}

	SCString Changes;
	if (HasTarget)
	{
		s_SCNewOrder Modification;
		Modification.InternalOrderID = Target.ID;
		Modification.Price1 = Target.Price;
		Modification.OrderQuantity = Target.OrderQuantity + 1;
		sc.ModifyOrder(Modification);
		Changes.Format("target %s x%d to x%d", sc.FormatGraphValue(Target.Price, sc.BaseGraphValueFormat).GetChars(), TargetQuantity, TargetQuantity + 1);
	}

	if (HasStop)
	{
		const int StopQuantity = static_cast<int>(Stop.OrderQuantity - Stop.FilledQuantity);
		const int NewStopQuantity = StopQuantity + 1;

		s_SCNewOrder Modification;
		Modification.InternalOrderID = Stop.ID;
		Modification.Price1 = Stop.Price;
		Modification.OrderQuantity = Stop.FilledQuantity + NewStopQuantity;
		sc.ModifyOrder(Modification);

		Changes.AppendFormat("%sstop x%d to x%d", Changes.IsEmpty() ? "" : ", ", StopQuantity, NewStopQuantity);
	}

	SCString Message;
	Message.Format("Risk Entry: Add 1 filled (%s)", Changes.IsEmpty() ? "no target or stop found" : Changes.GetChars());
	sc.AddMessageToLog(Message, Changes.IsEmpty() ? 1 : 0);
}

/*==========================================================================*/
// Reduce 1: takes one contract off the bracket, then closes it at market. Sierra
// Chart doesn't scale the bracket out for an order sent by a study, so the study
// changes it:
// - the target with the most contracts (the nearest one on a tie) loses 1, and
//   so does its own stop, or a common stop is set to the new position size. The
//   bracket changes first, so the stop is never bigger than the position. The
//   contract is then closed with an order submitted directly: Sierra Chart's exit
//   and entry calls both ignore it while the targets and stop cover the position
//   (the Trade Copier sends its exits the same way).
// - when every target has 1 contract, the nearest target is moved to the market
//   so it fills, like a target hit. Nothing is canceled: canceling one order of a
//   Stop All bracket cancels every stop.
// Needs at least 2 contracts: closing the last one is a flatten. Returns true if
// the order was accepted.
bool RiskEntry_SubmitReduce(SCStudyInterfaceRef sc, int PositionDirection, const s_SCPositionData& PositionData)
{
	const int Quantity = static_cast<int>(fabs(PositionData.PositionQuantity));
	const bool IsLong = PositionDirection == DIRECTION_LONG;
	const BuySellEnum ExitSide = IsLong ? BSE_SELL : BSE_BUY;
	SCString Message;

	if (Quantity < 2)
	{
		sc.AddMessageToLog("Risk Entry: Reduce 1 not sent. The position is 1 contract; flatten it instead.", 1);
		return false;
	}

	double Price = IsLong ? sc.Bid : sc.Ask;
	if (Price == 0.0)
		Price = sc.LastTradePrice;

	// The working targets (limit orders) and stops on the exit side. The order
	// fields needed are kept, since Sierra Chart 2990+ orders can't be copied.
	struct s_BracketOrder
	{
		uint64_t ID = 0;
		uint64_t ParentID = 0;
		double Price = 0.0;
		double OrderQuantity = 0.0;
		double FilledQuantity = 0.0;

		void Set(const s_SCTradeOrder& Order)
		{
			ID = Order.InternalOrderID;
			ParentID = Order.ParentInternalOrderID;
			Price = Order.Price1;
			OrderQuantity = Order.OrderQuantity;
			FilledQuantity = Order.FilledQuantity;
		}
	};

	s_SCTradeOrder Order;
	s_BracketOrder Target;
	bool HasTarget = false;
	int TargetQuantity = 0;
	int NumStops = 0;
	for (int Index = 0; sc.GetOrderByIndex(Index, Order) != SCTRADING_ORDER_ERROR; ++Index)
	{
		if (!IsWorkingOrderStatus(Order.OrderStatusCode) || Order.BuySell != ExitSide)
			continue;

		if (Order.OrderTypeAsInt == SCT_ORDERTYPE_STOP || Order.OrderTypeAsInt == SCT_ORDERTYPE_STOP_LIMIT)
		{
			++NumStops;
			continue;
		}

		if (Order.OrderTypeAsInt != SCT_ORDERTYPE_LIMIT)
			continue;

		const int Remaining = static_cast<int>(Order.OrderQuantity - Order.FilledQuantity);
		if (!HasTarget || Remaining > TargetQuantity
			|| (Remaining == TargetQuantity && fabs(Order.Price1 - Price) < fabs(Target.Price - Price)))
		{
			Target.Set(Order);
			TargetQuantity = Remaining;
			HasTarget = true;
		}
	}

	// The stop to shrink: the only stop (a common stop), or the target's own stop,
	// which was placed with it and has the same parent order.
	s_BracketOrder Stop;
	bool HasStop = false;
	for (int Index = 0; sc.GetOrderByIndex(Index, Order) != SCTRADING_ORDER_ERROR; ++Index)
	{
		if (!IsWorkingOrderStatus(Order.OrderStatusCode) || Order.BuySell != ExitSide
			|| (Order.OrderTypeAsInt != SCT_ORDERTYPE_STOP && Order.OrderTypeAsInt != SCT_ORDERTYPE_STOP_LIMIT))
			continue;

		if (NumStops == 1 || (HasTarget && Order.ParentInternalOrderID != 0 && Order.ParentInternalOrderID == Target.ParentID))
		{
			Stop.Set(Order);
			HasStop = true;
			break;
		}
	}
	const bool IsCommonStop = HasStop && NumStops == 1;

	// Every target has 1 contract: fill the nearest one now.
	if (HasTarget && TargetQuantity < 2)
	{
		s_SCNewOrder Modification;
		Modification.InternalOrderID = Target.ID;
		Modification.Price1 = sc.RoundToTickSize(Price);
		const int Result = sc.ModifyOrder(Modification);

		if (Result > 0)
			Message.Format("Risk Entry: sent Reduce 1: position %d to %d (target %s moved to the market, %s)", Quantity, Quantity - 1,
				sc.FormatGraphValue(Target.Price, sc.BaseGraphValueFormat).GetChars(), sc.FormatGraphValue(Modification.Price1, sc.BaseGraphValueFormat).GetChars());
		else
			Message.Format("Risk Entry: Reduce 1 error moving the target to the market. %s", sc.GetTradingErrorTextMessage(Result));

		sc.AddMessageToLog(Message, Result > 0 ? 0 : 1);
		return Result > 0;
	}

	SCString Changes;
	if (HasTarget)
	{
		s_SCNewOrder Modification;
		Modification.InternalOrderID = Target.ID;
		Modification.Price1 = Target.Price;
		Modification.OrderQuantity = Target.OrderQuantity - 1;
		sc.ModifyOrder(Modification);
		Changes.Format("target %s x%d to x%d", sc.FormatGraphValue(Target.Price, sc.BaseGraphValueFormat).GetChars(), TargetQuantity, TargetQuantity - 1);
	}

	if (HasStop)
	{
		const int StopQuantity = static_cast<int>(Stop.OrderQuantity - Stop.FilledQuantity);
		const int NewStopQuantity = IsCommonStop ? Quantity - 1 : StopQuantity - 1;

		if (NewStopQuantity >= 1 && NewStopQuantity != StopQuantity)
		{
			s_SCNewOrder Modification;
			Modification.InternalOrderID = Stop.ID;
			Modification.Price1 = Stop.Price;
			Modification.OrderQuantity = Stop.FilledQuantity + NewStopQuantity;
			sc.ModifyOrder(Modification);
		}

		Changes.AppendFormat("%sstop x%d to x%d", Changes.IsEmpty() ? "" : ", ", StopQuantity, max(NewStopQuantity, 1));
	}

	// The closing order on its own: no bracket of its own, and nothing else changed or canceled.
	const s_RiskEntryTradingSettings Restore(sc);
	sc.SupportTradingScaleIn = 0;
	sc.SupportTradingScaleOut = 0;
	sc.SupportAttachedOrdersForTrading = 0;
	sc.UseGUIAttachedOrderSetting = 0;
	sc.SupportReversals = 0;
	sc.CancelAllOrdersOnEntriesAndReversals = 0;

	s_SCNewOrder NewOrder;
	NewOrder.OrderQuantity = 1;
	NewOrder.OrderType = SCT_ORDERTYPE_MARKET;
	NewOrder.TimeInForce = SCT_TIF_GOOD_TILL_CANCELED;
	NewOrder.TextTag = "Risk Entry Reduce";
	NewOrder.Symbol = sc.GetTradeSymbol();
	NewOrder.TradeAccount = sc.SelectedTradeAccount;
	const int Result = sc.InternalSubmitOrder(NewOrder, sc.ArraySize - 1, ExitSide);

	if (Result > 0)
		Message.Format("Risk Entry: sent Reduce 1 %s: position %d to %d (%s)", IsLong ? "Sell" : "Buy", Quantity, Quantity - 1,
			Changes.IsEmpty() ? "no target or stop found" : Changes.GetChars());
	else
		Message.Format("Risk Entry: Reduce 1 order error, after changing the bracket (%s). %s",
			Changes.IsEmpty() ? "nothing" : Changes.GetChars(), sc.GetTradingErrorTextMessage(Result));

	sc.AddMessageToLog(Message, Result > 0 ? 0 : 1);
	return Result > 0;
}

/*==========================================================================*/
// Status text for an open position: side, size, average price, stop and open P/L,
// with the stop and P/L also given as R multiples of the entry risk.
SCString RiskEntry_DescribePosition(SCStudyInterfaceRef sc, const s_SCPositionData& PositionData, int PositionDirection, const s_RiskEntryPositionStop& Stop, double OneRDistance)
{
	const double Quantity = fabs(PositionData.PositionQuantity);
	const double AveragePrice = PositionData.AveragePrice;

	SCString Text;
	Text.Format("Position: %s %g @ %s\n"
		, PositionDirection == DIRECTION_LONG ? "LONG" : "SHORT"
		, Quantity
		, sc.FormatGraphValue(AveragePrice, sc.BaseGraphValueFormat).GetChars());

	SCString Line;

	if (Stop.Price != 0.0)
	{
		const double StopDistance = (AveragePrice - Stop.Price) * PositionDirection;
		const double RiskNow = StopDistance / sc.TickSize * sc.CurrencyValuePerTick * Stop.Quantity;

		Line.Format("Stop %s x%g  Risk $%.2f"
			, sc.FormatGraphValue(Stop.Price, sc.BaseGraphValueFormat).GetChars()
			, Stop.Quantity
			, RiskNow);
		Text += Line;

		if (OneRDistance > 0.0)
		{
			Line.Format(" (%.1fR)", -StopDistance / OneRDistance);
			Text += Line;
		}
	}
	else
		Text += "No working stop";

	Line.Format("\nOpen P/L $%.2f", PositionData.OpenProfitLoss);
	Text += Line;

	if (OneRDistance > 0.0 && Quantity > 0.0)
	{
		const double OneRDollars = OneRDistance / sc.TickSize * sc.CurrencyValuePerTick * Quantity;
		Line.Format(" (%+.2fR)", PositionData.OpenProfitLoss / OneRDollars);
		Text += Line;
	}

	return Text;
}

/*==========================================================================*/
// Hotkeys. Each key input is a list: Off, A to Z, F1 to F12.
const char* const RISKENTRY_KEY_LIST = "Off;A;B;C;D;E;F;G;H;I;J;K;L;M;N;O;P;Q;R;S;T;U;V;W;X;Y;Z;F1;F2;F3;F4;F5;F6;F7;F8;F9;F10;F11;F12";

// List index of a letter, for the defaults.
int RiskEntry_KeyIndex(char Letter)
{
	return Letter - 'A' + 1;
}

// Windows virtual key code for a key list index, or 0 for Off.
int RiskEntry_KeyCode(int ListIndex)
{
	if (ListIndex >= 1 && ListIndex <= 26)
		return 'A' + ListIndex - 1;

	if (ListIndex >= 27 && ListIndex <= 38)
		return 0x70 + ListIndex - 27;  // VK_F1 to VK_F12

	return 0;
}

enum HotkeyModifierEnum : int
{
	// Same order as the Hotkey Modifier list.
	MODIFIER_CTRL = 0,
	MODIFIER_SHIFT = 1,
	MODIFIER_ALT = 2,
	MODIFIER_CTRL_SHIFT = 3,
	MODIFIER_CTRL_ALT = 4,
	MODIFIER_ALT_SHIFT = 5,
	MODIFIER_NONE = 6,
};

// Whether a modifier key is down. Sierra sends Ctrl and Shift as key events of their own
// and reports them as up on the letter's event, so Windows is asked for the key state of
// the keystroke being handled (GetKeyState, not the live keyboard).
bool RiskEntry_IsKeyDown(int VirtualKey)
{
	return (GetKeyState(VirtualKey) & 0x8000) != 0;
}

// True if exactly the chosen modifier keys are held.
bool RiskEntry_ModifierMatches(SCStudyInterfaceRef sc, int Modifier)
{
	const bool Ctrl = sc.IsKeyPressed_Control != 0 || RiskEntry_IsKeyDown(VK_CONTROL);
	const bool Shift = sc.IsKeyPressed_Shift != 0 || RiskEntry_IsKeyDown(VK_SHIFT);
	const bool Alt = sc.IsKeyPressed_Alt != 0 || RiskEntry_IsKeyDown(VK_MENU);

	switch (Modifier)
	{
	case MODIFIER_CTRL_SHIFT: return Ctrl && Shift && !Alt;
	case MODIFIER_CTRL_ALT: return Ctrl && Alt && !Shift;
	case MODIFIER_ALT_SHIFT: return Alt && Shift && !Ctrl;
	case MODIFIER_CTRL: return Ctrl && !Shift && !Alt;
	case MODIFIER_SHIFT: return Shift && !Ctrl && !Alt;
	case MODIFIER_ALT: return Alt && !Ctrl && !Shift;
	default: return !Ctrl && !Shift && !Alt;
	}
}

/*==========================================================================*/
SCSFExport scsf_RiskEntry(SCStudyInterfaceRef sc)
{
	SCSubgraphRef Subgraph_LongStop = sc.Subgraph[0];
	SCSubgraphRef Subgraph_ShortStop = sc.Subgraph[1];
	SCSubgraphRef Subgraph_StatusText = sc.Subgraph[2];

	SCInputRef Input_Enabled = sc.Input[INPUT_ENABLED];
	SCInputRef Input_RiskAmount = sc.Input[INPUT_RISK_AMOUNT];
	SCInputRef Input_CommissionPerContract = sc.Input[INPUT_COMMISSION];
	SCInputRef Input_SwingStrength = sc.Input[INPUT_SWING_STRENGTH];
	SCInputRef Input_MaxBarsBack = sc.Input[INPUT_MAX_BARS_BACK];
	SCInputRef Input_StopOffsetInTicks = sc.Input[INPUT_STOP_OFFSET];
	SCInputRef Input_MinimumStopDistanceInTicks = sc.Input[INPUT_MIN_SWING_DISTANCE];
	SCInputRef Input_MaximumQuantity = sc.Input[INPUT_MAX_QUANTITY];
	SCInputRef Input_Target1RMultiple = sc.Input[INPUT_TARGET1_R];
	SCInputRef Input_Target2RMultiple = sc.Input[INPUT_TARGET2_R];
	SCInputRef Input_Target3RMultiple = sc.Input[INPUT_TARGET3_R];
	SCInputRef Input_Target1Percent = sc.Input[INPUT_TARGET1_PERCENT];
	SCInputRef Input_Target2Percent = sc.Input[INPUT_TARGET2_PERCENT];
	SCInputRef Input_AllowEntryWithPosition = sc.Input[INPUT_ALLOW_ENTRY_WITH_POSITION];
	SCInputRef Input_TextHorizontalPosition = sc.Input[INPUT_TEXT_HORIZONTAL];
	SCInputRef Input_TextVerticalPosition = sc.Input[INPUT_TEXT_VERTICAL];
	SCInputRef Input_NumberOfBarsForLines = sc.Input[INPUT_FIXED_LINE_BARS];
	SCInputRef Input_UseDraggableStopLines = sc.Input[INPUT_DRAGGABLE_LINES];
	SCInputRef Input_ResetStopLinesAfterEntry = sc.Input[INPUT_RESET_AFTER_ENTRY];
	SCInputRef Input_Target4RMultiple = sc.Input[INPUT_TARGET4_R];
	SCInputRef Input_Target3Percent = sc.Input[INPUT_TARGET3_PERCENT];
	SCInputRef Input_UseCommonStop = sc.Input[INPUT_COMMON_STOP];
	SCInputRef Input_TextOnRightSide = sc.Input[INPUT_TEXT_RIGHT_SIDE];
	SCInputRef Input_UseFallbackStop = sc.Input[INPUT_FALLBACK_STOP];
	SCInputRef Input_FallbackLookback = sc.Input[INPUT_FALLBACK_BARS];
	SCInputRef Input_HotkeyModifier = sc.Input[INPUT_HOTKEY_MODIFIER];
	SCInputRef Input_KeyToggle = sc.Input[INPUT_KEY_TOGGLE];
	SCInputRef Input_KeyExecute = sc.Input[INPUT_KEY_EXECUTE];
	SCInputRef Input_KeyHalfSize = sc.Input[INPUT_KEY_HALF_SIZE];
	SCInputRef Input_KeyAdd = sc.Input[INPUT_KEY_ADD];
	SCInputRef Input_KeyReset = sc.Input[INPUT_KEY_RESET];
	SCInputRef Input_KeyReduce = sc.Input[INPUT_KEY_REDUCE];

	if (sc.SetDefaults)
	{
		sc.GraphName = "Risk Entry";
		sc.StudyDescription = "Market entry sized to a dollar risk, with the stop beyond the previous swing and up to 4 OCO limit targets. Hotkeys (set in the inputs) change direction, execute, execute at half size, add or reduce 1 contract using existing brackets, and reset the stop line, on the chart that has focus.";

		sc.AutoLoop = 0;
		sc.GraphRegion = 0;
		sc.CalculationPrecedence = LOW_PREC_LEVEL;
		sc.UpdateAlways = 1;

		Subgraph_LongStop.Name = "Long Stop (Swing Low)";
		Subgraph_LongStop.DrawStyle = DRAWSTYLE_LINE;
		Subgraph_LongStop.PrimaryColor = RGB(255, 80, 80);
		Subgraph_LongStop.LineStyle = LINESTYLE_DASH;
		Subgraph_LongStop.LineLabel = LL_DISPLAY_VALUE | LL_VALUE_ALIGN_VALUES_SCALE | LL_VALUE_ALIGN_CENTER | LL_DISPLAY_NAME | LL_NAME_ALIGN_LEFT_EDGE | LL_NAME_ALIGN_BELOW;
		Subgraph_LongStop.DrawZeros = false;
		Subgraph_LongStop.DisplayNameValueInWindowsFlags = 0;
		Subgraph_LongStop.DisplayNameValueInDataLine = 0;

		Subgraph_ShortStop.Name = "Short Stop (Swing High)";
		Subgraph_ShortStop.DrawStyle = DRAWSTYLE_LINE;
		Subgraph_ShortStop.PrimaryColor = RGB(255, 160, 0);
		Subgraph_ShortStop.LineStyle = LINESTYLE_DASH;
		Subgraph_ShortStop.LineLabel = LL_DISPLAY_VALUE | LL_VALUE_ALIGN_VALUES_SCALE | LL_VALUE_ALIGN_CENTER | LL_DISPLAY_NAME | LL_NAME_ALIGN_LEFT_EDGE | LL_NAME_ALIGN_ABOVE;
		Subgraph_ShortStop.DrawZeros = false;
		Subgraph_ShortStop.DisplayNameValueInWindowsFlags = 0;
		Subgraph_ShortStop.DisplayNameValueInDataLine = 0;

		Subgraph_StatusText.Name = "Status Text";
		Subgraph_StatusText.DrawStyle = DRAWSTYLE_CUSTOM_TEXT;
		Subgraph_StatusText.PrimaryColor = RGB(170, 186, 208);  // soft blue-gray, close to the price scale text on a dark chart
		Subgraph_StatusText.LineWidth = 10;
		Subgraph_StatusText.DisplayNameValueInWindowsFlags = 0;
		Subgraph_StatusText.DisplayNameValueInDataLine = 0;

		Input_Enabled.Name = "Enabled";
		Input_Enabled.SetYesNo(true);

		Input_RiskAmount.Name = "Risk Amount ($)";
		Input_RiskAmount.SetFloat(350.0f);
		Input_RiskAmount.SetFloatLimits(0.01f, FLT_MAX);

		Input_CommissionPerContract.Name = "Commission per Contract, Round Trip ($)";
		Input_CommissionPerContract.SetFloat(0.0f);
		Input_CommissionPerContract.SetFloatLimits(0.0f, FLT_MAX);

		Input_SwingStrength.Name = "Swing Strength (Bars Each Side)";
		Input_SwingStrength.SetInt(1);
		Input_SwingStrength.SetIntLimits(1, 50);

		Input_MaxBarsBack.Name = "Maximum Bars to Search Back for Swing";
		Input_MaxBarsBack.SetInt(4);
		Input_MaxBarsBack.SetIntLimits(2, 5000);

		Input_StopOffsetInTicks.Name = "Stop Offset Beyond Swing (Ticks)";
		Input_StopOffsetInTicks.SetInt(1);
		Input_StopOffsetInTicks.SetIntLimits(0, 1000);

		Input_MinimumStopDistanceInTicks.Name = "Minimum Swing Distance From Price (Ticks)";
		Input_MinimumStopDistanceInTicks.SetInt(2);
		Input_MinimumStopDistanceInTicks.SetIntLimits(0, 1000);

		Input_MaximumQuantity.Name = "Maximum Quantity";
		Input_MaximumQuantity.SetInt(10);
		Input_MaximumQuantity.SetIntLimits(1, 1000000);

		Input_Target1RMultiple.Name = "Target 1 (R Multiple)";
		Input_Target1RMultiple.SetFloat(2.0f);
		Input_Target1RMultiple.SetFloatLimits(0.1f, 100.0f);

		Input_Target2RMultiple.Name = "Target 2 (R Multiple)";
		Input_Target2RMultiple.SetFloat(4.0f);
		Input_Target2RMultiple.SetFloatLimits(0.1f, 100.0f);

		Input_Target3RMultiple.Name = "Target 3 (R Multiple)";
		Input_Target3RMultiple.SetFloat(6.0f);
		Input_Target3RMultiple.SetFloatLimits(0.1f, 100.0f);

		Input_Target4RMultiple.Name = "Target 4 (R Multiple)";
		Input_Target4RMultiple.SetFloat(8.0f);
		Input_Target4RMultiple.SetFloatLimits(0.1f, 100.0f);

		Input_Target1Percent.Name = "Target 1 % of Quantity";
		Input_Target1Percent.SetInt(25);
		Input_Target1Percent.SetIntLimits(0, 100);

		Input_Target2Percent.Name = "Target 2 % of Quantity";
		Input_Target2Percent.SetInt(25);
		Input_Target2Percent.SetIntLimits(0, 100);

		Input_Target3Percent.Name = "Target 3 % of Quantity (Target 4 gets the rest)";
		Input_Target3Percent.SetInt(25);
		Input_Target3Percent.SetIntLimits(0, 100);

		Input_UseCommonStop.Name = "Use One Common Stop for All Contracts";
		Input_UseCommonStop.SetYesNo(true);

		Input_AllowEntryWithPosition.Name = "Allow Entry When Position or Orders Exist";
		Input_AllowEntryWithPosition.SetYesNo(false);

		Input_TextHorizontalPosition.Name.Format("Text - Horizontal Position From Edge (1-%d)", static_cast<int>(CHART_DRAWING_MAX_HORIZONTAL_AXIS_RELATIVE_POSITION));
		Input_TextHorizontalPosition.SetInt(5);
		Input_TextHorizontalPosition.SetIntLimits(1, static_cast<int>(CHART_DRAWING_MAX_HORIZONTAL_AXIS_RELATIVE_POSITION));

		Input_TextVerticalPosition.Name.Format("Text - Vertical Position From Bottom (1-%d)", static_cast<int>(CHART_DRAWING_MAX_VERTICAL_AXIS_RELATIVE_POSITION));
		Input_TextVerticalPosition.SetInt(95);
		Input_TextVerticalPosition.SetIntLimits(1, static_cast<int>(CHART_DRAWING_MAX_VERTICAL_AXIS_RELATIVE_POSITION));

		Input_NumberOfBarsForLines.Name = "Number of Bars to Draw Stop Lines (Fixed Lines Only)";
		Input_NumberOfBarsForLines.SetInt(20);
		Input_NumberOfBarsForLines.SetIntLimits(1, 1000);

		Input_UseDraggableStopLines.Name = "Use Draggable Stop Lines";
		Input_UseDraggableStopLines.SetYesNo(true);

		Input_ResetStopLinesAfterEntry.Name = "Reset Stop Line to Swing After Entry";
		Input_ResetStopLinesAfterEntry.SetYesNo(true);

		Input_UseFallbackStop.Name = "If No Swing Found, Use Lowest Low / Highest High";
		Input_UseFallbackStop.SetYesNo(true);

		Input_FallbackLookback.Name = "Bars for Lowest Low / Highest High";
		Input_FallbackLookback.SetInt(1);
		Input_FallbackLookback.SetIntLimits(1, 5000);

		Input_TextOnRightSide.Name = "Text - Show on Right Side";
		Input_TextOnRightSide.SetYesNo(true);

		Input_HotkeyModifier.Name = "Hotkey Modifier";
		Input_HotkeyModifier.SetCustomInputStrings("Ctrl;Shift;Alt;Ctrl+Shift;Ctrl+Alt;Alt+Shift;None");
		Input_HotkeyModifier.SetCustomInputIndex(MODIFIER_CTRL_SHIFT);

		Input_KeyToggle.Name = "Key: Change Direction";
		Input_KeyToggle.SetCustomInputStrings(RISKENTRY_KEY_LIST);
		Input_KeyToggle.SetCustomInputIndex(RiskEntry_KeyIndex('J'));

		Input_KeyExecute.Name = "Key: Execute";
		Input_KeyExecute.SetCustomInputStrings(RISKENTRY_KEY_LIST);
		Input_KeyExecute.SetCustomInputIndex(RiskEntry_KeyIndex('E'));

		Input_KeyHalfSize.Name = "Key: Execute 0.5X";
		Input_KeyHalfSize.SetCustomInputStrings(RISKENTRY_KEY_LIST);
		Input_KeyHalfSize.SetCustomInputIndex(RiskEntry_KeyIndex('X'));

		Input_KeyAdd.Name = "Key: Add 1 (in a position)";
		Input_KeyAdd.SetCustomInputStrings(RISKENTRY_KEY_LIST);
		Input_KeyAdd.SetCustomInputIndex(RiskEntry_KeyIndex('K'));

		Input_KeyReduce.Name = "Key: Reduce 1 (in a position)";
		Input_KeyReduce.SetCustomInputStrings(RISKENTRY_KEY_LIST);
		Input_KeyReduce.SetCustomInputIndex(RiskEntry_KeyIndex('M'));

		Input_KeyReset.Name = "Key: Default Stop (reset the stop line to the swing)";
		Input_KeyReset.SetCustomInputStrings(RISKENTRY_KEY_LIST);
		Input_KeyReset.SetCustomInputIndex(RiskEntry_KeyIndex('R'));

		// Section headings. Sierra has no separator input, so each heading is a list input with one blank choice.
		SCInputRef Input_HeadingGeneral = sc.Input[INPUT_HEADING_GENERAL];
		SCInputRef Input_HeadingRisk = sc.Input[INPUT_HEADING_RISK];
		SCInputRef Input_HeadingStop = sc.Input[INPUT_HEADING_STOP];
		SCInputRef Input_HeadingTargets = sc.Input[INPUT_HEADING_TARGETS];
		SCInputRef Input_HeadingHotkeys = sc.Input[INPUT_HEADING_HOTKEYS];
		SCInputRef Input_HeadingDisplay = sc.Input[INPUT_HEADING_DISPLAY];

		Input_HeadingGeneral.Name = "===== General =====";
		Input_HeadingRisk.Name = "===== Risk and Size =====";
		Input_HeadingStop.Name = "===== Stop =====";
		Input_HeadingTargets.Name = "===== Targets =====";
		Input_HeadingHotkeys.Name = "===== Hotkeys =====";
		Input_HeadingDisplay.Name = "===== Display =====";

		for (int Index = INPUT_HEADING_GENERAL; Index <= INPUT_HEADING_DISPLAY; ++Index)
		{
			sc.Input[Index].SetCustomInputStrings(" ");
			sc.Input[Index].SetCustomInputIndex(0);
		}

		// Input numbers stay fixed so saved settings carry over; DisplayOrder sets the order shown.
		int DisplayOrder = 1;

		Input_HeadingGeneral.DisplayOrder = DisplayOrder++;
		Input_Enabled.DisplayOrder = DisplayOrder++;
		Input_AllowEntryWithPosition.DisplayOrder = DisplayOrder++;

		Input_HeadingRisk.DisplayOrder = DisplayOrder++;
		Input_RiskAmount.DisplayOrder = DisplayOrder++;
		Input_CommissionPerContract.DisplayOrder = DisplayOrder++;
		Input_MaximumQuantity.DisplayOrder = DisplayOrder++;

		Input_HeadingStop.DisplayOrder = DisplayOrder++;
		Input_SwingStrength.DisplayOrder = DisplayOrder++;
		Input_MaxBarsBack.DisplayOrder = DisplayOrder++;
		Input_MinimumStopDistanceInTicks.DisplayOrder = DisplayOrder++;
		Input_StopOffsetInTicks.DisplayOrder = DisplayOrder++;
		Input_UseFallbackStop.DisplayOrder = DisplayOrder++;
		Input_FallbackLookback.DisplayOrder = DisplayOrder++;
		Input_UseCommonStop.DisplayOrder = DisplayOrder++;
		Input_UseDraggableStopLines.DisplayOrder = DisplayOrder++;
		Input_ResetStopLinesAfterEntry.DisplayOrder = DisplayOrder++;

		Input_HeadingTargets.DisplayOrder = DisplayOrder++;
		Input_Target1RMultiple.DisplayOrder = DisplayOrder++;
		Input_Target2RMultiple.DisplayOrder = DisplayOrder++;
		Input_Target3RMultiple.DisplayOrder = DisplayOrder++;
		Input_Target4RMultiple.DisplayOrder = DisplayOrder++;
		Input_Target1Percent.DisplayOrder = DisplayOrder++;
		Input_Target2Percent.DisplayOrder = DisplayOrder++;
		Input_Target3Percent.DisplayOrder = DisplayOrder++;

		Input_HeadingHotkeys.DisplayOrder = DisplayOrder++;
		Input_HotkeyModifier.DisplayOrder = DisplayOrder++;
		Input_KeyToggle.DisplayOrder = DisplayOrder++;
		Input_KeyExecute.DisplayOrder = DisplayOrder++;
		Input_KeyHalfSize.DisplayOrder = DisplayOrder++;
		Input_KeyAdd.DisplayOrder = DisplayOrder++;
		Input_KeyReduce.DisplayOrder = DisplayOrder++;
		Input_KeyReset.DisplayOrder = DisplayOrder++;

		Input_HeadingDisplay.DisplayOrder = DisplayOrder++;
		Input_TextOnRightSide.DisplayOrder = DisplayOrder++;
		Input_TextHorizontalPosition.DisplayOrder = DisplayOrder++;
		Input_TextVerticalPosition.DisplayOrder = DisplayOrder++;
		Input_NumberOfBarsForLines.DisplayOrder = DisplayOrder++;

		// Attached orders are defined on the order itself, so the Trade Window's are not used.
		sc.SupportAttachedOrdersForTrading = false;
		sc.UseGUIAttachedOrderSetting = false;
		sc.AllowMultipleEntriesInSameDirection = false;
		sc.SupportReversals = false;
		sc.AllowOppositeEntryWithOpposingPositionOrOrders = false;
		sc.CancelAllOrdersOnEntriesAndReversals = false;
		sc.AllowEntryWithWorkingOrders = false;
		sc.CancelAllWorkingOrdersOnExit = false;
		sc.AllowOnlyOneTradePerBar = false;
		sc.MaintainTradeStatisticsAndTradesData = true;
		sc.SendOrdersToTradeService = false;
		sc.ReceiveKeyboardKeyEvents = 1;
		sc.SupportKeyboardModifierStates = 1;  // without this, Ctrl / Shift / Alt always read as up

		return;
	}

	const bool UseDraggableStopLines = Input_UseDraggableStopLines.GetYesNo();

	// Remove the stop lines when the study is removed, hidden or switched to fixed lines,
	// and the status text when it is removed or hidden.
	if (sc.LastCallToFunction || sc.HideStudy || !UseDraggableStopLines)
	{
		RiskEntry_DeleteStopLine(sc, DIRECTION_LONG);
		RiskEntry_DeleteStopLine(sc, DIRECTION_SHORT);
	}

	if (sc.LastCallToFunction || sc.HideStudy)
		RiskEntry_DeleteStatusText(sc);

	if (sc.LastCallToFunction)
		return;

	// Set here too so a study added before the hotkeys existed starts receiving keys.
	sc.ReceiveKeyboardKeyEvents = 1;
	sc.SupportKeyboardModifierStates = 1;

	// Run as soon as an order or position changes, for the trade symbol too when it
	// differs from the chart symbol, so Add 1's contract goes onto the bracket the
	// moment it fills instead of at the next chart update.
	sc.ReceiveNotificationsForChangesToOrdersPositionsForAnySymbol = 1;

	// Selected side. Persistent variables start at 0 when the study or Chartbook loads, which means Long.
	int& r_SelectedDirection = sc.GetPersistentInt(PI_SELECTED_DIRECTION);
	if (r_SelectedDirection != DIRECTION_SHORT)
		r_SelectedDirection = DIRECTION_LONG;

	bool DirectionChanged = false;

	if (sc.IsFullRecalculation)
	{
		// The stop lines carry their own price labels, so keep the subgraph values out of the
		// Region Data Line and Values windows. Set here too so a study already on a chart picks it up.
		Subgraph_LongStop.DisplayNameValueInWindowsFlags = 0;
		Subgraph_LongStop.DisplayNameValueInDataLine = 0;
		Subgraph_ShortStop.DisplayNameValueInWindowsFlags = 0;
		Subgraph_ShortStop.DisplayNameValueInDataLine = 0;
	}

	// These follow the inputs so a change in Allow Entry takes effect without re-adding the study.
	sc.AllowEntryWithWorkingOrders = Input_AllowEntryWithPosition.GetYesNo();
	sc.AllowMultipleEntriesInSameDirection = Input_AllowEntryWithPosition.GetYesNo();
	sc.SendOrdersToTradeService = !sc.GlobalTradeSimulationIsOn;

	// Hotkeys. Sierra sends key events only to the chart that has focus.
	bool ExecuteRequested = false;
	int StopMultiplier = 1;  // 2 for Execute 0.5X
	bool AddRequested = false;
	bool ReduceRequested = false;
	bool ResetStopLine = false;

	const int KeyCode = sc.KeyboardKeyEventCode;

	const bool IsHotkey = KeyCode != 0 && !sc.IsFullRecalculation && RiskEntry_ModifierMatches(sc, Input_HotkeyModifier.GetIndex())
		&& (KeyCode == RiskEntry_KeyCode(Input_KeyToggle.GetIndex())
			|| KeyCode == RiskEntry_KeyCode(Input_KeyExecute.GetIndex())
			|| KeyCode == RiskEntry_KeyCode(Input_KeyHalfSize.GetIndex())
			|| KeyCode == RiskEntry_KeyCode(Input_KeyAdd.GetIndex())
			|| KeyCode == RiskEntry_KeyCode(Input_KeyReduce.GetIndex())
			|| KeyCode == RiskEntry_KeyCode(Input_KeyReset.GetIndex()));

	// Hiding the study turns its hotkeys off. A press says so in the Message Log,
	// once a second at most, so a held key doesn't fill it.
	if (IsHotkey && sc.HideStudy)
	{
		double& r_LastIgnoredLogTime = sc.GetPersistentDouble(PD_LAST_IGNORED_LOG_TIME);
		const double Now = sc.CurrentSystemDateTimeMS.GetAsDouble();
		if (Now - r_LastIgnoredLogTime >= 1.0 / SECONDS_PER_DAY)
		{
			sc.AddMessageToLog("Risk Entry: hotkey ignored, the study is hidden. Show it to use the hotkeys.", 0);
			r_LastIgnoredLogTime = Now;
		}
	}
	else if (IsHotkey)
	{
		if (KeyCode == RiskEntry_KeyCode(Input_KeyToggle.GetIndex()))
		{
			r_SelectedDirection = -r_SelectedDirection;
			DirectionChanged = true;
		}
		else if (KeyCode == RiskEntry_KeyCode(Input_KeyExecute.GetIndex()))
			ExecuteRequested = true;
		else if (KeyCode == RiskEntry_KeyCode(Input_KeyHalfSize.GetIndex()))
		{
			ExecuteRequested = true;
			StopMultiplier = 2;
		}
		else if (KeyCode == RiskEntry_KeyCode(Input_KeyAdd.GetIndex()))
			AddRequested = true;
		else if (KeyCode == RiskEntry_KeyCode(Input_KeyReduce.GetIndex()))
			ReduceRequested = true;
		else if (UseDraggableStopLines && KeyCode == RiskEntry_KeyCode(Input_KeyReset.GetIndex()))
			ResetStopLine = true;
	}

	// A held key repeats. Order keys within 1 second of the last one are ignored, so
	// holding Execute down a moment too long can't send a second order.
	if (ExecuteRequested || AddRequested || ReduceRequested)
	{
		double& r_LastOrderKeyTime = sc.GetPersistentDouble(PD_LAST_ORDER_KEY_TIME);
		const double Now = sc.CurrentSystemDateTimeMS.GetAsDouble();

		if (Now - r_LastOrderKeyTime < 1.0 / SECONDS_PER_DAY)
		{
			double& r_LastIgnoredLogTime = sc.GetPersistentDouble(PD_LAST_IGNORED_LOG_TIME);
			if (Now - r_LastIgnoredLogTime >= 1.0 / SECONDS_PER_DAY)
			{
				sc.AddMessageToLog("Risk Entry: order hotkey ignored, less than 1 second after the last one.", 0);
				r_LastIgnoredLogTime = Now;
			}

			ExecuteRequested = false;
			AddRequested = false;
			ReduceRequested = false;
		}
		else
			r_LastOrderKeyTime = Now;
	}

	const int Direction = r_SelectedDirection;
	const int OtherDirection = -Direction;
	const bool IsLong = Direction == DIRECTION_LONG;

	// Open position on the chart's symbol and account.
	s_SCPositionData PositionData;
	sc.GetTradePosition(PositionData);

	const int PositionDirection = PositionData.PositionQuantity > 0 ? DIRECTION_LONG : (PositionData.PositionQuantity < 0 ? DIRECTION_SHORT : 0);
	const bool InPosition = PositionDirection != 0;

	// The entry stop is kept until the position goes flat, then forgotten.
	int& r_WasInPosition = sc.GetPersistentInt(PI_WAS_IN_POSITION);
	const bool PositionStateChanged = (r_WasInPosition != 0) != InPosition;

	// Also forgotten when flat with no working orders, so an entry that was rejected or
	// cancelled doesn't set 1R for a later trade entered some other way.
	if (!InPosition && (r_WasInPosition || !PositionData.WorkingOrdersExist))
	{
		sc.GetPersistentDouble(PD_ENTRY_STOP) = 0.0;
		sc.GetPersistentInt(PI_ENTRY_DIRECTION) = 0;
	}

	r_WasInPosition = InPosition;

	// Only the selected side's stop line is shown, and none while in a position.
	RiskEntry_DeleteStopLine(sc, OtherDirection);

	if (InPosition)
		RiskEntry_DeleteStopLine(sc, Direction);

	if (sc.ArraySize == 0)
		return;

	// Read where the user has dragged the stop line (0 = following the swing).
	double ManualStop = UseDraggableStopLines ? RiskEntry_ReadStopLine(sc, Direction) : 0.0;

	if (InPosition)
		RiskEntry_GrowBracketAfterAdd(sc, PositionDirection, PositionData);
	else
		sc.GetPersistentInt64(PI64_PENDING_ADD_ORDER) = 0;

	if (AddRequested)
	{
		if (!Input_Enabled.GetYesNo())
			sc.AddMessageToLog("Risk Entry: study is not enabled.", 1);
		else if (!InPosition)
			sc.AddMessageToLog("Risk Entry: Add 1 needs an open position.", 1);
		else if (RiskEntry_SubmitAdd(sc, PositionDirection, PositionData))
			RiskEntry_GrowBracketAfterAdd(sc, PositionDirection, PositionData);  // a fill that came back at once goes onto the bracket now
	}

	if (ReduceRequested)
	{
		if (!Input_Enabled.GetYesNo())
			sc.AddMessageToLog("Risk Entry: study is not enabled.", 1);
		else if (!InPosition)
			sc.AddMessageToLog("Risk Entry: Reduce 1 needs an open position.", 1);
		else
			RiskEntry_SubmitReduce(sc, PositionDirection, PositionData);
	}

	// Execute uses the stop the line is showing, so a pivot that confirms at the
	// moment of the press can't move the stop (and the size) away from what you saw.
	double ExecuteStop = ManualStop;
	if (ExecuteRequested && UseDraggableStopLines && ExecuteStop == 0.0)
	{
		const s_StopLineState LineState = RiskEntry_GetStopLineState(sc, Direction);
		if (LineState.r_LineNumber != 0)
			ExecuteStop = LineState.r_LastSetPrice;
	}

	if (ExecuteRequested)
	{
		if (!Input_Enabled.GetYesNo())
			sc.AddMessageToLog("Risk Entry: study is not enabled.", 1);
		else if (RiskEntry_SubmitEntry(sc, Direction, ExecuteStop, ManualStop != 0.0, StopMultiplier))
			ResetStopLine = UseDraggableStopLines && Input_ResetStopLinesAfterEntry.GetYesNo();
	}

	if (ResetStopLine)
	{
		RiskEntry_GetStopLineState(sc, Direction).r_IsManual = 0;
		ManualStop = 0.0;
	}

	// Live preview: stop line and the size Execute would send. Not needed while in a position.
	const s_RiskEntryPlan Plan = InPosition ? s_RiskEntryPlan() : RiskEntry_BuildPlan(sc, Direction, ManualStop, true);

	if (UseDraggableStopLines && !sc.HideStudy && !InPosition)
		RiskEntry_UpdateStopLine(sc, Direction, Plan);

	// Fixed subgraph lines are only drawn when draggable lines are turned off.
	SCSubgraphRef Subgraph_SelectedStop = IsLong ? Subgraph_LongStop : Subgraph_ShortStop;
	SCSubgraphRef Subgraph_OtherStop = IsLong ? Subgraph_ShortStop : Subgraph_LongStop;

	const int FirstLineIndex = max(0, sc.ArraySize - Input_NumberOfBarsForLines.GetInt());

	// A toggle can leave the other side's line drawn anywhere in the range, so clear the whole range then.
	const int ClearFromIndex = (DirectionChanged || PositionStateChanged || sc.IsFullRecalculation) ? FirstLineIndex : max(0, min(sc.UpdateStartIndex, FirstLineIndex) - 1);

	for (int BarIndex = ClearFromIndex; BarIndex < sc.ArraySize; ++BarIndex)
	{
		const bool IsInLineRange = !UseDraggableStopLines && !InPosition && BarIndex >= FirstLineIndex;
		Subgraph_SelectedStop[BarIndex] = (IsInLineRange && Plan.HasStop) ? static_cast<float>(Plan.StopPrice) : 0.0f;
		Subgraph_OtherStop[BarIndex] = 0.0f;
	}

	SCString StatusText;

	if (InPosition)
	{
		const s_RiskEntryPositionStop Stop = RiskEntry_GetPositionStop(sc, PositionDirection, PositionData.AveragePrice);

		// 1R is the distance from the average fill price to the stop sent with the entry.
		// If that is not known (the chart was reopened, or the entry came from elsewhere),
		// the current working stop is used instead.
		double OneRDistance = 0.0;
		const double EntryStop = sc.GetPersistentDouble(PD_ENTRY_STOP);

		if (EntryStop != 0.0 && sc.GetPersistentInt(PI_ENTRY_DIRECTION) == PositionDirection)
			OneRDistance = (PositionData.AveragePrice - EntryStop) * PositionDirection;

		if (OneRDistance <= 0.0 && Stop.Price != 0.0)
			OneRDistance = (PositionData.AveragePrice - Stop.Price) * PositionDirection;

		if (OneRDistance <= 0.0)
			OneRDistance = 0.0;

		StatusText = RiskEntry_DescribePosition(sc, PositionData, PositionDirection, Stop, OneRDistance);
	}
	else
	{
		StatusText = IsLong ? "Mode: LONG\n" : "Mode: SHORT\n";
		StatusText += RiskEntry_DescribePlan(sc, IsLong ? "Buy" : "Sell", Plan, false);

		if (!Input_Enabled.GetYesNo())
			StatusText += "\nDisabled";
		else if (sc.GlobalTradeSimulationIsOn)
			StatusText += "\nSimulation mode";
		else
			StatusText += "\nLIVE";
	}

	if (!sc.HideStudy)
		RiskEntry_DrawStatusText(sc, StatusText);
}
}  // namespace study_RiskEntry

// ==========================================================================
// VWAP Extensions
// ==========================================================================
namespace study_VWAPExtensions {
// ----- NADROHelpers/VWAPExtensions/VWAPExtensions.cpp
// VWAP Extensions: draws the previous period's VWAP and bands across the
// current period, and the current period's open, for Sierra Chart's built-in
// Volume Weighted Average Price study.
//
// At the first bar of each VWAP period, each extension line takes the value
// the VWAP study had on the last bar of the period before, and holds it until
// the next period starts. The first period on the chart has nothing to extend.
//
// Values are copied from the VWAP study's subgraphs, so they match it exactly
// (including Base On Underlying Data). Periods come from the VWAP study's own
// Time Period Type and Length inputs, so the two cannot drift apart.
//
// Each bar costs one time comparison and ten value copies. The period is only
// looked up again when a bar reaches the start of the next period.

// (moved to top) #include "sierrachart.h"

// (replaced by the shared SCDLLName) SCDLLName("MishMashTrader Studies: VWAP Extensions")

// Input indexes of the built-in Volume Weighted Average Price study
// (Studies3.cpp, scsf_VolumeWeightedAveragePrice).
const int VWAP_TIME_PERIOD_TYPE_INPUT_INDEX = 3;
const int VWAP_TIME_PERIOD_LENGTH_INPUT_INDEX = 4;

// VWAP plus the top and bottom of bands 1 to 4: subgraphs 0 to 8 in both the
// VWAP study and this study. Subgraph 9 is the period open.
const int VWAPEXT_NUMBER_OF_LINES = 9;
const int VWAPEXT_PERIOD_OPEN_SUBGRAPH_INDEX = 9;

#define VWAPEXT_DEFAULT_COLOR RGB(0, 128, 255)  // ECIVwap's default
#define VWAPEXT_PERIOD_OPEN_COLOR RGB(124, 252, 0)

/*==========================================================================*/
// "W-Open" for a 1 week period, "2W-Open" for 2 weeks, and so on.
SCString VWAPExt_GetPeriodOpenLabel(const unsigned int TimePeriodType, const int TimePeriodLength)
{
	const char* PeriodLetter;
	switch (TimePeriodType)
	{
		case TIME_PERIOD_LENGTH_UNIT_DAYS: PeriodLetter = "D"; break;
		case TIME_PERIOD_LENGTH_UNIT_WEEKS: PeriodLetter = "W"; break;
		case TIME_PERIOD_LENGTH_UNIT_MONTHS: PeriodLetter = "M"; break;
		case TIME_PERIOD_LENGTH_UNIT_QUARTERS: PeriodLetter = "Q"; break;
		case TIME_PERIOD_LENGTH_UNIT_YEARS: PeriodLetter = "Y"; break;
		default: return "Period Open";
	}

	SCString Label;
	if (TimePeriodLength > 1)
		Label.Format("%d%s-Open", TimePeriodLength, PeriodLetter);
	else
		Label.Format("%s-Open", PeriodLetter);

	return Label;
}

/*==========================================================================*/
SCSFExport scsf_VWAPExtensions(SCStudyInterfaceRef sc)
{
	// Inputs 1 to 3 are unused (they held a removed setting). The others keep
	// their indexes so saved charts load with their settings.
	SCInputRef Input_VWAPStudy = sc.Input[0];
	SCInputRef Input_SetAllColors = sc.Input[4];
	SCInputRef Input_AllColorsColor = sc.Input[5];
	SCInputRef Input_ShowPeriodOpen = sc.Input[11];
	SCInputRef Input_PeriodOpenLabel = sc.Input[12];

	// Extend vwap, then Extend stddev #1 to #4. Line N uses input 6 + (N + 1) / 2,
	// so each band's top and bottom share one input.
	const int EXTEND_INPUT_FIRST_INDEX = 6;
	const int NUMBER_OF_EXTEND_INPUTS = 5;

	SCSubgraphRef Subgraph_PeriodOpen = sc.Subgraph[VWAPEXT_PERIOD_OPEN_SUBGRAPH_INDEX];

	if (sc.SetDefaults)
	{
		sc.GraphName = "VWAP Extensions";
		sc.StudyDescription = "Draws the previous period's VWAP and bands of a built-in Volume Weighted Average Price study across the current period, and the current period's open.";
		sc.GraphRegion = 0;
		sc.ValueFormat = VALUEFORMAT_INHERITED;
		sc.ScaleRangeType = SCALE_SAMEASREGION;
		sc.AutoLoop = 0;
		sc.CalculationPrecedence = LOW_PREC_LEVEL;  // after the VWAP study

		const char* LineNames[VWAPEXT_NUMBER_OF_LINES] =
		{
			"VWAP Extension",
			"Top Band 1 Extension", "Bottom Band 1 Extension",
			"Top Band 2 Extension", "Bottom Band 2 Extension",
			"Top Band 3 Extension", "Bottom Band 3 Extension",
			"Top Band 4 Extension", "Bottom Band 4 Extension"
		};

		// Same look as ECIVwap's extensions: solid VWAP, dotted bands 1 and 3,
		// a shaded box for band 2 and a solid band 4.
		for (int LineIndex = 0; LineIndex < VWAPEXT_NUMBER_OF_LINES; ++LineIndex)
		{
			const int BandNumber = (LineIndex + 1) / 2;

			SCSubgraphRef Subgraph_Line = sc.Subgraph[LineIndex];
			Subgraph_Line.Name = LineNames[LineIndex];
			Subgraph_Line.DrawStyle = DRAWSTYLE_DASH;
			Subgraph_Line.LineStyle = (BandNumber == 1 || BandNumber == 3) ? LINESTYLE_DOT : LINESTYLE_SOLID;
			Subgraph_Line.LineWidth = 1;
			Subgraph_Line.PrimaryColor = VWAPEXT_DEFAULT_COLOR;
			Subgraph_Line.DrawZeros = false;
		}

		sc.Subgraph[3].DrawStyle = DRAWSTYLE_FILLRECTTOP_TRANSPARENT;
		sc.Subgraph[4].DrawStyle = DRAWSTYLE_FILLRECTBOTTOM_TRANSPARENT;

		// The name (the label) is set from the period on each full recalculation.
		Subgraph_PeriodOpen.Name = "Period Open";
		Subgraph_PeriodOpen.DrawStyle = DRAWSTYLE_DASH;
		Subgraph_PeriodOpen.LineStyle = LINESTYLE_SOLID;
		Subgraph_PeriodOpen.LineWidth = 1;
		Subgraph_PeriodOpen.PrimaryColor = VWAPEXT_PERIOD_OPEN_COLOR;
		Subgraph_PeriodOpen.DrawZeros = false;
		Subgraph_PeriodOpen.LineLabel = LL_DISPLAY_NAME | LL_NAME_ALIGN_RIGHT | LL_NAME_ALIGN_CENTER
			| LL_DISPLAY_VALUE | LL_VALUE_ALIGN_VALUES_SCALE;

		int DisplayOrder = 1;

		Input_VWAPStudy.Name = "VWAP Study";
		Input_VWAPStudy.SetStudyID(0);  // none, until one is picked
		Input_VWAPStudy.DisplayOrder = DisplayOrder++;

		const char* ExtendInputNames[NUMBER_OF_EXTEND_INPUTS] =
		{
			"Extend vwap", "Extend stddev #1", "Extend stddev #2", "Extend stddev #3", "Extend stddev #4"
		};

		for (int ExtendIndex = 0; ExtendIndex < NUMBER_OF_EXTEND_INPUTS; ++ExtendIndex)
		{
			SCInputRef Input_Extend = sc.Input[EXTEND_INPUT_FIRST_INDEX + ExtendIndex];
			Input_Extend.Name = ExtendInputNames[ExtendIndex];
			Input_Extend.SetYesNo(ExtendIndex == 0 || ExtendIndex == 2);  // VWAP and band 2
			Input_Extend.DisplayOrder = DisplayOrder++;
		}

		Input_ShowPeriodOpen.Name = "Show Period Open";
		Input_ShowPeriodOpen.SetYesNo(1);
		Input_ShowPeriodOpen.DisplayOrder = DisplayOrder++;

		Input_PeriodOpenLabel.Name = "Period Open Label (blank = automatic)";
		Input_PeriodOpenLabel.SetString("");
		Input_PeriodOpenLabel.DisplayOrder = DisplayOrder++;

		Input_SetAllColors.Name = "Set All Colors";
		Input_SetAllColors.SetYesNo(0);
		Input_SetAllColors.DisplayOrder = DisplayOrder++;

		Input_AllColorsColor.Name = "All Colors Color";
		Input_AllColorsColor.SetColor(VWAPEXT_DEFAULT_COLOR);
		Input_AllColorsColor.DisplayOrder = DisplayOrder++;

		return;
	}

	const int VWAPStudyID = Input_VWAPStudy.GetStudyID();
	if (VWAPStudyID == 0)
	{
		if (sc.IsFullRecalculation)
			sc.AddMessageToLog("VWAP Extensions: pick the VWAP Study in the study's Inputs.", 1);

		return;
	}

	int VWAPTimePeriodType = 0;
	int TimePeriodLength = 0;
	int IgnoreTimePeriod = 0;  // the VWAP never resets, so nothing to extend

	if (!sc.GetChartStudyInputInt(sc.ChartNumber, VWAPStudyID, VWAP_TIME_PERIOD_TYPE_INPUT_INDEX, VWAPTimePeriodType)
		|| !sc.GetChartStudyInputInt(sc.ChartNumber, VWAPStudyID, VWAP_TIME_PERIOD_LENGTH_INPUT_INDEX, TimePeriodLength)
		|| TimePeriodLength < 1)
	{
		if (sc.IsFullRecalculation)
			sc.AddMessageToLog("VWAP Extensions: could not read the VWAP study's Time Period inputs. Check that VWAP Study is a Volume Weighted Average Price study.", 1);

		return;
	}

	sc.GetChartStudyInputInt(sc.ChartNumber, VWAPStudyID, n_ACSIL::VWAP_IGNORE_TIME_PERIOD_TYPE_AND_LENGTH_INPUT_INDEX, IgnoreTimePeriod);

	const unsigned int TimePeriodType = static_cast<unsigned int>(VWAPTimePeriodType);

	SCFloatArray VWAPLines[VWAPEXT_NUMBER_OF_LINES];
	for (int LineIndex = 0; LineIndex < VWAPEXT_NUMBER_OF_LINES; ++LineIndex)
		sc.GetStudyArrayUsingID(VWAPStudyID, LineIndex, VWAPLines[LineIndex]);

	if (VWAPLines[0].GetArraySize() < sc.ArraySize)
		return;  // VWAP study not calculated yet

	SCFloatArrayRef VWAP = VWAPLines[0];

	if (sc.IsFullRecalculation)
	{
		if (Input_SetAllColors.GetYesNo())
		{
			for (int LineIndex = 0; LineIndex < VWAPEXT_NUMBER_OF_LINES; ++LineIndex)
				sc.Subgraph[LineIndex].PrimaryColor = Input_AllColorsColor.GetColor();
		}

		const SCString CustomLabel = Input_PeriodOpenLabel.GetString();
		if (!CustomLabel.IsEmpty())
			Subgraph_PeriodOpen.Name = CustomLabel;
		else if (IgnoreTimePeriod)
			Subgraph_PeriodOpen.Name = "Open";
		else
			Subgraph_PeriodOpen.Name = VWAPExt_GetPeriodOpenLabel(TimePeriodType, TimePeriodLength);
	}

	const bool ShowPeriodOpen = Input_ShowPeriodOpen.GetYesNo() != 0;

	bool LineIsExtended[VWAPEXT_NUMBER_OF_LINES];
	for (int LineIndex = 0; LineIndex < VWAPEXT_NUMBER_OF_LINES; ++LineIndex)
		LineIsExtended[LineIndex] = sc.Input[EXTEND_INPUT_FIRST_INDEX + (LineIndex + 1) / 2].GetYesNo() != 0;

	int StartIndex = sc.UpdateStartIndex;
	if (StartIndex < 1)
	{
		// Bar 0 has no prior period, and the chart can start part way through
		// a period, so the first bar's open is not that period's open.
		for (int SubgraphIndex = 0; SubgraphIndex <= VWAPEXT_PERIOD_OPEN_SUBGRAPH_INDEX; ++SubgraphIndex)
			sc.Subgraph[SubgraphIndex][0] = 0;

		StartIndex = 1;
	}

	// Same period boundaries as the VWAP study, which starts a new period when
	// a bar's period start differs from the prior bar's.
	SCDateTime PeriodStart = sc.GetStartOfPeriodForDateTime(sc.BaseDateTimeIn[StartIndex - 1], TimePeriodType, TimePeriodLength, 0);
	SCDateTime NextPeriodStart = sc.GetStartOfPeriodForDateTime(PeriodStart, TimePeriodType, TimePeriodLength, 1);

	for (int BarIndex = StartIndex; BarIndex < sc.ArraySize; ++BarIndex)
	{
		bool IsStartOfNewPeriod = false;

		if (!IgnoreTimePeriod && sc.BaseDateTimeIn[BarIndex] >= NextPeriodStart)
		{
			const SCDateTime BarPeriodStart = sc.GetStartOfPeriodForDateTime(sc.BaseDateTimeIn[BarIndex], TimePeriodType, TimePeriodLength, 0);
			IsStartOfNewPeriod = BarPeriodStart != PeriodStart;
			PeriodStart = BarPeriodStart;
			NextPeriodStart = sc.GetStartOfPeriodForDateTime(PeriodStart, TimePeriodType, TimePeriodLength, 1);
		}

		const float PriorVWAP = VWAP[BarIndex - 1];
		const float CurrentVWAP = VWAP[BarIndex];

		// A zero VWAP on the prior bar means it was before the VWAP study's
		// Start Date-Time, so there is no period to extend.
		const bool CopyPriorPeriod = IsStartOfNewPeriod && PriorVWAP != 0;

		for (int LineIndex = 0; LineIndex < VWAPEXT_NUMBER_OF_LINES; ++LineIndex)
		{
			SCFloatArrayRef Extension = sc.Subgraph[LineIndex];

			if (!LineIsExtended[LineIndex])
				Extension[BarIndex] = 0;
			else if (IsStartOfNewPeriod)
				Extension[BarIndex] = CopyPriorPeriod ? VWAPLines[LineIndex][BarIndex - 1] : 0;
			else
				Extension[BarIndex] = Extension[BarIndex - 1];
		}

		// The VWAP also starts on the first bar after its Start Date-Time.
		if (!ShowPeriodOpen || CurrentVWAP == 0)
			Subgraph_PeriodOpen[BarIndex] = 0;
		else if (IsStartOfNewPeriod || PriorVWAP == 0)
			Subgraph_PeriodOpen[BarIndex] = sc.Open[BarIndex];
		else
			Subgraph_PeriodOpen[BarIndex] = Subgraph_PeriodOpen[BarIndex - 1];
	}
}
}  // namespace study_VWAPExtensions

// ==========================================================================
// MTF VWAP Levels
// ==========================================================================
namespace study_MTFVWAPLevels {
// ----- NADROHelpers/MTFVWAPLevels/MTFVwapLevels.cpp
// MTF VWAP Levels: plots Weekly, Monthly, Quarterly and Yearly VWAP levels on
// one chart, by reading them from the other charts in the chartbook.
//
// For each timeframe it reads one built-in Volume Weighted Average Price
// study, on a chart you pick, and draws eight lines:
// - the current period's VWAP and its +1 / -1 / +2 / -2 bands
// - the previous period's +1 / -1 band (PVAH / PVAL): the VWAP's own band
//   values on the last bar before it reset
// - the period's open: the open of the source chart's first bar of the period
//
// Each bar takes its values from the bar on the source chart that contains
// its date-time, the same matching the built-in Study Subgraph overlays use.
//
// Each timeframe can hide its current-period lines (VWAP and bands) and keep
// PVAH / PVAL and the open. A timeframe with no VWAP study picked is off.
//
// The work per bar is one bar lookup and up to eight copies per timeframe in
// use. The period lookups run once per source bar and once per period.

// (moved to top) #include "sierrachart.h"

// (replaced by the shared SCDLLName) SCDLLName("MishMashTrader Studies: MTF VWAP Levels")

const int MTFVWAP_NUMBER_OF_TIMEFRAMES = 4;

// Line order within a timeframe. Subgraph = timeframe * 8 + line, so each
// timeframe's lines sit together in the Subgraphs list.
enum MTFVWAPLineEnum
{
	MTFVWAP_LINE_VWAP = 0,
	MTFVWAP_LINE_PLUS_1,
	MTFVWAP_LINE_MINUS_1,
	MTFVWAP_LINE_PLUS_2,
	MTFVWAP_LINE_MINUS_2,
	MTFVWAP_LINE_PVAH,
	MTFVWAP_LINE_PVAL,
	MTFVWAP_LINE_OPEN,
	MTFVWAP_LINES_PER_TIMEFRAME
};

// Input numbers. New inputs are only ever added at the end, so saved
// settings keep loading:
//   0 to 7    timeframe * 2:     unused (the old Enabled inputs)
//             timeframe * 2 + 1: VWAP Study
//   8 to 10   band numbers
//   11 to 14  Enable Current VWAP Levels, one per timeframe
//   15 to 19  group headings: one per timeframe, then Bands
int MTFVWAP_VWAPStudyInput(const int TimeframeIndex) { return TimeframeIndex * 2 + 1; }
const int MTFVWAP_BAND_1_NUMBER_INPUT = 8;
const int MTFVWAP_BAND_2_NUMBER_INPUT = 9;
const int MTFVWAP_PREVIOUS_BAND_NUMBER_INPUT = 10;
const int MTFVWAP_ENABLE_CURRENT_FIRST_INPUT = 11;
const int MTFVWAP_HEADER_FIRST_INPUT = 15;

// The source bar each line reads.
enum MTFVWAPSourceBarEnum
{
	MTFVWAP_BAR_CURRENT = 0,      // the bar containing this bar's date-time
	MTFVWAP_BAR_PREVIOUS_LAST,    // the last bar of the previous period
	MTFVWAP_BAR_PERIOD_FIRST,     // the first bar of the current period
	MTFVWAP_NUMBER_OF_SOURCE_BARS
};

const int MTFVWAP_LINE_SOURCE_BAR[MTFVWAP_LINES_PER_TIMEFRAME] =
{
	MTFVWAP_BAR_CURRENT, MTFVWAP_BAR_CURRENT, MTFVWAP_BAR_CURRENT, MTFVWAP_BAR_CURRENT, MTFVWAP_BAR_CURRENT,
	MTFVWAP_BAR_PREVIOUS_LAST, MTFVWAP_BAR_PREVIOUS_LAST,
	MTFVWAP_BAR_PERIOD_FIRST
};

// Input indexes of the built-in Volume Weighted Average Price study
// (Studies3.cpp, scsf_VolumeWeightedAveragePrice).
const int VWAP_TIME_PERIOD_TYPE_INPUT_INDEX = 3;
const int VWAP_TIME_PERIOD_LENGTH_INPUT_INDEX = 4;

/*==========================================================================*/
// The built-in VWAP's subgraphs: 0 is the VWAP, then the top and bottom of
// bands 1 to 4.
int MTFVWAP_GetTopBandSubgraphIndex(const int BandNumber)
{
	return BandNumber * 2 - 1;
}

/*==========================================================================*/
// First index in a sorted date-time array at or after DateTime.
int MTFVWAP_FindFirstIndexAtOrAfter(SCDateTimeArrayRef DateTimes, const int Size, const SCDateTime& DateTime)
{
	int Low = 0;
	int High = Size;
	while (Low < High)
	{
		const int Middle = (Low + High) / 2;
		if (DateTimes[Middle] < DateTime)
			Low = Middle + 1;
		else
			High = Middle;
	}

	return Low;
}

/*==========================================================================*/
// A group heading: an input with a single blank choice, as in Anchored VbP.
void MTFVWAP_SetHeader(SCInputRef Input_Header, const char* Title, int& r_DisplayOrder)
{
	Input_Header.Name.Format("========== %s ==========", Title);
	Input_Header.SetCustomInputStrings(" ");
	Input_Header.SetCustomInputIndex(0);
	Input_Header.DisplayOrder = r_DisplayOrder++;
}

/*==========================================================================*/
// Zeroes lines FirstLine to EndLine - 1 of one timeframe.
void MTFVWAP_ClearLines(SCStudyInterfaceRef sc, const int FirstSubgraphIndex, const int StartIndex, const int FirstLine, const int EndLine)
{
	for (int LineIndex = FirstLine; LineIndex < EndLine; ++LineIndex)
	{
		SCFloatArrayRef Output = sc.Subgraph[FirstSubgraphIndex + LineIndex].Data;
		for (int BarIndex = StartIndex; BarIndex < sc.ArraySize; ++BarIndex)
			Output[BarIndex] = 0;
	}
}

/*==========================================================================*/
// Fills one timeframe's lines, from FirstLine on, from the VWAP study on
// another chart. SourceSubgraphIndexes gives the VWAP subgraph for each line
// except the open, which comes from the chart's own bars. Returns false when
// the study or chart is not found, after clearing the lines.
bool MTFVWAP_CopyLines
( SCStudyInterfaceRef sc
, const int ChartNumber
, const int StudyID
, const int FirstSubgraphIndex
, const int* SourceSubgraphIndexes
, const int FirstLine
, const int StartIndex
)
{
	SCGraphData StudyData;
	sc.GetStudyArraysFromChartUsingID(ChartNumber, StudyID, StudyData);

	SCGraphData BaseData;
	sc.GetChartBaseData(ChartNumber, BaseData);

	SCDateTimeArray SourceDateTimes;
	sc.GetChartDateTimeArray(ChartNumber, SourceDateTimes);

	// Every source array is read up to the shortest one's size, so the loop
	// needs no further bounds checks.
	SCFloatArray* Sources[MTFVWAP_LINES_PER_TIMEFRAME] = {};
	int SourceSize = SourceDateTimes.GetArraySize();

	for (int LineIndex = 0; LineIndex < MTFVWAP_LINES_PER_TIMEFRAME && SourceSize > 0; ++LineIndex)
	{
		const int SubgraphIndex = SourceSubgraphIndexes[LineIndex];

		if (LineIndex == MTFVWAP_LINE_OPEN)
			Sources[LineIndex] = &BaseData[SC_OPEN];
		else if (SubgraphIndex < StudyData.GetArraySize())
			Sources[LineIndex] = &StudyData[SubgraphIndex];
		else
			SourceSize = 0;  // not the VWAP study, or not found

		if (Sources[LineIndex] != nullptr && Sources[LineIndex]->GetArraySize() < SourceSize)
			SourceSize = Sources[LineIndex]->GetArraySize();
	}

	if (SourceSize == 0)
	{
		MTFVWAP_ClearLines(sc, FirstSubgraphIndex, StartIndex, FirstLine, MTFVWAP_LINES_PER_TIMEFRAME);
		return false;
	}

	SCFloatArrayRef SourceVWAP = *Sources[MTFVWAP_LINE_VWAP];

	// The VWAP's own period, so periods start exactly where it resets. With
	// Ignore Time Period Type And Length on it never resets, so there are no
	// period lines.
	int TimePeriodType = 0;
	int TimePeriodLength = 0;
	int IgnoreTimePeriod = 0;
	sc.GetChartStudyInputInt(ChartNumber, StudyID, n_ACSIL::VWAP_IGNORE_TIME_PERIOD_TYPE_AND_LENGTH_INPUT_INDEX, IgnoreTimePeriod);

	const bool HasPeriod = !IgnoreTimePeriod
		&& sc.GetChartStudyInputInt(ChartNumber, StudyID, VWAP_TIME_PERIOD_TYPE_INPUT_INDEX, TimePeriodType)
		&& sc.GetChartStudyInputInt(ChartNumber, StudyID, VWAP_TIME_PERIOD_LENGTH_INPUT_INDEX, TimePeriodLength)
		&& TimePeriodLength > 0;

	SCFloatArray* Outputs[MTFVWAP_LINES_PER_TIMEFRAME];
	for (int LineIndex = 0; LineIndex < MTFVWAP_LINES_PER_TIMEFRAME; ++LineIndex)
		Outputs[LineIndex] = &sc.Subgraph[FirstSubgraphIndex + LineIndex].Data;

	// Many bars here fall inside one source bar, so the source bars to read
	// are only worked out when the source bar changes, and the period's first
	// bar only when the period changes.
	int LastSourceIndex = -2;
	SCDateTime CachedPeriodStart;
	int PeriodFirstIndex = 0;
	int SourceBarIndexes[MTFVWAP_NUMBER_OF_SOURCE_BARS] = { -1, -1, -1 };

	for (int BarIndex = StartIndex; BarIndex < sc.ArraySize; ++BarIndex)
	{
		int SourceIndex = sc.GetContainingIndexForDateTimeIndex(ChartNumber, BarIndex);
		if (SourceIndex >= SourceSize)
			SourceIndex = -1;

		if (SourceIndex != LastSourceIndex)
		{
			LastSourceIndex = SourceIndex;
			SourceBarIndexes[MTFVWAP_BAR_CURRENT] = SourceIndex;
			SourceBarIndexes[MTFVWAP_BAR_PREVIOUS_LAST] = -1;
			SourceBarIndexes[MTFVWAP_BAR_PERIOD_FIRST] = -1;

			if (SourceIndex >= 0 && HasPeriod)
			{
				const SCDateTime PeriodStart = sc.GetStartOfPeriodForDateTime(SourceDateTimes[SourceIndex], static_cast<unsigned int>(TimePeriodType), TimePeriodLength, 0);
				if (PeriodStart != CachedPeriodStart)
				{
					CachedPeriodStart = PeriodStart;
					PeriodFirstIndex = MTFVWAP_FindFirstIndexAtOrAfter(SourceDateTimes, SourceSize, PeriodStart);
				}

				// A period starting on the source chart's first bar may have
				// begun before the chart's data, so it is not a full period.
				// A zero VWAP on the previous period's last bar means it was
				// before the VWAP study's Start Date-Time.
				if (PeriodFirstIndex > 0)
				{
					SourceBarIndexes[MTFVWAP_BAR_PERIOD_FIRST] = PeriodFirstIndex;

					if (SourceVWAP[PeriodFirstIndex - 1] != 0)
						SourceBarIndexes[MTFVWAP_BAR_PREVIOUS_LAST] = PeriodFirstIndex - 1;
				}
			}
		}

		for (int LineIndex = FirstLine; LineIndex < MTFVWAP_LINES_PER_TIMEFRAME; ++LineIndex)
		{
			const int ValueIndex = SourceBarIndexes[MTFVWAP_LINE_SOURCE_BAR[LineIndex]];
			(*Outputs[LineIndex])[BarIndex] = (ValueIndex >= 0) ? (*Sources[LineIndex])[ValueIndex] : 0;
		}
	}

	return true;
}

/*==========================================================================*/
SCSFExport scsf_MTFVWAPLevels(SCStudyInterfaceRef sc)
{
	SCInputRef Input_Band1Number = sc.Input[MTFVWAP_BAND_1_NUMBER_INPUT];
	SCInputRef Input_Band2Number = sc.Input[MTFVWAP_BAND_2_NUMBER_INPUT];
	SCInputRef Input_PreviousBandNumber = sc.Input[MTFVWAP_PREVIOUS_BAND_NUMBER_INPUT];

	const char* TimeframeNames[MTFVWAP_NUMBER_OF_TIMEFRAMES] = { "Weekly", "Monthly", "Quarterly", "Yearly" };

	if (sc.SetDefaults)
	{
		sc.GraphName = "MTF VWAP Levels";
		sc.StudyDescription = "Plots the Weekly, Monthly, Quarterly and Yearly VWAP, its +/-1 and +/-2 bands, the previous period's +/-1 band (PVAH / PVAL) and the period open, read from built-in VWAP studies on other charts.";
		sc.GraphRegion = 0;
		sc.ValueFormat = VALUEFORMAT_INHERITED;
		sc.ScaleRangeType = SCALE_SAMEASREGION;
		sc.AutoLoop = 0;

		const char* TimeframeLetters[MTFVWAP_NUMBER_OF_TIMEFRAMES] = { "W", "M", "Q", "Y" };

		// Colours from the overlay setup this replaces.
		const COLORREF TimeframeColors[MTFVWAP_NUMBER_OF_TIMEFRAMES] =
		{
			RGB(255, 128, 0),   // Weekly: orange
			RGB(255, 0, 255),   // Monthly: magenta
			RGB(0, 255, 64),    // Quarterly: green
			RGB(0, 128, 255)    // Yearly: blue
		};

		const char* LineSuffixes[MTFVWAP_LINES_PER_TIMEFRAME] = { "-VWAP", "+1", "-1", "+2", "-2", "PVAH", "PVAL", "-Open" };

		for (int TimeframeIndex = 0; TimeframeIndex < MTFVWAP_NUMBER_OF_TIMEFRAMES; ++TimeframeIndex)
		{
			for (int LineIndex = 0; LineIndex < MTFVWAP_LINES_PER_TIMEFRAME; ++LineIndex)
			{
				// The Weekly VWAP and +/-1 (Line) and the opens (Dash) show
				// their history, in the Alternate line style. The rest run solid
				// from the last bar to the right edge.
				const bool IsWeeklyCurrent = TimeframeIndex == 0 && LineIndex <= MTFVWAP_LINE_MINUS_1;
				const bool IsOpen = LineIndex == MTFVWAP_LINE_OPEN;

				SCSubgraphRef Subgraph_Line = sc.Subgraph[TimeframeIndex * MTFVWAP_LINES_PER_TIMEFRAME + LineIndex];
				Subgraph_Line.Name.Format("%s%s", TimeframeLetters[TimeframeIndex], LineSuffixes[LineIndex]);
				Subgraph_Line.DrawStyle = IsWeeklyCurrent ? DRAWSTYLE_LINE : (IsOpen ? DRAWSTYLE_DASH : DRAWSTYLE_LINE_AT_LAST_BAR_TO_EDGE);
				Subgraph_Line.LineStyle = (IsWeeklyCurrent || IsOpen) ? LINESTYLE_ALTERNATE : LINESTYLE_SOLID;
				Subgraph_Line.LineWidth = 1;
				Subgraph_Line.PrimaryColor = TimeframeColors[TimeframeIndex];
				Subgraph_Line.DrawZeros = false;
				Subgraph_Line.LineLabel = LL_DISPLAY_NAME | LL_NAME_ALIGN_RIGHT | LL_NAME_ALIGN_CENTER;
			}
		}

		int DisplayOrder = 1;

		for (int TimeframeIndex = 0; TimeframeIndex < MTFVWAP_NUMBER_OF_TIMEFRAMES; ++TimeframeIndex)
		{
			MTFVWAP_SetHeader(sc.Input[MTFVWAP_HEADER_FIRST_INPUT + TimeframeIndex], TimeframeNames[TimeframeIndex], DisplayOrder);

			SCInputRef Input_EnableCurrent = sc.Input[MTFVWAP_ENABLE_CURRENT_FIRST_INPUT + TimeframeIndex];
			Input_EnableCurrent.Name = "Enable Current VWAP Levels";
			Input_EnableCurrent.SetYesNo(1);
			Input_EnableCurrent.DisplayOrder = DisplayOrder++;

			SCInputRef Input_VWAPStudy = sc.Input[MTFVWAP_VWAPStudyInput(TimeframeIndex)];
			Input_VWAPStudy.Name = "VWAP Study (Chart / Study)";
			Input_VWAPStudy.SetChartStudyValues(0, 0);  // nothing selected
			Input_VWAPStudy.DisplayOrder = DisplayOrder++;
		}

		MTFVWAP_SetHeader(sc.Input[MTFVWAP_HEADER_FIRST_INPUT + MTFVWAP_NUMBER_OF_TIMEFRAMES], "Bands", DisplayOrder);

		// With VWAP Variance bands at 0.5 / 1.0 / 1.5 / 2.0, one standard
		// deviation is band 2 and two are band 4.
		Input_Band1Number.Name = "+1 / -1 Band Number";
		Input_Band1Number.SetInt(2);
		Input_Band1Number.SetIntLimits(1, 4);
		Input_Band1Number.DisplayOrder = DisplayOrder++;

		Input_Band2Number.Name = "+2 / -2 Band Number";
		Input_Band2Number.SetInt(4);
		Input_Band2Number.SetIntLimits(1, 4);
		Input_Band2Number.DisplayOrder = DisplayOrder++;

		Input_PreviousBandNumber.Name = "PVAH / PVAL Band Number";
		Input_PreviousBandNumber.SetInt(2);
		Input_PreviousBandNumber.SetIntLimits(1, 4);
		Input_PreviousBandNumber.DisplayOrder = DisplayOrder++;

		return;
	}

	const int Band1TopIndex = MTFVWAP_GetTopBandSubgraphIndex(Input_Band1Number.GetInt());
	const int Band2TopIndex = MTFVWAP_GetTopBandSubgraphIndex(Input_Band2Number.GetInt());
	const int PreviousBandTopIndex = MTFVWAP_GetTopBandSubgraphIndex(Input_PreviousBandNumber.GetInt());

	// The VWAP subgraph each line reads. The open is read from the chart's
	// bars, not the VWAP study.
	const int SourceSubgraphIndexes[MTFVWAP_LINES_PER_TIMEFRAME] =
	{
		0,
		Band1TopIndex, Band1TopIndex + 1,
		Band2TopIndex, Band2TopIndex + 1,
		PreviousBandTopIndex, PreviousBandTopIndex + 1,
		-1
	};

	for (int TimeframeIndex = 0; TimeframeIndex < MTFVWAP_NUMBER_OF_TIMEFRAMES; ++TimeframeIndex)
	{
		const int FirstSubgraphIndex = TimeframeIndex * MTFVWAP_LINES_PER_TIMEFRAME;

		SCInputRef Input_VWAPStudy = sc.Input[MTFVWAP_VWAPStudyInput(TimeframeIndex)];
		const int ChartNumber = Input_VWAPStudy.GetChartNumber();
		const int StudyID = Input_VWAPStudy.GetStudyID();

		// A timeframe with no chart and study picked never touches another
		// chart. Its lines are cleared once on a full recalculation (changing
		// an input causes one), and new bars start at zero, so live updates
		// skip it entirely.
		if (ChartNumber <= 0 || StudyID <= 0)
		{
			if (sc.IsFullRecalculation)
				MTFVWAP_ClearLines(sc, FirstSubgraphIndex, 0, 0, MTFVWAP_LINES_PER_TIMEFRAME);

			continue;
		}

		// Hidden current-period lines (VWAP and bands) are cleared once, the
		// same way, and never copied.
		int FirstLine = MTFVWAP_LINE_VWAP;
		if (!sc.Input[MTFVWAP_ENABLE_CURRENT_FIRST_INPUT + TimeframeIndex].GetYesNo())
		{
			FirstLine = MTFVWAP_LINE_PVAH;
			if (sc.IsFullRecalculation)
				MTFVWAP_ClearLines(sc, FirstSubgraphIndex, 0, MTFVWAP_LINE_VWAP, FirstLine);
		}

		if (!MTFVWAP_CopyLines(sc, ChartNumber, StudyID, FirstSubgraphIndex, SourceSubgraphIndexes, FirstLine, sc.UpdateStartIndex)
			&& sc.IsFullRecalculation)
		{
			SCString Message;
			Message.Format("MTF VWAP Levels: %s VWAP study not found on chart #%d. Check VWAP Study under %s, and that the chart is open in this chartbook.",
				TimeframeNames[TimeframeIndex], ChartNumber, TimeframeNames[TimeframeIndex]);
			sc.AddMessageToLog(Message, 0);
		}
	}
}
}  // namespace study_MTFVWAPLevels

// ==========================================================================
// Daily MGI
// ==========================================================================
namespace study_DailyMGI {
// ----- MGI/DailyMGI.cpp
// Daily MGI: Market Generated Information levels for the trading day.
//
// Plots:
//   ONH, ONL       Overnight (Globex open to RTH open) high and low, from the RTH open
//   PDH, PDL, PDC  Prior RTH high, low and close (last trade before the RTH close)
//   IBH, IB Mid,   Initial balance and its extensions, once the IB is complete
//   IBL, IB x%
//   Open           RTH open
//   London Open    Price at the London open
//   OR High, Mid,  Opening range, once the OR is complete
//   Low
//
// The trading day starts at the Globex open, so the chart should use a
// 24-hour session. A bar that straddles a cutoff (Globex open, London open,
// RTH open, OR end, IB end, RTH close) is split at the cutoff using the
// chart's intraday records, so the levels are exact on tick, volume and
// range charts and on time bars longer than the opening range.

// (moved to top) #include "sierrachart.h"

// (moved to top) #include <vector>

// (replaced by the shared SCDLLName) SCDLLName("MishMashTrader Studies: Daily MGI")

enum MGISubgraphEnum
{
	SG_ONH = 0, SG_ONL, SG_PDH, SG_PDL, SG_PDC,
	SG_IBH, SG_IBMID, SG_IBL, SG_IB_EXT_UP, SG_IB_EXT_DN,
	SG_OPEN, SG_LONDON_OPEN,
	SG_ORH, SG_ORMID, SG_ORL,
	MGI_NUM_SUBGRAPHS
};

enum MGIPhaseEnum
{
	PHASE_OVERNIGHT = 0,
	PHASE_RTH = 1,
	PHASE_POST_RTH = 2
};

// Session times as seconds since the Globex open, read once per call.
struct s_MGIConfig
{
	int GlobexOpenTime = 0;
	int LondonOpen = 0;
	int RTHOpen = 0;
	int RTHClose = 0;
	int ORSeconds = 0;
	int IBSeconds = 0;
	double IBExtension = 0;  // Fraction of the IB range
};

// Where a moment falls in the trading day. A bar whose start and end fall in
// different segments straddles a cutoff.
struct s_MGISegment
{
	int TradingDay = 0;
	MGIPhaseEnum Phase = PHASE_OVERNIGHT;
	bool AfterLondonOpen = false;
	bool InOR = false;
	bool InIB = false;

	bool operator==(const s_MGISegment& Right) const
	{
		return TradingDay == Right.TradingDay
			&& Phase == Right.Phase
			&& AfterLondonOpen == Right.AfterLondonOpen
			&& InOR == Right.InOR
			&& InIB == Right.InIB;
	}

	bool operator!=(const s_MGISegment& Right) const
	{
		return !(*this == Right);
	}
};

// Trading within one segment: a whole bar, or part of a bar split at a cutoff.
struct s_MGIPiece
{
	s_MGISegment Segment;
	int StartTime = 0;
	double Open = 0, High = 0, Low = 0, Close = 0;
};

// Running values for one trading day. Plain values only, so it can be copied
// cheaply to evaluate the bar that is still forming.
struct s_MGIState
{
	int TradingDay = 0;
	bool PartialDay = true;

	bool HavePriorDay = false;
	double PDH = 0, PDL = 0, PDC = 0;

	bool OvernightHasData = false;
	double ONH = 0, ONL = 0;

	bool LondonStarted = false;
	double LondonOpen = 0;

	bool RTHStarted = false;
	double RTHOpen = 0, RTHHigh = 0, RTHLow = 0, RTHClose = 0;

	// Mids and extensions are calculated once, when the range is set.
	bool ORDone = false;
	double ORHigh = 0, ORLow = 0, ORMid = 0;

	bool IBDone = false;
	double IBHigh = 0, IBLow = 0, IBMid = 0, IBExtensionUp = 0, IBExtensionDown = 0;
};

struct s_MGIData
{
	s_MGIState State;
	int CommittedThroughIndex = -1;
	std::vector<int> DayStartIndices;
};

/*==========================================================================*/
s_MGISegment MGI_GetSegment(const s_MGIConfig& Config, const SCDateTime& DateTime)
{
	const int Time = DateTime.GetTimeInSeconds();
	const int SinceGlobexOpen = (Time - Config.GlobexOpenTime + SECONDS_PER_DAY) % SECONDS_PER_DAY;

	s_MGISegment Segment;
	Segment.TradingDay = DateTime.GetDate() + (Time >= Config.GlobexOpenTime ? 1 : 0);
	Segment.AfterLondonOpen = SinceGlobexOpen >= Config.LondonOpen;

	if (SinceGlobexOpen >= Config.RTHClose)
		Segment.Phase = PHASE_POST_RTH;
	else if (SinceGlobexOpen >= Config.RTHOpen)
	{
		Segment.Phase = PHASE_RTH;
		Segment.InOR = SinceGlobexOpen - Config.RTHOpen < Config.ORSeconds;
		Segment.InIB = SinceGlobexOpen - Config.RTHOpen < Config.IBSeconds;
	}

	return Segment;
}

/*==========================================================================*/
// Splits a bar into pieces from its intraday records. Returns false if the
// records can't be read or don't match the bar, for example on a back
// adjusted continuous contract, and the bar is then used whole.
bool MGI_SplitBar(SCStudyInterfaceRef sc, const s_MGIConfig& Config, int BarIndex, std::vector<s_MGIPiece>& r_Pieces)
{
	s_IntradayRecord Record;
	double High = 0, Low = 0;

	for (int SubIndex = 0; ; ++SubIndex)
	{
		const IntradayFileLockActionEnum LockAction = (SubIndex == 0) ? IFLA_LOCK_READ_HOLD : IFLA_NO_CHANGE;

		if (!sc.ReadIntradayFileRecordForBarIndexAndSubIndex(BarIndex, SubIndex, Record, LockAction))
			break;

		if (Record.TotalVolume == 0)
			continue;

		const double RecordHigh = Record.GetHigh();
		const double RecordLow = Record.GetLow();
		const s_MGISegment Segment = MGI_GetSegment(Config, Record.DateTime);

		if (r_Pieces.empty() || r_Pieces.back().Segment != Segment)
		{
			if (r_Pieces.empty())
			{
				High = RecordHigh;
				Low = RecordLow;
			}

			r_Pieces.push_back({ Segment, Record.DateTime.GetTimeInSeconds(), Record.GetOpen(), RecordHigh, RecordLow, 0 });
		}

		s_MGIPiece& Piece = r_Pieces.back();
		Piece.High = max(Piece.High, RecordHigh);
		Piece.Low = min(Piece.Low, RecordLow);
		Piece.Close = Record.GetClose();
		High = max(High, RecordHigh);
		Low = min(Low, RecordLow);
	}

	sc.ReadIntradayFileRecordForBarIndexAndSubIndex(-1, -1, Record, IFLA_RELEASE_AFTER_READ);

	const double Tolerance = (sc.TickSize > 0) ? sc.TickSize / 2.0 : 0.000001;

	if (r_Pieces.empty()
		|| fabs(High - sc.High[BarIndex]) > Tolerance
		|| fabs(Low - sc.Low[BarIndex]) > Tolerance)
	{
		r_Pieces.clear();
		return false;
	}

	return true;
}

/*==========================================================================*/
void MGI_ApplyPiece(SCStudyInterfaceRef sc, const s_MGIConfig& Config, const s_MGIPiece& Piece, s_MGIState& State)
{
	const s_MGISegment& Segment = Piece.Segment;

	// New trading day. The first day on the chart usually starts partway
	// through, so it is used only if it starts exactly at the Globex open.
	if (Segment.TradingDay != State.TradingDay)
	{
		s_MGIState NewDay;
		NewDay.TradingDay = Segment.TradingDay;
		NewDay.PartialDay = State.TradingDay == 0 && Piece.StartTime != Config.GlobexOpenTime;

		if (State.RTHStarted && !State.PartialDay)
		{
			NewDay.HavePriorDay = true;
			NewDay.PDH = State.RTHHigh;
			NewDay.PDL = State.RTHLow;
			NewDay.PDC = State.RTHClose;
		}
		else
		{
			NewDay.HavePriorDay = State.HavePriorDay;
			NewDay.PDH = State.PDH;
			NewDay.PDL = State.PDL;
			NewDay.PDC = State.PDC;
		}

		State = NewDay;
	}

	if (Segment.AfterLondonOpen && !State.LondonStarted)
	{
		State.LondonStarted = true;
		State.LondonOpen = Piece.Open;
	}

	if (Segment.Phase == PHASE_OVERNIGHT)
	{
		State.ONH = State.OvernightHasData ? max(State.ONH, Piece.High) : Piece.High;
		State.ONL = State.OvernightHasData ? min(State.ONL, Piece.Low) : Piece.Low;
		State.OvernightHasData = true;
	}
	else if (Segment.Phase == PHASE_RTH)
	{
		if (!State.RTHStarted)
		{
			State.RTHStarted = true;
			State.RTHOpen = Piece.Open;
			State.RTHHigh = State.ORHigh = State.IBHigh = Piece.High;
			State.RTHLow = State.ORLow = State.IBLow = Piece.Low;
		}

		State.RTHHigh = max(State.RTHHigh, Piece.High);
		State.RTHLow = min(State.RTHLow, Piece.Low);
		State.RTHClose = Piece.Close;

		if (Segment.InOR)
		{
			State.ORHigh = max(State.ORHigh, Piece.High);
			State.ORLow = min(State.ORLow, Piece.Low);
		}
		else if (!State.ORDone)
		{
			State.ORDone = true;
			State.ORMid = sc.RoundToTickSize((State.ORHigh + State.ORLow) / 2.0);
		}

		if (Segment.InIB)
		{
			State.IBHigh = max(State.IBHigh, Piece.High);
			State.IBLow = min(State.IBLow, Piece.Low);
		}
		else if (!State.IBDone)
		{
			const double Extension = (State.IBHigh - State.IBLow) * Config.IBExtension;

			State.IBDone = true;
			State.IBMid = sc.RoundToTickSize((State.IBHigh + State.IBLow) / 2.0);
			State.IBExtensionUp = sc.RoundToTickSize(State.IBHigh + Extension);
			State.IBExtensionDown = sc.RoundToTickSize(State.IBLow - Extension);
		}
	}
}

/*==========================================================================*/
void MGI_ApplyBar(SCStudyInterfaceRef sc, const s_MGIConfig& Config, int BarIndex, s_MGIState& State)
{
	static thread_local std::vector<s_MGIPiece> Pieces;
	Pieces.clear();

	const s_MGISegment StartSegment = MGI_GetSegment(Config, sc.BaseDateTimeIn[BarIndex]);
	const bool StraddlesCutoff = BarIndex < sc.BaseDataEndDateTime.GetArraySize()
		&& MGI_GetSegment(Config, sc.BaseDataEndDateTime[BarIndex]) != StartSegment;

	if (!StraddlesCutoff || !MGI_SplitBar(sc, Config, BarIndex, Pieces))
		Pieces.push_back({ StartSegment, sc.BaseDateTimeIn[BarIndex].GetTimeInSeconds(), sc.Open[BarIndex], sc.High[BarIndex], sc.Low[BarIndex], sc.Close[BarIndex] });

	for (const s_MGIPiece& Piece : Pieces)
		MGI_ApplyPiece(sc, Config, Piece, State);

	// Write the bar's values. Zero hides a level.
	for (int SubgraphIndex = 0; SubgraphIndex < MGI_NUM_SUBGRAPHS; ++SubgraphIndex)
		sc.Subgraph[SubgraphIndex][BarIndex] = 0;

	if (State.PartialDay)
		return;

	auto Set = [&](int SubgraphIndex, double Value)
	{
		sc.Subgraph[SubgraphIndex][BarIndex] = static_cast<float>(Value);
	};

	if (State.HavePriorDay)
	{
		Set(SG_PDH, State.PDH);
		Set(SG_PDL, State.PDL);
		Set(SG_PDC, State.PDC);
	}

	if (State.LondonStarted)
		Set(SG_LONDON_OPEN, State.LondonOpen);

	if (!State.RTHStarted)
		return;

	if (State.OvernightHasData)
	{
		Set(SG_ONH, State.ONH);
		Set(SG_ONL, State.ONL);
	}

	Set(SG_OPEN, State.RTHOpen);

	if (State.ORDone)
	{
		Set(SG_ORH, State.ORHigh);
		Set(SG_ORL, State.ORLow);
		Set(SG_ORMID, State.ORMid);
	}

	if (State.IBDone)
	{
		Set(SG_IBH, State.IBHigh);
		Set(SG_IBL, State.IBLow);
		Set(SG_IBMID, State.IBMid);
		Set(SG_IB_EXT_UP, State.IBExtensionUp);
		Set(SG_IB_EXT_DN, State.IBExtensionDown);
	}
}

/*==========================================================================*/
void MGI_SetSubgraph(SCStudyInterfaceRef sc, int SubgraphIndex, const char* Name, COLORREF Color, SubgraphLineStyles LineStyle = LINESTYLE_SOLID, bool ShowLabel = true)
{
	SCSubgraphRef Subgraph = sc.Subgraph[SubgraphIndex];
	Subgraph.Name = Name;
	Subgraph.DrawStyle = DRAWSTYLE_DASH;
	Subgraph.LineStyle = LineStyle;
	Subgraph.LineWidth = 1;
	Subgraph.PrimaryColor = Color;
	Subgraph.DrawZeros = false;
	Subgraph.LineLabel = ShowLabel ? (LL_DISPLAY_NAME | LL_NAME_ALIGN_RIGHT | LL_NAME_ALIGN_CENTER) : 0;
}

/*==========================================================================*/
SCSFExport scsf_MGIDaily(SCStudyInterfaceRef sc)
{
	SCInputRef Input_GlobexOpenTime = sc.Input[0];
	SCInputRef Input_LondonOpenTime = sc.Input[1];
	SCInputRef Input_RTHOpenTime = sc.Input[2];
	SCInputRef Input_RTHCloseTime = sc.Input[3];
	SCInputRef Input_IBExtensionPercent = sc.Input[4];
	SCInputRef Input_OpeningRangeMinutes = sc.Input[5];
	SCInputRef Input_InitialBalanceMinutes = sc.Input[6];
	SCInputRef Input_DaysToDisplay = sc.Input[7];

	if (sc.SetDefaults)
	{
		sc.GraphName = "Daily MGI";
		sc.StudyDescription = "Market Generated Information: overnight and prior-day highs and lows, prior-day close, RTH open, London open, opening range and initial balance. Use a 24-hour session chart.";

		sc.AutoLoop = 0;
		sc.GraphRegion = 0;
		sc.ValueFormat = VALUEFORMAT_INHERITED;

		// Needed to read the intraday records of bars that straddle a cutoff.
		sc.MaintainAdditionalChartDataArrays = 1;

		const COLORREF LevelColor = RGB(192, 192, 192);

		MGI_SetSubgraph(sc, SG_ONH, "ONH", LevelColor);
		MGI_SetSubgraph(sc, SG_ONL, "ONL", LevelColor);
		MGI_SetSubgraph(sc, SG_PDH, "PDH", LevelColor);
		MGI_SetSubgraph(sc, SG_PDL, "PDL", LevelColor);
		MGI_SetSubgraph(sc, SG_PDC, "PDC", LevelColor);

		MGI_SetSubgraph(sc, SG_IBH, "IBH", RGB(128, 255, 128));
		MGI_SetSubgraph(sc, SG_IBMID, "IB Mid", RGB(255, 255, 255), LINESTYLE_DASH, false);
		MGI_SetSubgraph(sc, SG_IBL, "IBL", RGB(255, 128, 128));
		MGI_SetSubgraph(sc, SG_IB_EXT_UP, "IB 50%", RGB(0, 255, 0), LINESTYLE_DOT);
		MGI_SetSubgraph(sc, SG_IB_EXT_DN, "IB 50%", RGB(255, 0, 0), LINESTYLE_DOT);

		MGI_SetSubgraph(sc, SG_OPEN, "Open", LevelColor);
		MGI_SetSubgraph(sc, SG_LONDON_OPEN, "London Open", RGB(255, 0, 128));

		MGI_SetSubgraph(sc, SG_ORH, "OR High", RGB(128, 255, 255));
		MGI_SetSubgraph(sc, SG_ORMID, "OR Mid", RGB(255, 255, 128), LINESTYLE_DASH, false);
		MGI_SetSubgraph(sc, SG_ORL, "OR Low", RGB(255, 192, 128));

		Input_GlobexOpenTime.Name = "Globex Open Time (Chart Time Zone)";
		Input_GlobexOpenTime.SetTime(18 * SECONDS_PER_HOUR);

		Input_LondonOpenTime.Name = "London Open Time";
		Input_LondonOpenTime.SetTime(3 * SECONDS_PER_HOUR);

		Input_RTHOpenTime.Name = "RTH Open Time";
		Input_RTHOpenTime.SetTime(9 * SECONDS_PER_HOUR + 30 * SECONDS_PER_MINUTE);

		Input_RTHCloseTime.Name = "RTH Close Time";
		Input_RTHCloseTime.SetTime(16 * SECONDS_PER_HOUR);

		Input_IBExtensionPercent.Name = "IB Extension %";
		Input_IBExtensionPercent.SetDouble(50.0);
		Input_IBExtensionPercent.SetDoubleLimits(1.0, 1000.0);

		Input_OpeningRangeMinutes.Name = "Opening Range Length (Minutes)";
		Input_OpeningRangeMinutes.SetInt(5);
		Input_OpeningRangeMinutes.SetIntLimits(1, 4 * MINUTES_PER_HOUR);

		Input_InitialBalanceMinutes.Name = "Initial Balance Length (Minutes)";
		Input_InitialBalanceMinutes.SetInt(60);
		Input_InitialBalanceMinutes.SetIntLimits(1, 6 * MINUTES_PER_HOUR);

		Input_DaysToDisplay.Name = "Number of Days to Display (0 = All)";
		Input_DaysToDisplay.SetInt(3);
		Input_DaysToDisplay.SetIntLimits(0, 10000);

		return;
	}

	s_MGIData* p_Data = static_cast<s_MGIData*>(sc.GetPersistentPointer(1));

	if (sc.LastCallToFunction)
	{
		delete p_Data;
		sc.SetPersistentPointer(1, nullptr);
		return;
	}

	if (p_Data == nullptr)
	{
		p_Data = new s_MGIData;
		sc.SetPersistentPointer(1, p_Data);
	}
	else if (sc.UpdateStartIndex == 0)
		*p_Data = s_MGIData();

	s_MGIConfig Config;
	Config.GlobexOpenTime = Input_GlobexOpenTime.GetTime();

	auto SinceGlobexOpen = [&](int Time)
	{
		return (Time - Config.GlobexOpenTime + SECONDS_PER_DAY) % SECONDS_PER_DAY;
	};

	Config.LondonOpen = SinceGlobexOpen(Input_LondonOpenTime.GetTime());
	Config.RTHOpen = SinceGlobexOpen(Input_RTHOpenTime.GetTime());
	Config.RTHClose = SinceGlobexOpen(Input_RTHCloseTime.GetTime());
	Config.ORSeconds = Input_OpeningRangeMinutes.GetInt() * SECONDS_PER_MINUTE;
	Config.IBSeconds = Input_InitialBalanceMinutes.GetInt() * SECONDS_PER_MINUTE;
	Config.IBExtension = Input_IBExtensionPercent.GetDouble() / 100.0;

	if (sc.UpdateStartIndex == 0)
	{
		SCString ExtensionName;
		ExtensionName.Format("IB %g%%", Input_IBExtensionPercent.GetDouble());
		sc.Subgraph[SG_IB_EXT_UP].Name = ExtensionName;
		sc.Subgraph[SG_IB_EXT_DN].Name = ExtensionName;
	}

	const int DaysToDisplay = Input_DaysToDisplay.GetInt();
	s_MGIState& State = p_Data->State;
	std::vector<int>& DayStarts = p_Data->DayStartIndices;

	// Closed bars are applied once and kept. The last bar is still forming,
	// so it is evaluated on a copy of the state on every update.
	for (int BarIndex = p_Data->CommittedThroughIndex + 1; BarIndex < sc.ArraySize; ++BarIndex)
	{
		if (BarIndex == sc.ArraySize - 1)
		{
			s_MGIState FormingBarState = State;
			MGI_ApplyBar(sc, Config, BarIndex, FormingBarState);
			break;
		}

		const int PriorTradingDay = State.TradingDay;
		MGI_ApplyBar(sc, Config, BarIndex, State);
		p_Data->CommittedThroughIndex = BarIndex;

		if (State.TradingDay == PriorTradingDay)
			continue;

		// A new day started on this bar. Clear the oldest day if there are
		// now more days than should be displayed.
		DayStarts.push_back(BarIndex);

		if (DaysToDisplay > 0 && static_cast<int>(DayStarts.size()) > DaysToDisplay)
		{
			for (int SubgraphIndex = 0; SubgraphIndex < MGI_NUM_SUBGRAPHS; ++SubgraphIndex)
			{
				for (int OldIndex = DayStarts[0]; OldIndex < DayStarts[1]; ++OldIndex)
					sc.Subgraph[SubgraphIndex][OldIndex] = 0;
			}

			DayStarts.erase(DayStarts.begin());
		}
	}
}
}  // namespace study_DailyMGI

// ==========================================================================
// Anchored VbP
// ==========================================================================
namespace study_AnchoredVbP {
// ----- AnchoredVbP/AnchoredVbP.cpp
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

// (moved to top) #include "sierrachart.h"

// (moved to top) #include <math.h>
// (moved to top) #include <stdint.h>
// (moved to top) #include <string.h>
// (moved to top) #include <vector>

// (replaced by the shared SCDLLName) SCDLLName("MishMashTrader Studies: Anchored VbP")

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
}  // namespace study_AnchoredVbP

// ==========================================================================
// RTH VWAP
// ==========================================================================
namespace study_RTHVWAP {
// ----- RTHVWAP/RTHVWAP.cpp
// RTH VWAP: a VWAP with standard deviation bands that resets at the RTH open
// and only counts RTH bars, drawn on a 24-hour (ETH) chart.
//
// It does the same calculation as Sierra's built-in Volume Weighted Average
// Price study (Studies3.cpp), with the same four band methods (VWAP Variance,
// Fixed Offset, Standard Deviation, Percentage) and the same Input Data,
// Volume Type and Base On Underlying Data inputs. The only difference is which
// bars are counted: a bar is in RTH when its start time is at or after the RTH
// open and before the RTH close. So the values match a built-in VWAP on an
// RTH-only chart of the same symbol, without needing that second chart.
//
// - The VWAP resets on the first RTH bar of each day.
// - Outside RTH it draws nothing, or, with Outside RTH set to Hold Last RTH
//   Values, it carries the last RTH values across the overnight session.
// - RTH times come from the RTH Open / Close inputs (9:30 to 16:00 by
//   default, in the chart's time zone), or from the chart's day session times.
// - An open later than the close (a window across midnight) works too.
//
// Running sums are kept in doubles between calls, and only the last bar is
// recalculated on each update.

// (moved to top) #include "sierrachart.h"

// (replaced by the shared SCDLLName) SCDLLName("MishMashTrader Studies: RTH VWAP")

enum RTHVWAPBandMethodEnum
{
	RTHVWAP_BANDS_VWAP_VARIANCE = 0,
	RTHVWAP_BANDS_FIXED_OFFSET,
	RTHVWAP_BANDS_STANDARD_DEVIATION,
	RTHVWAP_BANDS_PERCENTAGE
};

enum RTHVWAPTimesEnum
{
	RTHVWAP_TIMES_INPUTS = 0,
	RTHVWAP_TIMES_CHART_DAY_SESSION
};

enum RTHVWAPOutsideEnum
{
	RTHVWAP_OUTSIDE_HIDE = 0,
	RTHVWAP_OUTSIDE_HOLD
};

// Sums for the RTH session so far.
struct RTHVWAPSums
{
	double PriceTimesVolume = 0;
	double PriceSquaredTimesVolume = 0;
	double Volume = 0;
	double VarianceTimesVolume = 0;  // sum of (price - VWAP)^2 * volume, for VWAP Variance
	int SessionStartIndex = -1;      // first bar of the session, -1 before any RTH bar
};

struct RTHVWAPSettings
{
	int OpenSeconds = 0;   // time of day, inclusive
	int CloseSeconds = 0;  // time of day, exclusive
	int InputDataIndex = SC_LAST;
	int VolumeType = 0;    // 0 total, 1 bid, 2 ask
	bool UseUnderlying = false;
};

/*==========================================================================*/
// Is the bar inside RTH, and which RTH day does it belong to.
bool RTHVWAP_InRTH(SCStudyInterfaceRef sc, const RTHVWAPSettings& Settings, const int Index, int& r_SessionDate)
{
	const SCDateTime BarTime = sc.BaseDateTimeIn[Index];
	const int Seconds = BarTime.GetTimeInSecondsWithoutMilliseconds();
	r_SessionDate = BarTime.GetDate();

	if (Settings.OpenSeconds == Settings.CloseSeconds)
		return false;

	if (Settings.OpenSeconds < Settings.CloseSeconds)
		return Seconds >= Settings.OpenSeconds && Seconds < Settings.CloseSeconds;

	// Window across midnight: the part after midnight belongs to the day before.
	if (Seconds >= Settings.OpenSeconds)
		return true;
	if (Seconds < Settings.CloseSeconds)
	{
		r_SessionDate -= 1;
		return true;
	}
	return false;
}

/*==========================================================================*/
// Adds bar Index to the sums, resetting them first if the bar starts a new RTH
// session. Returns false if the bar is outside RTH (the sums are unchanged).
// With UseUnderlying, the caller checks that Volume at Price data is ready.
bool RTHVWAP_AddBar(SCStudyInterfaceRef sc, const RTHVWAPSettings& Settings, const int Index, RTHVWAPSums& r_Sums)
{
	int SessionDate = 0;
	if (!RTHVWAP_InRTH(sc, Settings, Index, SessionDate))
		return false;

	bool NewSession = (Index == 0 || r_Sums.SessionStartIndex < 0);
	if (!NewSession)
	{
		int PriorDate = 0;
		const bool PriorInRTH = RTHVWAP_InRTH(sc, Settings, Index - 1, PriorDate);
		NewSession = !PriorInRTH || PriorDate != SessionDate;
	}

	double BarPriceTimesVolume = 0;
	double BarPriceSquaredTimesVolume = 0;
	double BarVolume = 0;

	const double CurrentPrice = sc.BaseDataIn[Settings.InputDataIndex][Index];

	if (Settings.UseUnderlying)
	{
		const s_VolumeAtPriceV2* p_VolumeAtPrice = nullptr;
		const int NumElements = sc.VolumeAtPriceForBars->GetSizeAtBarIndex(Index);
		for (int VAPIndex = 0; VAPIndex < NumElements; ++VAPIndex)
		{
			if (!sc.VolumeAtPriceForBars->GetVAPElementAtIndex(Index, VAPIndex, &p_VolumeAtPrice) || p_VolumeAtPrice == nullptr)
				continue;

			const double Price = p_VolumeAtPrice->PriceInTicks * sc.TickSize;

			double VolumeToUse = 0;
			if (Settings.VolumeType == 1)
				VolumeToUse = p_VolumeAtPrice->GetBidVolume();
			else if (Settings.VolumeType == 2)
				VolumeToUse = p_VolumeAtPrice->GetAskVolume();
			else
				VolumeToUse = p_VolumeAtPrice->GetVolume();

			BarPriceTimesVolume += Price * VolumeToUse;
			BarPriceSquaredTimesVolume += Price * Price * VolumeToUse;
			BarVolume += VolumeToUse;
		}
	}
	else
	{
		BarVolume = sc.Volume[Index];
		BarPriceTimesVolume = CurrentPrice * BarVolume;
		BarPriceSquaredTimesVolume = CurrentPrice * CurrentPrice * BarVolume;
	}

	if (NewSession)
	{
		r_Sums = RTHVWAPSums();
		r_Sums.SessionStartIndex = Index;
	}

	r_Sums.PriceTimesVolume += BarPriceTimesVolume;
	r_Sums.PriceSquaredTimesVolume += BarPriceSquaredTimesVolume;
	r_Sums.Volume += BarVolume;

	// As the built-in study: the bar's price against the VWAP including this
	// bar, weighted by the bar's total volume.
	if (r_Sums.Volume != 0)
	{
		const double VWAP = r_Sums.PriceTimesVolume / r_Sums.Volume;
		r_Sums.VarianceTimesVolume += (CurrentPrice - VWAP) * (CurrentPrice - VWAP) * sc.Volume[Index];
	}

	return true;
}

/*==========================================================================*/
SCSFExport scsf_MMT_RTHVWAP(SCStudyInterfaceRef sc)
{
	SCSubgraphRef Subgraph_VWAP = sc.Subgraph[0];
	SCFloatArrayRef Array_StdDev = Subgraph_VWAP.Arrays[0];

	// Bands: Top Band N is sc.Subgraph[2N - 1], Bottom Band N is sc.Subgraph[2N].
	const int NumBands = 4;
	auto Subgraph_Top = [&](const int Band) -> SCSubgraphRef { return sc.Subgraph[1 + 2 * Band]; };
	auto Subgraph_Bottom = [&](const int Band) -> SCSubgraphRef { return sc.Subgraph[2 + 2 * Band]; };

	SCInputRef Input_SessionTimes = sc.Input[0];
	SCInputRef Input_RTHOpen = sc.Input[1];
	SCInputRef Input_RTHClose = sc.Input[2];
	SCInputRef Input_OutsideRTH = sc.Input[3];
	SCInputRef Input_InputData = sc.Input[4];
	SCInputRef Input_VolumeType = sc.Input[5];
	SCInputRef Input_BaseOnUnderlying = sc.Input[6];
	SCInputRef Input_BandMethod = sc.Input[7];
	auto Input_BandMultiplier = [&](const int Band) -> SCInputRef { return sc.Input[8 + Band]; };

	if (sc.SetDefaults)
	{
		sc.GraphName = "RTH VWAP";
		sc.StudyDescription = "VWAP with standard deviation bands that resets at the RTH open and counts only RTH bars, for a 24-hour chart. Same calculation and band methods as the built-in Volume Weighted Average Price study on an RTH-only chart.";
		sc.GraphRegion = 0;
		sc.AutoLoop = 0;
		sc.DrawZeros = 0;
		sc.ValueFormat = VALUEFORMAT_INHERITED;
		sc.ScaleRangeType = SCALE_SAMEASREGION;

		Subgraph_VWAP.Name = "RTH VWAP";
		Subgraph_VWAP.DrawStyle = DRAWSTYLE_LINE_SKIP_ZEROS;
		Subgraph_VWAP.LineStyle = LINESTYLE_SOLID;
		Subgraph_VWAP.LineWidth = 2;
		Subgraph_VWAP.PrimaryColor = RGB(128, 0, 128);
		Subgraph_VWAP.DrawZeros = 0;

		// Band 1 hidden, Band 3 in the Alternate style, all bands width 1.
		// Line Skip Zeros, so a line ends at the RTH close instead of joining
		// the next RTH open across the empty overnight bars.
		const unsigned int BandDrawStyles[NumBands] = { DRAWSTYLE_IGNORE, DRAWSTYLE_LINE_SKIP_ZEROS, DRAWSTYLE_LINE_SKIP_ZEROS, DRAWSTYLE_LINE_SKIP_ZEROS };
		const SubgraphLineStyles BandLineStyles[NumBands] = { LINESTYLE_SOLID, LINESTYLE_SOLID, LINESTYLE_ALTERNATE, LINESTYLE_SOLID };

		for (int Band = 0; Band < NumBands; ++Band)
		{
			SCString TopName, BottomName;
			TopName.Format("RTH Top Band %d", Band + 1);
			BottomName.Format("RTH Bottom Band %d", Band + 1);

			Subgraph_Top(Band).Name = TopName;
			Subgraph_Bottom(Band).Name = BottomName;

			for (int Side = 0; Side < 2; ++Side)
			{
				SCSubgraphRef Subgraph = Side == 0 ? Subgraph_Top(Band) : Subgraph_Bottom(Band);
				Subgraph.DrawStyle = BandDrawStyles[Band];
				Subgraph.LineStyle = BandLineStyles[Band];
				Subgraph.LineWidth = 1;
				Subgraph.PrimaryColor = RGB(255, 128, 64);
				Subgraph.DrawZeros = 0;
			}
		}

		Input_SessionTimes.Name = "RTH Times From";
		Input_SessionTimes.SetCustomInputStrings("RTH Open / Close Inputs;Chart's Day Session Times");
		Input_SessionTimes.SetCustomInputIndex(RTHVWAP_TIMES_INPUTS);
		Input_SessionTimes.SetDescription("RTH Open / Close Inputs uses the two times below. Chart's Day Session Times uses the Start and End Time of the day session in Chart Settings >> Session Times.");

		Input_RTHOpen.Name = "RTH Open Time";
		Input_RTHOpen.SetTime(9 * SECONDS_PER_HOUR + 30 * SECONDS_PER_MINUTE);
		Input_RTHOpen.SetDescription("The VWAP resets on the first bar starting at or after this time. In the chart's time zone.");

		Input_RTHClose.Name = "RTH Close Time";
		Input_RTHClose.SetTime(16 * SECONDS_PER_HOUR);
		Input_RTHClose.SetDescription("Bars starting at or after this time are not counted. In the chart's time zone.");

		Input_OutsideRTH.Name = "Outside RTH";
		Input_OutsideRTH.SetCustomInputStrings("Draw Nothing;Hold Last RTH Values");
		Input_OutsideRTH.SetCustomInputIndex(RTHVWAP_OUTSIDE_HIDE);
		Input_OutsideRTH.SetDescription("Draw Nothing leaves the overnight session empty. Hold Last RTH Values carries the last RTH VWAP and bands across it until the next RTH open.");

		Input_InputData.Name = "Input Data";
		Input_InputData.SetInputDataIndex(SC_LAST);

		Input_VolumeType.Name = "Volume Type to Use";
		Input_VolumeType.SetCustomInputStrings("Total Volume;Bid Volume;Ask Volume");
		Input_VolumeType.SetCustomInputIndex(0);
		Input_VolumeType.SetDescription("Only used with Base On Underlying Data.");

		Input_BaseOnUnderlying.Name = "Base On Underlying Data";
		Input_BaseOnUnderlying.SetYesNo(1);
		Input_BaseOnUnderlying.SetDescription("Yes uses each traded price and its volume (Volume at Price data), like the built-in study's input. No uses the bar's Input Data price and volume.");

		Input_BandMethod.Name = "Std. Deviation Band Calculation Method";
		Input_BandMethod.SetCustomInputStrings("VWAP Variance;Fixed Offset;Standard Deviation;Percentage");
		Input_BandMethod.SetCustomInputIndex(RTHVWAP_BANDS_VWAP_VARIANCE);

		const double DefaultMultipliers[NumBands] = { 0.5, 1.0, 1.5, 2.0 };
		for (int Band = 0; Band < NumBands; ++Band)
		{
			SCString Name;
			Name.Format("Band %d Std. Deviation Multiplier/Fixed Offset", Band + 1);
			Input_BandMultiplier(Band).Name = Name;
			Input_BandMultiplier(Band).SetDouble(DefaultMultipliers[Band]);
		}

		return;
	}

	// Sums through the bar before NextIndex. Only completed bars are added, so
	// the last bar can be recalculated from them on every update.
	double& r_PriceTimesVolume = sc.GetPersistentDouble(1);
	double& r_PriceSquaredTimesVolume = sc.GetPersistentDouble(2);
	double& r_Volume = sc.GetPersistentDouble(3);
	double& r_VarianceTimesVolume = sc.GetPersistentDouble(4);
	int& r_SessionStartIndex = sc.GetPersistentInt(1);
	int& r_NextIndex = sc.GetPersistentInt(2);

	RTHVWAPSettings Settings;
	if (Input_SessionTimes.GetIndex() == RTHVWAP_TIMES_CHART_DAY_SESSION)
	{
		Settings.OpenSeconds = sc.StartTime1;
		Settings.CloseSeconds = (sc.EndTime1 + 1) % SECONDS_PER_DAY;  // Sierra's end time is the last second in the session
	}
	else
	{
		Settings.OpenSeconds = Input_RTHOpen.GetTime();
		Settings.CloseSeconds = Input_RTHClose.GetTime();
	}
	Settings.InputDataIndex = Input_InputData.GetInputDataIndex();
	Settings.VolumeType = Input_VolumeType.GetIndex();
	Settings.UseUnderlying = Input_BaseOnUnderlying.GetYesNo() != 0;

	const bool HoldOutside = Input_OutsideRTH.GetIndex() == RTHVWAP_OUTSIDE_HOLD;
	const int BandMethod = Input_BandMethod.GetIndex();

	if (sc.IsFullRecalculation)
	{
		if (Settings.UseUnderlying)
		{
			if (sc.MaintainVolumeAtPriceData == 0)
			{
				sc.MaintainVolumeAtPriceData = 1;
				sc.FlagToReloadChartData = 1;
			}
		}
		else
			sc.MaintainVolumeAtPriceData = 0;
	}

	int StartIndex = sc.UpdateStartIndex;
	if (StartIndex == 0 || StartIndex < r_NextIndex || r_NextIndex > sc.ArraySize)
	{
		StartIndex = 0;
		r_PriceTimesVolume = 0;
		r_PriceSquaredTimesVolume = 0;
		r_Volume = 0;
		r_VarianceTimesVolume = 0;
		r_SessionStartIndex = -1;
		r_NextIndex = 0;
	}

	RTHVWAPSums Sums;
	Sums.PriceTimesVolume = r_PriceTimesVolume;
	Sums.PriceSquaredTimesVolume = r_PriceSquaredTimesVolume;
	Sums.Volume = r_Volume;
	Sums.VarianceTimesVolume = r_VarianceTimesVolume;
	Sums.SessionStartIndex = r_SessionStartIndex;

	auto SaveSums = [&]()
	{
		r_PriceTimesVolume = Sums.PriceTimesVolume;
		r_PriceSquaredTimesVolume = Sums.PriceSquaredTimesVolume;
		r_Volume = Sums.Volume;
		r_VarianceTimesVolume = Sums.VarianceTimesVolume;
		r_SessionStartIndex = Sums.SessionStartIndex;
	};

	auto ClearBar = [&](const int Index)
	{
		Subgraph_VWAP[Index] = 0;
		Array_StdDev[Index] = 0;
		for (int Band = 0; Band < NumBands; ++Band)
		{
			Subgraph_Top(Band)[Index] = 0;
			Subgraph_Bottom(Band)[Index] = 0;
		}
	};

	// As the built-in study: wait until Volume at Price data covers every bar.
	if (Settings.UseUnderlying
		&& (sc.VolumeAtPriceForBars == nullptr
			|| static_cast<int>(sc.VolumeAtPriceForBars->GetNumberOfBars()) < sc.ArraySize))
		return;

	for (int Index = StartIndex; Index < sc.ArraySize; ++Index)
	{
		// Add completed bars before this one to the saved sums.
		for (; r_NextIndex < Index; ++r_NextIndex)
			RTHVWAP_AddBar(sc, Settings, r_NextIndex, Sums);
		SaveSums();

		// This bar, on a copy, so the last bar can change on the next update.
		RTHVWAPSums BarSums = Sums;
		const bool InRTH = RTHVWAP_AddBar(sc, Settings, Index, BarSums);

		if (!InRTH)
		{
			if (HoldOutside && Index > 0)
			{
				Subgraph_VWAP[Index] = Subgraph_VWAP[Index - 1];
				Array_StdDev[Index] = Array_StdDev[Index - 1];
				for (int Band = 0; Band < NumBands; ++Band)
				{
					Subgraph_Top(Band)[Index] = Subgraph_Top(Band)[Index - 1];
					Subgraph_Bottom(Band)[Index] = Subgraph_Bottom(Band)[Index - 1];
				}
			}
			else
				ClearBar(Index);
			continue;
		}

		if (BarSums.Volume == 0)
		{
			ClearBar(Index);
			continue;
		}

		const double VWAP = BarSums.PriceTimesVolume / BarSums.Volume;
		Subgraph_VWAP[Index] = static_cast<float>(VWAP);

		double BandDistance = 1.0;
		switch (BandMethod)
		{
			case RTHVWAP_BANDS_FIXED_OFFSET:
				BandDistance = 1.0;
				break;

			case RTHVWAP_BANDS_STANDARD_DEVIATION:
				// As the built-in study: standard deviation of the VWAP line
				// over the session's bars.
				sc.StdDeviation(Subgraph_VWAP, Array_StdDev, Index, Index - BarSums.SessionStartIndex + 1);
				BandDistance = Array_StdDev[Index];
				break;

			case RTHVWAP_BANDS_PERCENTAGE:
				BandDistance = VWAP / 100.0;
				break;

			default:  // VWAP Variance
				BandDistance = sqrt(BarSums.VarianceTimesVolume / BarSums.Volume);
				break;
		}

		for (int Band = 0; Band < NumBands; ++Band)
		{
			const double Offset = Input_BandMultiplier(Band).GetDouble() * BandDistance;
			Subgraph_Top(Band)[Index] = static_cast<float>(VWAP + Offset);
			Subgraph_Bottom(Band)[Index] = static_cast<float>(VWAP - Offset);
		}
	}
}
}  // namespace study_RTHVWAP

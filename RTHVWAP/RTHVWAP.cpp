// Copyright (c) 2026 MishMashTrader
// Licensed under the MIT License. See the LICENSE file or https://opensource.org/licenses/MIT
//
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

#include "sierrachart.h"

SCDLLName("MishMashTrader Studies: RTH VWAP")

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

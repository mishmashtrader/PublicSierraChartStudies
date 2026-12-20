# RTH VWAP

Source: [MishMashTraderRTHVWAP.cpp](MishMashTraderRTHVWAP.cpp). Study name in Sierra: **RTH VWAP**, listed under **MishMashTrader Studies** in Add Custom Study.

An RTH-only VWAP with standard deviation bands on a 24-hour (ETH) chart, so you don't need a second RTH chart.

## How it works

It is the same calculation as Sierra's built-in **Volume Weighted Average Price** study, with the same band methods and inputs, but it only counts RTH bars:

- **Reset:** the VWAP starts again on the first bar of each day whose start time is at or after the RTH open (9:30 by default).
- **RTH bars only:** bars starting before the open or at or after the close (16:00 by default) are left out. The values match a built-in VWAP on an RTH-only chart of the same symbol with the same settings.
- **Outside RTH:** nothing is drawn by default. Set **Outside RTH** to *Hold Last RTH Values* to carry the last RTH VWAP and bands across the overnight session until the next open.
- **Live:** only the last bar is recalculated on each update.

Add it next to your normal (ETH) VWAP study to see both.

A bar belongs to RTH by its start time. On a volume or tick chart, a bar that starts at 9:29:58 and ends at 9:30:10 is not counted, the same as on an RTH-only chart, where that bar wouldn't exist.

The subgraphs are in the same order as the built-in study's (VWAP, then Top / Bottom Band 1 to 4), so anything set up to read a built-in VWAP's subgraphs can read this one the same way.

## Inputs

| Input | Default | What it does |
|---|---|---|
| RTH Times From | RTH Open / Close Inputs | *RTH Open / Close Inputs* uses the two times below. *Chart's Day Session Times* uses the day session Start and End Time from **Chart Settings >> Session Times** |
| RTH Open Time | 09:30:00 | In the chart's time zone. The VWAP resets on the first bar starting at or after it |
| RTH Close Time | 16:00:00 | Bars starting at or after it aren't counted. Set 16:15 to include the futures settlement period |
| Outside RTH | Draw Nothing | *Hold Last RTH Values* keeps the last RTH values drawn overnight |
| Input Data | Last | Price used when Base On Underlying Data is No, and for VWAP Variance |
| Volume Type to Use | Total Volume | Bid or Ask Volume only, with Base On Underlying Data |
| Base On Underlying Data | Yes | Uses each traded price and its volume (Volume at Price data), as on your built-in VWAP studies. No uses each bar's price and volume |
| Std. Deviation Band Calculation Method | VWAP Variance | VWAP Variance, Fixed Offset, Standard Deviation or Percentage, the same as the built-in study |
| Band 1 to 4 Std. Deviation Multiplier/Fixed Offset | 0.5, 1, 1.5, 2 | Distance of each band pair from the VWAP |

## Subgraphs

| # | Name | Default look |
|---|---|---|
| SG1 | RTH VWAP | Line Skip Zeros, solid, width 2, purple (RGB 128 0 128) |
| SG2, SG3 | RTH Top / Bottom Band 1 | Ignore (hidden) |
| SG4, SG5 | RTH Top / Bottom Band 2 | Line Skip Zeros, solid, width 1 |
| SG6, SG7 | RTH Top / Bottom Band 3 | Line Skip Zeros, Alternate style, width 1 |
| SG8, SG9 | RTH Top / Bottom Band 4 | Line Skip Zeros, solid, width 1 |

Bands in orange, RGB 255 128 64. Line Skip Zeros makes each line stop at the RTH close; plain Line would join it to the next day's open across the overnight bars.

Change these on the Subgraphs tab. A study already on a chart keeps its current look until you press Reset Defaults.

# MTF VWAP Levels

Weekly, Monthly, Quarterly and Yearly VWAP levels on one chart, read from the other charts in the chartbook. One study on your trading chart replaces a stack of Study Subgraph overlays.

## What it draws

Eight lines for each timeframe (32 in all), grouped by timeframe in the Subgraphs tab:

| Line | Read from the source chart |
|---|---|
| W-VWAP | The VWAP |
| W+1 / W-1 | VWAP Top / Bottom Band 2 (1 standard deviation with the setup below) |
| W+2 / W-2 | VWAP Top / Bottom Band 4 (2 standard deviations) |
| WPVAH / WPVAL | Top / Bottom Band 2 on the last bar of the previous week |
| W-Open | The open of the first bar of the current week |

Monthly (M), Quarterly (Q) and Yearly (Y) work the same way.

Default look: thin lines with the name at the right end. W-VWAP, W+1 and W-1 are drawn as **Line** and the four Open lines as **Dash**, all in the **Alternate** line style, so they show their history across the chart. All the other lines are solid and run from the last bar to the right edge. Weekly is orange, Monthly magenta, Quarterly green and Yearly blue. Change any line in the Subgraphs tab, or set its Draw Style to **Ignore** to hide just that one line.

## Setup

1. Make a chart for each timeframe you want, in the same chartbook, for example a 30-minute chart for Weekly, 2-hour for Monthly, 4-hour for Quarterly and Daily for Yearly.
2. On each one, add the built-in **Volume Weighted Average Price** study with the matching Time Period Type (Weeks, Months, Quarters, Years). Set the band method to **VWAP Variance** with Band 1 to 4 multipliers **0.5 / 1.0 / 1.5 / 2.0**. Bands 2 and 4 must be calculated but don't need to be visible.
3. Add **MTF VWAP Levels** to your trading chart. For each timeframe, pick the chart and then its VWAP study, the same way you would on Sierra's Study Subgraph overlay.
4. Leave **VWAP Study** unpicked for any timeframe you don't use. That timeframe is then off and draws nothing.

All the charts have to be open in the same chartbook.

## Inputs

The inputs are grouped under headings: one group each for Weekly, Monthly, Quarterly and Yearly, then Bands.

| Group | Input | Default | Notes |
|---|---|---|---|
| Weekly / Monthly / Quarterly / Yearly | Enable Current VWAP Levels | Yes | No hides that timeframe's current VWAP, +1 / -1 and +2 / -2, and keeps PVAH, PVAL and the Open. Handy early in a new period, when the current levels sit on top of each other |
| | VWAP Study (Chart / Study) | none | The source chart and its VWAP study. Until both are picked, that timeframe draws nothing. To turn a whole timeframe off, clear its chart (set it to 0) |
| Bands | +1 / -1 Band Number | 2 | Which VWAP band is ±1 standard deviation |
| | +2 / -2 Band Number | 4 | Which VWAP band is ±2 standard deviations |
| | PVAH / PVAL Band Number | 2 | Which band, on the previous period's last bar, is PVAH / PVAL |

If your VWAP bands are set up differently, change the three band-number inputs.

## Good to know

- Each bar takes its value from the source chart's bar that contains its time, the same rule Sierra's Study Subgraph overlays use. So the last bar shows exactly what the source chart shows.
- On historical bars a value is the source bar's value at its close, so the history of a line can be up to one source bar ahead of what you'd have seen live. The current levels aren't affected.
- If a source chart or study can't be found, the Message Log says which timeframe. You may see that once while the chartbook is still loading. It's harmless if the lines then appear.
- It costs very little: it doesn't read volume at price itself, and a timeframe with no VWAP Study picked never reads another chart.

## Install

This study is part of a collection: the collection's combined file and README install every study at once. To build it on its own:

1. Put `MTFVWAPLevels.cpp` in your Sierra Chart **ACS_Source** folder.
2. Choose **Analysis >> Build Custom Studies DLL**, click **Select Files**, choose the file, then **Build >> Remote Build** (or **Remote Build - Standard**).
3. Add **MTF VWAP Levels** from **Analysis >> Studies >> Add Custom Study**. It's under the heading in the file's `SCDLLName` line.

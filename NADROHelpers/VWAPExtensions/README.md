# VWAP Extensions

Carries the previous period's VWAP and bands across the current period, and draws the current period's open, for Sierra Chart's built-in **Volume Weighted Average Price** study.

**Why it exists:** I didn't want to use the ECIVwap study because it isn't maintained or kept up to date. The only thing we really need that Sierra Chart's built-in Volume Weighted Average Price study doesn't have is the previous period's values. So I made this study as an add-on to Sierra's built-in VWAP.

## What it draws

| Line | Value |
|---|---|
| VWAP Extension | The VWAP on the last bar of the previous period |
| Top / Bottom Band 1 to 4 Extension | Each band on the last bar of the previous period |
| Period Open | The open of the current period's first bar, labelled W-Open, M-Open and so on |

- Each line is flat across the period and steps on the bar where the VWAP resets.
- Values are copied from the VWAP study, so they match it exactly, including Base On Underlying Data, the band method and the multipliers.
- The first period on the chart has nothing before it, so nothing is extended there.

## Setup

1. Add the built-in **Volume Weighted Average Price** study, for example Time Period Type **Weeks**, Length **1**.
2. Add **VWAP Extensions** to the same chart and set **VWAP Study** to that VWAP.
3. For two VWAPs on one chart (say weekly and monthly), add one VWAP Extensions for each.

## Inputs

| Input | Default | Notes |
|---|---|---|
| VWAP Study | None | The VWAP study to extend. Its Time Period Type and Length set the periods. Nothing is drawn until one is picked |
| Extend vwap | Yes | |
| Extend stddev #1 to #4 | No / Yes / No / No | Each turns that band's top and bottom extension on or off |
| Show Period Open | Yes | |
| Period Open Label | blank | Blank labels it from the period. Type your own text to override |
| Set All Colors | No | Yes colours every extension line with the colour below |
| All Colors Color | Blue | |

To hide a single line, or change its colour or style, use the study's Subgraphs tab.

## Troubleshooting

- **Message Log says it couldn't read the Time Period inputs:** VWAP Study isn't pointing at a Volume Weighted Average Price study.
- **Lines step on a different bar from the VWAP:** VWAP Study is pointing at a different VWAP from the one you're comparing against.

## Install

This study is part of a collection: the collection's combined file and README install every study at once. To build it on its own:

1. Put `VWAPExtensions.cpp` in your Sierra Chart **ACS_Source** folder.
2. Choose **Analysis >> Build Custom Studies DLL**, click **Select Files**, choose the file, then **Build >> Remote Build** (or **Remote Build - Standard**).
3. Add **VWAP Extensions** from **Analysis >> Studies >> Add Custom Study**. It's under the heading in the file's `SCDLLName` line.

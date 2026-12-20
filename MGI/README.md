# Daily MGI

Plots the day's market generated levels: overnight high and low, prior day high, low and close, initial balance, opening range, the open and the London open.

## Levels

| Level | Shown | How |
|---|---|---|
| ONH, ONL | From the RTH open | High and low from the Globex open to the RTH open |
| PDH, PDL | All day | Prior day's RTH high and low |
| PDC | All day | Prior day's close: the last trade before the RTH close (16:00 ET) |
| IBH, IBL | Once the IB is set | Initial balance high and low |
| IB Mid | Once the IB is set | Halfway between IBH and IBL |
| IB 50% upper / lower | Once the IB is set | IBH + 50% of the IB range, and IBL − 50% |
| Open | From the RTH open | First RTH trade |
| London Open | From the London open | First trade at or after the London open |
| OR High, OR Low | Once the OR is set | Opening range high and low |
| OR Mid | Once the OR is set | Halfway between OR High and OR Low |

The trading day starts at the Globex open, so Sunday evening belongs to Monday, and Monday's PDH, PDL and PDC are Friday's RTH.

Each level is its own subgraph, labelled with its name at the right of the last bar. To hide one, set its Draw Style to Ignore in the study settings. You can change its colour, line style or label there too.

## Setup

1. Use a chart with a **24-hour session**. Any bar type works: time, tick, volume or range.
2. Keep **Intraday Data Storage Time Unit** at 1 tick (Global Settings >> Data/Trade Service Settings) so the session cutoffs are exact.
3. Add **Daily MGI** and check the session times below match your chart's time zone.

## Inputs

| Input | Default |
|---|---|
| Globex Open Time (chart time zone) | 18:00 |
| London Open Time | 03:00 |
| RTH Open Time | 09:30 |
| RTH Close Time | 16:00 |
| IB Extension % | 50 (the label follows it, for example "IB 100%") |
| Opening Range Length (Minutes) | 5 |
| Initial Balance Length (Minutes) | 60 |
| Number of Days to Display (0 = All) | 3 |

The defaults are US Eastern time. If your chart is in Central time, use 17:00 / 02:00 / 08:30 / 15:00. The London open is 03:00 ET most of the year, but moves to 02:00 or 04:00 ET for a week or two in March and October/November, when the US and UK change clocks on different dates.

## Good to know

- Bars that straddle a cutoff (Globex open, London open, RTH open, end of OR and IB, RTH close) are split at the exact time using the chart's tick data, so levels are exact on any bar type.
- The first, partial day on the chart is skipped, so levels start from the first complete day.
- Lines break between days instead of joining.

## Install

This study is part of a collection: the collection's combined file and README install every study at once. To build it on its own:

1. Put `DailyMGI.cpp` in your Sierra Chart **ACS_Source** folder.
2. Choose **Analysis >> Build Custom Studies DLL**, click **Select Files**, choose the file, then **Build >> Remote Build** (or **Remote Build - Standard**).
3. Add **Daily MGI** from **Analysis >> Studies >> Add Custom Study**. It's under the heading in the file's `SCDLLName` line.

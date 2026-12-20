# MishMashTrader Studies for Sierra Chart

Free custom studies for Sierra Chart, shared as source code under the MIT license.

| Study | Shows in Sierra as | What it does |
|---|---|---|
| [Risk Entry](#risk-entry) | Risk Entry | Source: [MishMashTraderRiskEntry.cpp](MishMashTraderRiskEntry.cpp). Study name in Sierra: **Risk Entry**, listed under **MishMashTrader Studies** in Add Custom Study. |
| [VWAP Extensions](#vwap-extensions) | VWAP Extensions | Carries the previous period's VWAP and bands across the current period, and draws the current period's open, for Sierra Chart's built-in **Volume Weighted Average Price** study. |
| [MTF VWAP Levels](#mtf-vwap-levels) | MTF VWAP Levels | Weekly, Monthly, Quarterly and Yearly VWAP levels on one chart, read from the other charts in the chartbook. One study on your trading chart replaces a stack of Study Subgraph overlays. |
| [Daily MGI](#daily-mgi) | Daily MGI | Plots the day's market generated levels: overnight high and low, prior day high, low and close, initial balance, opening range, the open and the London open. |
| [Anchored VbP](#anchored-vbp) | Anchored VbP | An anchored volume and delta profile, anchored by one of five methods and drawn at the right edge of the chart or in a Trade DOM column. |
| [RTH VWAP](#rth-vwap) | RTH VWAP | Source: [MishMashTraderRTHVWAP.cpp](MishMashTraderRTHVWAP.cpp). Study name in Sierra: **RTH VWAP**, listed under **MishMashTrader Studies** in Add Custom Study. |

## Install

There are no prebuilt DLLs. You build the studies yourself with Sierra Chart's **Remote Build**, which compiles on Sierra's servers, so you don't need Visual Studio or any other compiler.

Pick **one** of the two options. Don't use both, or each study shows up twice.

### Option A: just the studies you want

Each study has its own file, in a folder:

| Study | File | Heading in Add Custom Study |
|---|---|---|
| Risk Entry | [`RiskEntry/RiskEntry.cpp`](RiskEntry/RiskEntry.cpp) | MishMashTrader Studies: Risk Entry |
| VWAP Extensions | [`NADROHelpers/VWAPExtensions/VWAPExtensions.cpp`](NADROHelpers/VWAPExtensions/VWAPExtensions.cpp) | MishMashTrader Studies: VWAP Extensions |
| MTF VWAP Levels | [`NADROHelpers/MTFVWAPLevels/MTFVwapLevels.cpp`](NADROHelpers/MTFVWAPLevels/MTFVwapLevels.cpp) | MishMashTrader Studies: MTF VWAP Levels |
| Daily MGI | [`MGI/DailyMGI.cpp`](MGI/DailyMGI.cpp) | MishMashTrader Studies: Daily MGI |
| Anchored VbP | [`AnchoredVbP/AnchoredVbP.cpp`](AnchoredVbP/AnchoredVbP.cpp) | MishMashTrader Studies: Anchored VbP |
| RTH VWAP | [`RTHVWAP/RTHVWAP.cpp`](RTHVWAP/RTHVWAP.cpp) | MishMashTrader Studies: RTH VWAP |

1. Download the .cpp file and put it straight into your Sierra Chart **ACS_Source** folder (for example `C:\SierraChart\ACS_Source`). Only the file is needed, not the folder it's in.
2. In Sierra Chart choose **Analysis >> Build Custom Studies DLL**.
3. Click **Select Files**, choose the file, then choose **Build >> Remote Build** (called **Remote Build - Standard** in newer versions). The window says when the build has finished, or shows the error if it failed.
4. On a chart choose **Analysis >> Studies >> Add Custom Study**, expand the study's heading and add it.

### Option B: all 6 in one file

1. Download [`MishMashTraderStudies.cpp`](MishMashTraderStudies.cpp) and put it in your **ACS_Source** folder.
2. Build it the same way: **Analysis >> Build Custom Studies DLL**, **Select Files**, choose the file, **Build >> Remote Build** (or **Remote Build - Standard**).
3. Add the studies from **Analysis >> Studies >> Add Custom Study >> MishMashTrader Studies**.

If you switch from Option A to Option B later, delete the single-study DLLs (for example `RiskEntry_64.dll`) from your Sierra Chart **Data** folder first. Two copies of a study that sends orders would both act on the same chart.

### If the build or the study doesn't show up

- Remote Build needs Sierra Chart to be logged in with an active account.
- If the DLL is in use from an earlier build, choose **Build >> Release All DLLs and Deny Load** in the Build window, build again, then **Build >> Allow Load DLLs**.
- The Build window shows any error with the file and line it came from.

---

## Risk Entry

Source: [MishMashTraderRiskEntry.cpp](MishMashTraderRiskEntry.cpp). Study name in Sierra: **Risk Entry**, listed under **MishMashTrader Studies** in Add Custom Study.

A hotkey-driven trade entry: the size is set so that a stop beyond the most recent swing risks a fixed dollar amount, with up to 4 limit targets at R multiples.

### What it does

Hotkeys drive it (Ctrl+Shift plus a letter by default, all set in the inputs):

- **Change Direction** (Ctrl+Shift+J) switches between **LONG** and **SHORT**. It starts as LONG every time the study or Chartbook loads. The status box shows the current side.
- **Execute** (Ctrl+Shift+E) sends the order for the selected side.
- **Execute 0.5X** (Ctrl+Shift+X) does the same with the stop twice as far from the entry as the stop line. The risk amount stays the same, so you get half the size, rounded down (5 contracts becomes 2), and the targets are R multiples of the wider stop. If Execute would send only 1 contract, 0.5X refuses the entry. The status box shows the normal plan only; the Message Log line says "Buy 0.5X" or "Sell 0.5X".
- **Add 1** (Ctrl+Shift+K) works only while you're in a position with a working stop. It buys (long) or sells (short) 1 contract at market, and Sierra adds it to your existing targets and stop (scale in), so no new bracket is placed and the stop and targets stay where you have them. Size isn't checked against the Risk Amount.
- **Reduce 1** (Ctrl+Shift+M) takes 1 contract off the bracket, then closes it at market. The target with the most contracts loses 1 (the nearest one on a tie), and so does its own stop, or a common stop is set to the new position size. When every target has 1 contract, the nearest target is moved to the market so it fills, like a target being hit; nothing is canceled, because canceling one order of a Stop All bracket cancels every stop. The bracket changes first, so the stop is never bigger than the position. The study does this itself because Sierra doesn't scale the bracket out for an order sent by a study. It refuses on a 1-contract position: flatten that instead.
- Which target Add 1 grows is Sierra's choice. The Trade Copier copies whichever target changed, for Add 1 and Reduce 1, so the follower matches.

Execute sends one market order with 4 OCO brackets:

1. **Entry price**: Ask for a buy, Bid for a sell (Last if those are empty).
2. **Stop**: finds the most recent swing low (buy) or swing high (sell) at least *Minimum Swing Distance* ticks beyond the entry price. Then places the stop *Stop Offset* ticks beyond it. A swing low is a bar whose low is lower than the *Swing Strength* bars before it and no higher than the same number of bars after it.
   If no swing qualifies within *Maximum Bars to Search Back*, the stop falls back to the lowest low (buy) or highest high (sell) of the last *Bars for Lowest Low / Highest High* bars, including the current one, kept at least *Minimum Swing Distance* beyond price, plus the offset. With the default of 1 bar that is the current candle's low or high, and the status box shows `(no swing, candle low)`; with more bars it shows, for example, `(no swing, 20-bar low)`. Set the input to No to refuse the entry instead.
3. **Size**: `floor(Risk Amount / (stop distance in ticks × $ per tick + commission))`, capped at *Maximum Quantity*. If even 1 contract risks more than the amount, nothing is sent.
4. **Targets**: limit orders at 2R / 4R / 6R / 8R by default (R = entry to stop distance). Quantity split 25% each (Target 4 gets whatever the first three leave). Remainders go to the nearest targets first, so 1 contract → T1, 2 → T1+T2, 5 → 2/1/1/1. Targets that end up with 0 contracts are skipped.
5. **Stops**: set by **Use One Common Stop for All Contracts**.
   - **No**: each target is paired OCO with its own stop at the stop price, so you get up to 4 stop orders. Each part of the position scales out on its own and the stops shrink as targets fill.
   - **Yes** (default): one Sierra "Stop All" order covers the whole position. Its quantity drops as each target fills, and if it is hit it closes everything and cancels the remaining targets.

### Draggable stop lines

The stop for the selected side is drawn as a horizontal line labelled **Long Stop** or **Short Stop**. Only that side's line is shown, and toggling sides removes the other line, which then starts again from the swing.

- While you leave a line alone, it follows the swing automatically.
- Execute always uses the price the line is showing when you press. If a new pivot confirms at that moment, the line moves afterwards, but the order uses the stop you saw.
- Drag a line (or double-click it and type a price) and it stays where you put it. Size and targets then use that price. The status box shows `Stop 5004.00 (line)` so you can tell it's manual.
- **Default Stop** (Ctrl+Shift+R) sends the line back to the swing. It also resets after each entry is sent, unless you turn that input off.
- Deleting a line also sends it back to the swing; the study redraws it.
- If a dragged line ends up on the wrong side of price (a long stop above the Ask), Execute refuses the entry and says why.
- The line stays on the chart even when the entry can't be sent, for example when 1 contract risks more than the Risk Amount. Drag it closer until the risk fits and the status box shows the size.
- Set **Use Draggable Stop Lines** to No to go back to fixed, non-editable lines.

A status box shows the selected side and what Execute would send, for example `Mode: LONG` / `Buy: 6 @ ~5012.25  Stop 5006.50  Risk $172.50`. The box also says whether orders go to **Simulation** or **LIVE**. Every send or rejection is written to the Message Log, with the target prices and split.

### While in a position

As soon as the chart's symbol has an open position:

- The stop line is removed. Your working stop order is the stop now. The line comes back once you're flat.
- The status box switches to the position:
  `Position: LONG 4 @ 29722.25` / `Stop 29686.50 x4  Risk $286.00 (-1.0R)` / `Open P/L $40.00 (+0.14R)`.
  The stop's R and risk update if you move it (at breakeven it reads 0.0R and $0.00), and its quantity drops as targets fill.

**How R is measured:** 1R is the distance from your **average fill price** to the **stop sent with the entry**. Slippage therefore shows up in the stop's R value. If the study doesn't know the entry stop (the chart was reopened mid-trade, or the trade was entered some other way), it uses the current working stop instead.

### Inputs

Inputs are shown in these groups, each under a `===== heading =====` row. The heading rows are labels only and do nothing.

| Group | Input | Default |
|---|---|---|
| General | Enabled | Yes |
| | Allow Entry When Position or Orders Exist | No |
| Risk and Size | Risk Amount ($) | 350 |
| | Commission per Contract, Round Trip ($) | 0 |
| | Maximum Quantity | 10 |
| Stop | Swing Strength (Bars Each Side) | 1 |
| | Maximum Bars to Search Back for Swing | 4 |
| | Minimum Swing Distance From Price (Ticks) | 2 |
| | Stop Offset Beyond Swing (Ticks) | 1 |
| | If No Swing Found, Use Lowest Low / Highest High | Yes |
| | Bars for Lowest Low / Highest High | 1 (the current candle) |
| | Use One Common Stop for All Contracts | Yes |
| | Use Draggable Stop Lines | Yes |
| | Reset Stop Line to Swing After Entry | Yes |
| Targets | Target 1 / 2 / 3 / 4 (R Multiple) | 2 / 4 / 6 / 8 |
| | Target 1 % / 2 % / 3 % of Quantity | 25 / 25 / 25 (Target 4 gets the rest) |
| Hotkeys | Hotkey Modifier | Ctrl+Shift (or Ctrl, Shift, Alt, Ctrl+Alt, Alt+Shift, None) |
| | Key: Change Direction / Execute / Execute 0.5X / Add 1 / Reduce 1 / Default Stop | J / E / X / K / M / R (any letter A to Z, F1 to F12, or Off) |
| Display | Text - Show on Right Side | Yes (top right, right-aligned; No puts it top left) |
| | Text position from edge / from bottom | 5 / 95 |
| | Number of Bars to Draw Stop Lines (Fixed Lines Only) | 20 |

The `(In:n)` numbers Sierra shows next to each name are not in order. They were kept the same so settings already saved on a chart carry over.

### Hotkeys

1. Click into the chart, then press the hotkey. Sierra sends key presses only to the chart that has focus, so you can have Risk Entry on as many charts and chartbooks as you like: only the chart you're on acts, with its own direction and stop line.
2. Hiding the study (Hide Study in Study Settings) turns its hotkeys off. A press while hidden only adds a line to the Message Log.
3. Check your keys don't clash in **Global Settings >> Customize Keyboard Shortcuts**. A Sierra shortcut on the same keys can take the press first. Change the keys in the study's Hotkeys inputs if needed.
4. Turn on **Trade >> Auto Trading Enabled - Global** and **- Chart**. Leave **Trade Simulation Mode On** until you have tested it.

Execute, Execute 0.5X, Add 1 and Reduce 1 ignore a second press within 1 second, so holding a key down (Windows repeats it) can't send a second order. The Message Log says when a press was ignored.

### Behaviour to know

- Orders follow the global **Trade Simulation Mode** switch, so they go live as soon as simulation is off.
- By default it refuses to enter if you already have a position or working orders on the chart symbol.
- Targets and stops are absolute prices calculated from the Ask/Bid at the moment you press. With slippage, the real R-multiples will be slightly off.
- The swing is found on the chart's bars, including the current, unfinished bar as a right-hand neighbour. So the swing it picks depends on the chart timeframe and can change while the bar forms. The stop line shows the stop you would get.
- The stop lines are not saved with the Chartbook. The study recreates them at the swing when the chart opens.
- Test it in simulation first, with your own symbol and settings, before trading live.

---

## VWAP Extensions

Carries the previous period's VWAP and bands across the current period, and draws the current period's open, for Sierra Chart's built-in **Volume Weighted Average Price** study.

**Why it exists:** I didn't want to use the ECIVwap study because it isn't maintained or kept up to date. The only thing we really need that Sierra Chart's built-in Volume Weighted Average Price study doesn't have is the previous period's values. So I made this study as an add-on to Sierra's built-in VWAP.

### What it draws

| Line | Value |
|---|---|
| VWAP Extension | The VWAP on the last bar of the previous period |
| Top / Bottom Band 1 to 4 Extension | Each band on the last bar of the previous period |
| Period Open | The open of the current period's first bar, labelled W-Open, M-Open and so on |

- Each line is flat across the period and steps on the bar where the VWAP resets.
- Values are copied from the VWAP study, so they match it exactly, including Base On Underlying Data, the band method and the multipliers.
- The first period on the chart has nothing before it, so nothing is extended there.

### Setup

1. Add the built-in **Volume Weighted Average Price** study, for example Time Period Type **Weeks**, Length **1**.
2. Add **VWAP Extensions** to the same chart and set **VWAP Study** to that VWAP.
3. For two VWAPs on one chart (say weekly and monthly), add one VWAP Extensions for each.

### Inputs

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

### Troubleshooting

- **Message Log says it couldn't read the Time Period inputs:** VWAP Study isn't pointing at a Volume Weighted Average Price study.
- **Lines step on a different bar from the VWAP:** VWAP Study is pointing at a different VWAP from the one you're comparing against.

---

## MTF VWAP Levels

Weekly, Monthly, Quarterly and Yearly VWAP levels on one chart, read from the other charts in the chartbook. One study on your trading chart replaces a stack of Study Subgraph overlays.

### What it draws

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

### Setup

1. Make a chart for each timeframe you want, in the same chartbook, for example a 30-minute chart for Weekly, 2-hour for Monthly, 4-hour for Quarterly and Daily for Yearly.
2. On each one, add the built-in **Volume Weighted Average Price** study with the matching Time Period Type (Weeks, Months, Quarters, Years). Set the band method to **VWAP Variance** with Band 1 to 4 multipliers **0.5 / 1.0 / 1.5 / 2.0**. Bands 2 and 4 must be calculated but don't need to be visible.
3. Add **MTF VWAP Levels** to your trading chart. For each timeframe, pick the chart and then its VWAP study, the same way you would on Sierra's Study Subgraph overlay.
4. Leave **VWAP Study** unpicked for any timeframe you don't use. That timeframe is then off and draws nothing.

All the charts have to be open in the same chartbook.

### Inputs

The inputs are grouped under headings: one group each for Weekly, Monthly, Quarterly and Yearly, then Bands.

| Group | Input | Default | Notes |
|---|---|---|---|
| Weekly / Monthly / Quarterly / Yearly | Enable Current VWAP Levels | Yes | No hides that timeframe's current VWAP, +1 / -1 and +2 / -2, and keeps PVAH, PVAL and the Open. Handy early in a new period, when the current levels sit on top of each other |
| | VWAP Study (Chart / Study) | none | The source chart and its VWAP study. Until both are picked, that timeframe draws nothing. To turn a whole timeframe off, clear its chart (set it to 0) |
| Bands | +1 / -1 Band Number | 2 | Which VWAP band is ±1 standard deviation |
| | +2 / -2 Band Number | 4 | Which VWAP band is ±2 standard deviations |
| | PVAH / PVAL Band Number | 2 | Which band, on the previous period's last bar, is PVAH / PVAL |

If your VWAP bands are set up differently, change the three band-number inputs.

### Good to know

- Each bar takes its value from the source chart's bar that contains its time, the same rule Sierra's Study Subgraph overlays use. So the last bar shows exactly what the source chart shows.
- On historical bars a value is the source bar's value at its close, so the history of a line can be up to one source bar ahead of what you'd have seen live. The current levels aren't affected.
- If a source chart or study can't be found, the Message Log says which timeframe. You may see that once while the chartbook is still loading. It's harmless if the lines then appear.
- It costs very little: it doesn't read volume at price itself, and a timeframe with no VWAP Study picked never reads another chart.

---

## Daily MGI

Plots the day's market generated levels: overnight high and low, prior day high, low and close, initial balance, opening range, the open and the London open.

### Levels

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

### Setup

1. Use a chart with a **24-hour session**. Any bar type works: time, tick, volume or range.
2. Keep **Intraday Data Storage Time Unit** at 1 tick (Global Settings >> Data/Trade Service Settings) so the session cutoffs are exact.
3. Add **Daily MGI** and check the session times below match your chart's time zone.

### Inputs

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

### Good to know

- Bars that straddle a cutoff (Globex open, London open, RTH open, end of OR and IB, RTH close) are split at the exact time using the chart's tick data, so levels are exact on any bar type.
- The first, partial day on the chart is skipped, so levels start from the first complete day.
- Lines break between days instead of joining.

---

## Anchored VbP

An anchored volume and delta profile, anchored by one of five methods and drawn at the right edge of the chart or in a Trade DOM column.

### What it draws

One profile, drawn at the right edge of the chart. It covers the bars from an anchor bar up to the current bar, and the bars grow leftward from the edge.

- **Volume mode**: each bar's length is its volume. With **Color Volume Bars by % of POC** set to Yes, each bar is colored by its volume as a percentage of the POC's, fading from dark grey to near-white at the POC. By default (No), the POC bar is gold, value area bars are blue-grey, and the rest are grey.
- **Delta mode**: each bar's length is |Ask − Bid volume|. Positive delta is blue and negative is red. With **Threshold** above 0, bars whose |delta| is under it are drawn grey.
- **Volume + Delta (Split) mode**: both side by side from a centre line in the middle of the profile width. Delta bars grow left, colored as in Delta mode, and volume bars grow right, colored as in Volume mode. Each side is scaled to its own longest bar on screen. Only the delta side gets numbers, right-aligned against the centre line.
- **Show Numbers** writes the volume (or the signed delta) inside each bar. Every bar over the threshold gets a number, centred on its bar. Where bars are thinner than the text the numbers overlap, so zoom in or lower Font Size to read them.
- **POC**, **VAH** and **VAL** lines run from the anchor to the current bar. All three are hidden by default; to show one, set its Draw Style in the Subgraphs tab (Dash for the gold POC, Line for the others). Hidden, their values can still be used by other studies.

To stack several profiles, add the study again with a different method and set its **VbP Position Offset** to at least the width of the profile to its right.

### Calculation Method

| Method | Anchor | Settings |
|---|---|---|
| Rotation | The most recent swing of at least *Rotation Size* points. The profile keeps growing until price moves the other way by that much, then it re-anchors at the turn. **Swing Mode** 2 anchors one swing further back, 3 two swings back, and so on. Optionally the size grows with volatility (see below). | Rotation Size (50), Swing Mode (1), Scale Size With Volatility (No) |
| Time Based | The start of the current Day, RTH, Globex, Active Session, Week, Month or Quarter | Period (Active Session), session times |
| Rolling Lookback | The first bar of the trading day N days back, counting today | Trading Days (5) |
| Subgraph | The last bar where the chosen study subgraph is non-zero. It re-anchors on the next print. An optional second subgraph also counts. | Anchor Study Subgraph, Second Anchor Study Subgraph |
| Manual Line | A yellow dashed vertical line labelled "VbP Anchor". Drag it to any bar and the profile starts there. It first appears 60 bars back. | Manual Line: Anchor Date-Time |

Time Based periods:

- **Day** runs from the Globex open (18:00) through the RTH close and after.
- **RTH** profiles only RTH bars. During Globex it keeps showing the last RTH session.
- **Globex** profiles only the overnight bars, from the RTH close to the next RTH open. During RTH it keeps showing the overnight session that just ended.
- **Active Session** profiles RTH during RTH and Globex during Globex, so it starts again at each RTH open and close.
- **Week / Month / Quarter** go by trading day, so Sunday evening counts as Monday.

The Rotation zig zag uses bar highs and lows, so a swing is only as precise as the chart's bars.

#### Rotation size that scales with volatility

With **ATR Multiple** above 0, a turn has to be at least the larger of:

- **Rotation Size**, now the minimum, and
- **ATR Multiple** × the average 1-minute range (true range) of the last **ATR Length** completed minutes.

So in a quiet market a 30 point move is a turn, and on a fast morning it takes more. Each bar uses the size known when its first trade came in, so old turns never move. The ATR comes from the chart's own trades, and runs across days with no daily reset.

It reads each trade once, so it costs very little. At 0 (the default), nothing extra is read or computed. It needs tick data (Intraday Data Storage Time Unit = 1 Tick) for an exact ATR; without trade records a bar is used whole, and the Message Log says so once.

### Setup

1. Add **Anchored VbP** to a chart. It turns on the chart's volume at price data itself.
2. Pick a **Calculation Method** and set its inputs (table above).
3. Set **Ticks Per Bar** and **Rotation Size** for the instrument. The defaults suit NQ.

### Inputs

On the Settings and Inputs tab the inputs are grouped under header rows: Anchor, Rotation, Profile, Delta, Split Mode, Position, Bar Style, Numbers, and Volume Colors by % of POC. The header rows hold no setting.

| Input | Default | Notes |
|---|---|---|
| **Anchor** | | |
| Calculation Method | Rotation | Rotation, Time Based, Rolling Lookback, Subgraph, Manual Line |
| Time Based: Period | Active Session | |
| Globex Open / RTH Open / RTH Close Time | 18:00 / 09:30 / 16:00 | Chart time zone. For Central time use 17:00 / 08:30 / 15:00. |
| Rolling Lookback: Trading Days | 5 | Up to 250 |
| Subgraph: Anchor Study Subgraph | none | Pick the study and subgraph whose prints should anchor the profile |
| Subgraph: Second Anchor Study Subgraph (Optional) | none | Used whenever one is set |
| Manual Line: Anchor Date-Time | (set by the line) | Dragging the line updates it, and typing a date-time moves the line. It is saved with the Chartbook, so the line comes back where you left it. |
| **Rotation** | | |
| Rotation Size (Points) | 50 | Scale it to the instrument. |
| Swing Mode (Swings Back to Anchor) | 1 | 1 = most recent swing |
| Scale With Volatility: ATR Multiple (0 = Off) | 0 | Above 0, the turn size is the larger of Rotation Size and this × the 1-minute ATR. 3.3 is a good start. |
| ATR Length (1-Minute Bars) | 30 | Up to 240. Used when the ATR Multiple is above 0 |
| Leg Profile | Current Leg | Current Leg; Current + Previous Leg (the previous leg, from the pivot before the anchor through the anchor bar, takes the usual spot and the current leg is drawn 10 pixels to its left; in a Trade DOM column only the current leg is drawn); or Previous Leg Only (the previous leg in the current profile's place, DOM column included) |
| **Profile** | | |
| Display Mode | Volume + Delta (Split) | Volume, Delta, or Volume + Delta (Split) |
| Ticks Per Bar | 10 | Ticks per profile bar. 6 to 10 suits NQ. |
| Value Area % | 70 | Used for the value area colors and the VAH and VAL lines |
| **Delta** | | |
| Threshold (Delta and Split, 0 = Off) | 25 | Bars under it are grey and get no number. |
| Outlined Box Style Over Threshold | No | Bars over the threshold get a 1 pixel outline in a lighter shade of their color. Rows under 3 pixels tall stay solid. |
| **Split Mode** | | |
| Volume Ticks Per Bar (0 = Same) | 1 | Groups the volume side into rows of this many ticks while the delta side keeps Ticks Per Bar. The POC, VAH and VAL lines then follow the volume rows. |
| Delta Side Width, Volume Side Width (Pixels, 0 = Half) | 0, 0 | Width of each side of the centre line. At 0 a side takes half the Profile Width. On a Trade DOM column the two sides keep their proportions. |
| Gap Between Sides (Pixels) | 6 | Empty space between the centre line and the volume bars. The delta bars and their numbers don't move. 0 = the two sides touch. On a Trade DOM column the gap keeps its pixels. |
| **Position** | | |
| Profile Width (Pixels) | 100 | Length of the longest bar on screen. Scrolling the chart rescales the bars to what is visible. |
| Position Offset (Pixels From Right Edge) | 250 | |
| Right Side Space for Profile (Bars, 0 = Off) | 0 | Keeps that many empty bar spaces at the right edge so the newest candles sit left of the profile. |
| Trade DOM: Draw in Column | Off | General Purpose 1 to 5. See "On the Trade DOM" below. |
| Vertical Adjust (Pixels, + = Down) | 0 | Shifts the profile to line up with price rows |
| **Bar Style** | | |
| Opacity % (100 = Solid) | 100 | Below 100 the bars are dimmed and blended with the candles so they show through. Sierra's drawing has no real transparency, so this blends the colors. It looks right on dark chart backgrounds, but on light ones the bars fade toward white. |
| Outline Bars | No | |
| **Numbers** | | |
| Show Numbers | Yes | Volume or signed delta inside the bars; they overlap where bars are thinner than the text. Split mode shows delta numbers only. |
| Font Size, Text Alignment, Bold Text | 8, Right, No | Numbers use the chart's text font. On delta bars over the threshold they take the second color of the delta color; elsewhere the Text Color tinted toward the bar's color. |
| **Volume Colors by % of POC** | | |
| Color Volume Bars by % of POC | No | Volume and Split modes. Each volume bar fades from the low color to the high color by its volume as a percentage of the POC's. |
| Low Volume Color (0% of POC), High Volume Color (100% of POC) | dark grey, near-white | |

The other profile colors (delta, value area, POC, text and outline) are in the Subgraphs tab, under names starting with "Profile:". The two delta colors each have a second color, which is the text color for numbers on those bars. The anchor line's color, width and style are the "Manual Line: Anchor Line" subgraph, a thin dotted grey by default.

### On the Trade DOM

1. Open a Trade DOM for the symbol.
2. In the DOM's column settings, add a **General Purpose** column and widen it to the profile width you want. Menu names vary by Sierra version, so search the Trade menu for "DOM Columns".
3. Add **Anchored VbP** to the DOM's studies.
4. Set **Trade DOM: Draw in Column** to the column you added. The profile fills that column, and the longest bar on screen spans the full column width.
5. If the bars sit half a row off the DOM prices, adjust **Vertical Adjust**.

Every calculation method works on the DOM. The DOM's bars come from its own chart settings (bar period and days to load), so Time Based, Rolling Lookback and Rotation need enough days loaded. Subgraph anchoring needs the anchor study on the same DOM. With the column set to Off, or if the column isn't on the DOM, the profile draws at the right edge as on a normal chart.

### Good to know

- With **Manual Line**, the profile moves to the line when you release it. Sierra only saves a dragged line's new position on release, so the profile can't follow during the drag. The study receives mouse events from the chart in this mode, but moves and clicks with no new data do no work. Deleting the line redraws it where it was, and switching to another method removes it. The other methods don't receive mouse events.
- To draw candles over the profile, tick Sierra's own **Draw Study Underneath Main Price Graph** box on the study's Settings and Inputs tab. It is off by default.
- Calls with no new trade do no work. When the chart's last bar updates, the study adds only that bar to the stored profile, so the cost per tick stays small however long the profile runs. A full recalculation (changing inputs or reloading) rebuilds it from the anchor.
- The study turns on the chart's volume at price data itself. Without that data it spreads each bar's volume evenly over the bar's range, which makes the profile less precise and the per-price delta rougher.
- The session times are inputs, not the chart's session settings. The Globex open has to come after the RTH close, as it does for CME futures.
- On a weekly, monthly or quarterly profile the oldest period on the chart is usually partial, but only the current one is drawn.

---

## RTH VWAP

Source: [MishMashTraderRTHVWAP.cpp](MishMashTraderRTHVWAP.cpp). Study name in Sierra: **RTH VWAP**, listed under **MishMashTrader Studies** in Add Custom Study.

An RTH-only VWAP with standard deviation bands on a 24-hour (ETH) chart, so you don't need a second RTH chart.

### How it works

It is the same calculation as Sierra's built-in **Volume Weighted Average Price** study, with the same band methods and inputs, but it only counts RTH bars:

- **Reset:** the VWAP starts again on the first bar of each day whose start time is at or after the RTH open (9:30 by default).
- **RTH bars only:** bars starting before the open or at or after the close (16:00 by default) are left out. The values match a built-in VWAP on an RTH-only chart of the same symbol with the same settings.
- **Outside RTH:** nothing is drawn by default. Set **Outside RTH** to *Hold Last RTH Values* to carry the last RTH VWAP and bands across the overnight session until the next open.
- **Live:** only the last bar is recalculated on each update.

Add it next to your normal (ETH) VWAP study to see both.

A bar belongs to RTH by its start time. On a volume or tick chart, a bar that starts at 9:29:58 and ends at 9:30:10 is not counted, the same as on an RTH-only chart, where that bar wouldn't exist.

The subgraphs are in the same order as the built-in study's (VWAP, then Top / Bottom Band 1 to 4), so anything set up to read a built-in VWAP's subgraphs can read this one the same way.

### Inputs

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

### Subgraphs

| # | Name | Default look |
|---|---|---|
| SG1 | RTH VWAP | Line Skip Zeros, solid, width 2, purple (RGB 128 0 128) |
| SG2, SG3 | RTH Top / Bottom Band 1 | Ignore (hidden) |
| SG4, SG5 | RTH Top / Bottom Band 2 | Line Skip Zeros, solid, width 1 |
| SG6, SG7 | RTH Top / Bottom Band 3 | Line Skip Zeros, Alternate style, width 1 |
| SG8, SG9 | RTH Top / Bottom Band 4 | Line Skip Zeros, solid, width 1 |

Bands in orange, RGB 255 128 64. Line Skip Zeros makes each line stop at the RTH close; plain Line would join it to the next day's open across the overnight bars.

Change these on the Subgraphs tab. A study already on a chart keeps its current look until you press Reset Defaults.

---

## License

MIT. See [LICENSE](LICENSE). Use, change and share them freely. These studies are provided as is, with no warranty, and nothing here is trading advice. You are responsible for every order you send.

Sierra Chart's own headers (`sierrachart.h` and the files it includes) are not part of this repo. They come with your Sierra Chart install.

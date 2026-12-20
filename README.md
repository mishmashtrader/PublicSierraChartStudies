# MishMashTrader Studies for Sierra Chart

Free custom studies for Sierra Chart, shared as source code under the MIT license.

| Study | Shows in Sierra as | What it does |
|---|---|---|
| [Risk Entry](#risk-entry) | Risk Entry | Hotkey trade entry sized so a stop beyond the last swing risks a fixed dollar amount, with up to 4 targets at R multiples. |
| [VWAP Extensions](#vwap-extensions) | VWAP Extensions | Carries the previous period's VWAP and bands across the current period, and draws the current period's open, for Sierra Chart's built-in **Volume Weighted Average Price** study. |
| [MTF VWAP Levels](#mtf-vwap-levels) | MTF VWAP Levels | Weekly, Monthly, Quarterly and Yearly VWAP levels on one chart, read from the other charts in the chartbook. One study on your trading chart replaces a stack of Study Subgraph overlays. |
| [Daily MGI](#daily-mgi) | Daily MGI | Plots the day's market generated levels: overnight high and low, prior day high, low and close, initial balance, opening range, the open and the London open. |
| [Anchored VbP](#anchored-vbp) | Anchored VbP | An anchored volume and delta profile, anchored by one of five methods and drawn at the right edge of the chart or in a Trade DOM column. |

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

1. Download the .cpp file and put it straight into your Sierra Chart **ACS_Source** folder (for example `C:\SierraChart\ACS_Source`). Only the file is needed, not the folder it's in.
2. In Sierra Chart choose **Analysis >> Build Custom Studies DLL**.
3. Click **Select Files**, choose the file, then choose **Build >> Remote Build** (called **Remote Build - Standard** in newer versions). The window says when the build has finished, or shows the error if it failed.
4. On a chart choose **Analysis >> Studies >> Add Custom Study**, expand the study's heading and add it.

### Option B: all 5 in one file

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

Hotkey trade entry sized so a stop beyond the last swing risks a fixed dollar amount, with up to 4 targets at R multiples.

**Test it in Trade Simulation Mode first, with your own symbol and settings, before trading live.** Orders follow Sierra's global Simulation Mode switch, so they go live as soon as simulation is off.

### Setup

1. Add **Risk Entry** to your trading chart and set **Risk Amount ($)** and **Maximum Quantity**.
2. Turn on **Trade >> Auto Trading Enabled - Global** and **Trade >> Auto Trading Enabled - Chart**.
3. Check the hotkeys below don't clash with your own shortcuts in **Global Settings >> Customize Keyboard Shortcuts**. A Sierra shortcut on the same keys can take the press first. You can change every key in the study's **Hotkeys** inputs.

### Hotkeys

Click into the chart, then press the key. Sierra sends key presses only to the chart that has focus, so you can have Risk Entry on as many charts as you like and only the chart you're on acts.

| Key (default) | Action |
|---|---|
| Ctrl+Shift+J | **Change Direction**: switch between LONG and SHORT. It starts as LONG each time the chartbook loads. |
| Ctrl+Shift+E | **Execute**: send the entry for the selected side. |
| Ctrl+Shift+X | **Execute 0.5X**: the same, with the stop twice as far away. The risk amount stays the same, so you get half the size (rounded down) and the targets are R multiples of the wider stop. It refuses if Execute would send only 1 contract. |
| Ctrl+Shift+K | **Add 1**: while in a position entered by this study, add 1 contract at market with its own target 0.5R beyond the first target and its own stop at your working stop's price, paired OCO. |
| Ctrl+Shift+R | **Default Stop**: send the stop line back to the swing. |

Execute, Execute 0.5X and Add 1 ignore a second press within 1 second, so holding a key down can't send a second order. The hotkeys are off while the study is hidden (Hide Study in its settings). A press then only adds a line to the Message Log.

### How an entry is built

1. **Entry price**: the Ask for a buy, the Bid for a sell.
2. **Stop**: the most recent swing low (buy) or swing high (sell) at least *Minimum Swing Distance* ticks beyond price, plus *Stop Offset* ticks. A swing low is a bar whose low is lower than the *Swing Strength* bars before it and no higher than the same number of bars after it. If no swing is found within *Maximum Bars to Search Back*, it falls back to the lowest low / highest high of the last 20 bars (or refuses, if you set that input to No).
3. **Size**: `floor(Risk Amount / (stop distance in ticks × $ per tick + commission))`, capped at *Maximum Quantity*. If even 1 contract risks more than the amount, nothing is sent.
4. **Targets**: limit orders at 2R / 4R / 6R / 8R by default, 25% of the size each. Leftover contracts go to the nearest targets first, so 1 contract goes to T1, 2 to T1 and T2, and 5 to 2/1/1/1.
5. **Stops**: by default one "Stop All" order covers the whole position and shrinks as targets fill. Set **Use One Common Stop for All Contracts** to No to pair each target with its own stop instead.

### The stop line

The stop for the selected side is drawn as a line labelled **Long Stop** or **Short Stop**.

- Left alone, it follows the swing.
- Drag it (or double-click it and type a price) and it stays where you put it. Size and targets then use that price, and the status box shows `(line)` after the stop.
- Execute always uses the price the line shows when you press.
- **Default Stop** (Ctrl+Shift+R), deleting the line, or sending an entry puts it back on the swing.
- If a dragged line is on the wrong side of price, Execute refuses and says why.

The status box shows the side, what Execute would send (for example `Buy: 6 @ ~5012.25  Stop 5006.50  Risk $172.50`), and whether orders go to **Simulation** or **LIVE**. Every order and every refusal is written to the Message Log.

### While in a position

The stop line is hidden (your working stop order is the stop now), and the status box shows the position, the stop's risk in dollars and R, and open P/L in dollars and R. 1R is the distance from your average fill price to the stop sent with the entry.

### Inputs

| Group | Input | Default |
|---|---|---|
| General | Enabled | Yes |
| | Allow Entry When Position or Orders Exist | No |
| Risk and Size | Risk Amount ($) | 350 |
| | Commission per Contract, Round Trip ($) | 0 |
| | Maximum Quantity | 10 |
| Stop | Swing Strength (Bars Each Side) | 3 |
| | Maximum Bars to Search Back for Swing | 100 |
| | Minimum Swing Distance From Price (Ticks) | 2 |
| | Stop Offset Beyond Swing (Ticks) | 1 |
| | If No Swing Found, Use Lowest Low / Highest High | Yes |
| | Bars for Lowest Low / Highest High | 20 |
| | Use One Common Stop for All Contracts | Yes |
| | Use Draggable Stop Lines | Yes |
| | Reset Stop Line to Swing After Entry | Yes |
| Targets | Target 1 / 2 / 3 / 4 (R Multiple) | 2 / 4 / 6 / 8 |
| | Target 1 % / 2 % / 3 % of Quantity | 25 / 25 / 25 (Target 4 gets the rest) |
| Hotkeys | Hotkey Modifier | Ctrl+Shift (or Ctrl, Shift, Alt, Ctrl+Alt, Alt+Shift, None) |
| | Key: Change Direction / Execute / Execute 0.5X / Add 1 / Default Stop | J / E / X / K / R (any letter, F1 to F12, or Off) |
| Display | Text - Show on Right Side | Yes |
| | Text position from edge / from bottom | 5 / 95 |
| | Number of Bars to Draw Stop Lines (Fixed Lines Only) | 20 |

### Good to know

- By default it refuses to enter if you already have a position or working orders on the symbol.
- Targets and stops are prices worked out from the Ask/Bid when you press, so slippage moves the real R multiples slightly.
- The swing is found on the chart's own bars, so it depends on the chart's timeframe and can change while the current bar forms. The stop line always shows the stop you'd get.
- The stop line isn't saved with the chartbook. It is redrawn at the swing when the chart opens.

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

## License

MIT. See [LICENSE](LICENSE). Use, change and share them freely. These studies are provided as is, with no warranty, and nothing here is trading advice. You are responsible for every order you send.

Sierra Chart's own headers (`sierrachart.h` and the files it includes) are not part of this repo. They come with your Sierra Chart install.

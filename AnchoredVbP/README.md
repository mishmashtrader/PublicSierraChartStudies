# Anchored VbP

An anchored volume and delta profile, anchored by one of five methods and drawn at the right edge of the chart or in a Trade DOM column.

## What it draws

One profile, drawn at the right edge of the chart. It covers the bars from an anchor bar up to the current bar, and the bars grow leftward from the edge.

- **Volume mode**: each bar's length is its volume. With **Color Volume Bars by % of POC** set to Yes, each bar is colored by its volume as a percentage of the POC's, fading from dark grey to near-white at the POC. By default (No), the POC bar is gold, value area bars are blue-grey, and the rest are grey.
- **Delta mode**: each bar's length is |Ask − Bid volume|. Positive delta is blue and negative is red. With **Threshold** above 0, bars whose |delta| is under it are drawn grey.
- **Volume + Delta (Split) mode**: both side by side from a centre line in the middle of the profile width. Delta bars grow left, colored as in Delta mode, and volume bars grow right, colored as in Volume mode. Each side is scaled to its own longest bar on screen. Only the delta side gets numbers, right-aligned against the centre line.
- **Show Numbers** writes the volume (or the signed delta) inside each bar. Every bar over the threshold gets a number, centred on its bar. Where bars are thinner than the text the numbers overlap, so zoom in or lower Font Size to read them.
- **POC**, **VAH** and **VAL** lines run from the anchor to the current bar. All three are hidden by default; to show one, set its Draw Style in the Subgraphs tab (Dash for the gold POC, Line for the others). Hidden, their values can still be used by other studies.

To stack several profiles, add the study again with a different method and set its **VbP Position Offset** to at least the width of the profile to its right.

## Calculation Method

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

### Rotation size that scales with volatility

With **ATR Multiple** above 0, a turn has to be at least the larger of:

- **Rotation Size**, now the minimum, and
- **ATR Multiple** × the average 1-minute range (true range) of the last **ATR Length** completed minutes.

So in a quiet market a 30 point move is a turn, and on a fast morning it takes more. Each bar uses the size known when its first trade came in, so old turns never move. The ATR comes from the chart's own trades, and runs across days with no daily reset.

It reads each trade once, so it costs very little. At 0 (the default), nothing extra is read or computed. It needs tick data (Intraday Data Storage Time Unit = 1 Tick) for an exact ATR; without trade records a bar is used whole, and the Message Log says so once.

## Setup

1. Add **Anchored VbP** to a chart. It turns on the chart's volume at price data itself.
2. Pick a **Calculation Method** and set its inputs (table above).
3. Set **Ticks Per Bar** and **Rotation Size** for the instrument. The defaults suit NQ.

## Inputs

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

## On the Trade DOM

1. Open a Trade DOM for the symbol.
2. In the DOM's column settings, add a **General Purpose** column and widen it to the profile width you want. Menu names vary by Sierra version, so search the Trade menu for "DOM Columns".
3. Add **Anchored VbP** to the DOM's studies.
4. Set **Trade DOM: Draw in Column** to the column you added. The profile fills that column, and the longest bar on screen spans the full column width.
5. If the bars sit half a row off the DOM prices, adjust **Vertical Adjust**.

Every calculation method works on the DOM. The DOM's bars come from its own chart settings (bar period and days to load), so Time Based, Rolling Lookback and Rotation need enough days loaded. Subgraph anchoring needs the anchor study on the same DOM. With the column set to Off, or if the column isn't on the DOM, the profile draws at the right edge as on a normal chart.

## Good to know

- With **Manual Line**, the profile moves to the line when you release it. Sierra only saves a dragged line's new position on release, so the profile can't follow during the drag. The study receives mouse events from the chart in this mode, but moves and clicks with no new data do no work. Deleting the line redraws it where it was, and switching to another method removes it. The other methods don't receive mouse events.
- To draw candles over the profile, tick Sierra's own **Draw Study Underneath Main Price Graph** box on the study's Settings and Inputs tab. It is off by default.
- Calls with no new trade do no work. When the chart's last bar updates, the study adds only that bar to the stored profile, so the cost per tick stays small however long the profile runs. A full recalculation (changing inputs or reloading) rebuilds it from the anchor.
- The study turns on the chart's volume at price data itself. Without that data it spreads each bar's volume evenly over the bar's range, which makes the profile less precise and the per-price delta rougher.
- The session times are inputs, not the chart's session settings. The Globex open has to come after the RTH close, as it does for CME futures.
- On a weekly, monthly or quarterly profile the oldest period on the chart is usually partial, but only the current one is drawn.

## Install

This study is part of a collection: the collection's combined file and README install every study at once. To build it on its own:

1. Put `AnchoredVbP.cpp` in your Sierra Chart **ACS_Source** folder.
2. Choose **Analysis >> Build Custom Studies DLL**, click **Select Files**, choose the file, then **Build >> Remote Build** (or **Remote Build - Standard**).
3. Add **Anchored VbP** from **Analysis >> Studies >> Add Custom Study**. It's under the heading in the file's `SCDLLName` line.

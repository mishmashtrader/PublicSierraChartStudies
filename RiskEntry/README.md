# Risk Entry

Hotkey trade entry sized so a stop beyond the last swing risks a fixed dollar amount, with up to 4 targets at R multiples.

**Test it in Trade Simulation Mode first, with your own symbol and settings, before trading live.** Orders follow Sierra's global Simulation Mode switch, so they go live as soon as simulation is off.

## Setup

1. Add **Risk Entry** to your trading chart and set **Risk Amount ($)** and **Maximum Quantity**.
2. Turn on **Trade >> Auto Trading Enabled - Global** and **Trade >> Auto Trading Enabled - Chart**.
3. Check the hotkeys below don't clash with your own shortcuts in **Global Settings >> Customize Keyboard Shortcuts**. A Sierra shortcut on the same keys can take the press first. You can change every key in the study's **Hotkeys** inputs.

## Hotkeys

Click into the chart, then press the key. Sierra sends key presses only to the chart that has focus, so you can have Risk Entry on as many charts as you like and only the chart you're on acts.

| Key (default) | Action |
|---|---|
| Ctrl+Shift+J | **Change Direction**: switch between LONG and SHORT. It starts as LONG each time the chartbook loads. |
| Ctrl+Shift+E | **Execute**: send the entry for the selected side. |
| Ctrl+Shift+X | **Execute 0.5X**: the same, with the stop twice as far away. The risk amount stays the same, so you get half the size (rounded down) and the targets are R multiples of the wider stop. It refuses if Execute would send only 1 contract. |
| Ctrl+Shift+K | **Add 1**: while in a position entered by this study, add 1 contract at market with its own target 0.5R beyond the first target and its own stop at your working stop's price, paired OCO. |
| Ctrl+Shift+R | **Default Stop**: send the stop line back to the swing. |

Execute, Execute 0.5X and Add 1 ignore a second press within 1 second, so holding a key down can't send a second order. The hotkeys are off while the study is hidden (Hide Study in its settings). A press then only adds a line to the Message Log.

## How an entry is built

1. **Entry price**: the Ask for a buy, the Bid for a sell.
2. **Stop**: the most recent swing low (buy) or swing high (sell) at least *Minimum Swing Distance* ticks beyond price, plus *Stop Offset* ticks. A swing low is a bar whose low is lower than the *Swing Strength* bars before it and no higher than the same number of bars after it. If no swing is found within *Maximum Bars to Search Back*, it falls back to the lowest low / highest high of the last 20 bars (or refuses, if you set that input to No).
3. **Size**: `floor(Risk Amount / (stop distance in ticks × $ per tick + commission))`, capped at *Maximum Quantity*. If even 1 contract risks more than the amount, nothing is sent.
4. **Targets**: limit orders at 2R / 4R / 6R / 8R by default, 25% of the size each. Leftover contracts go to the nearest targets first, so 1 contract goes to T1, 2 to T1 and T2, and 5 to 2/1/1/1.
5. **Stops**: by default one "Stop All" order covers the whole position and shrinks as targets fill. Set **Use One Common Stop for All Contracts** to No to pair each target with its own stop instead.

## The stop line

The stop for the selected side is drawn as a line labelled **Long Stop** or **Short Stop**.

- Left alone, it follows the swing.
- Drag it (or double-click it and type a price) and it stays where you put it. Size and targets then use that price, and the status box shows `(line)` after the stop.
- Execute always uses the price the line shows when you press.
- **Default Stop** (Ctrl+Shift+R), deleting the line, or sending an entry puts it back on the swing.
- If a dragged line is on the wrong side of price, Execute refuses and says why.

The status box shows the side, what Execute would send (for example `Buy: 6 @ ~5012.25  Stop 5006.50  Risk $172.50`), and whether orders go to **Simulation** or **LIVE**. Every order and every refusal is written to the Message Log.

## While in a position

The stop line is hidden (your working stop order is the stop now), and the status box shows the position, the stop's risk in dollars and R, and open P/L in dollars and R. 1R is the distance from your average fill price to the stop sent with the entry.

## Inputs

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

## Good to know

- By default it refuses to enter if you already have a position or working orders on the symbol.
- Targets and stops are prices worked out from the Ask/Bid when you press, so slippage moves the real R multiples slightly.
- The swing is found on the chart's own bars, so it depends on the chart's timeframe and can change while the current bar forms. The stop line always shows the stop you'd get.
- The stop line isn't saved with the chartbook. It is redrawn at the swing when the chart opens.

## Install

This study is part of a collection: the collection's combined file and README install every study at once. To build it on its own:

1. Put `RiskEntry.cpp` in your Sierra Chart **ACS_Source** folder.
2. Choose **Analysis >> Build Custom Studies DLL**, click **Select Files**, choose the file, then **Build >> Remote Build** (or **Remote Build - Standard**).
3. Add **Risk Entry** from **Analysis >> Studies >> Add Custom Study**. It's under the heading in the file's `SCDLLName` line.

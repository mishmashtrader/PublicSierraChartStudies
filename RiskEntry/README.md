# Risk Entry

A hotkey-driven trade entry: the size is set so that a stop beyond the most recent swing risks a fixed dollar amount, with up to 4 limit targets at R multiples.

## What it does

Hotkeys drive it (Ctrl+Shift plus a letter by default, all set in the inputs):

- **Change Direction** (Ctrl+Shift+J) switches between **LONG** and **SHORT**. It starts as LONG every time the study or Chartbook loads. The status box shows the current side.
- **Execute** (Ctrl+Shift+E) sends the order for the selected side.
- **Execute 0.5X** (Ctrl+Shift+X) does the same with the stop twice as far from the entry as the stop line. The risk amount stays the same, so you get half the size, rounded down (5 contracts becomes 2), and the targets are R multiples of the wider stop. If Execute would send only 1 contract, 0.5X refuses the entry. The status box shows the normal plan only; the Message Log line says "Buy 0.5X" or "Sell 0.5X".
- **Add 1** (Ctrl+Shift+K) works only while you're in a position with a working stop. It buys (long) or sells (short) 1 contract at market on its own, with no attached orders. Once it fills, the target with the fewest contracts (the farthest from the entry on a tie) gets 1 more, and so does its stop, so no new bracket is placed and the stop and targets stay where you have them. The stop grows only after the fill, so it's never bigger than the position. The study does this itself because Sierra's scale in failed on some charts. Size isn't checked against the Risk Amount.
- **Reduce 1** (Ctrl+Shift+M) takes 1 contract off the bracket, then closes it at market. The target with the most contracts loses 1 (the nearest one on a tie), and so does its own stop, or a common stop is set to the new position size. When every target has 1 contract, the nearest target is moved to the market so it fills, like a target being hit; nothing is canceled, because canceling one order of a Stop All bracket cancels every stop. The bracket changes first, so the stop is never bigger than the position. The study does this itself because Sierra doesn't scale the bracket out for an order sent by a study. It refuses on a 1-contract position: flatten that instead.
- The Trade Copier copies whichever target changed, for Add 1 and Reduce 1, so the follower matches.

Execute sends one market order with 4 OCO brackets:

1. **Entry price**: Ask for a buy, Bid for a sell (Last if those are empty).
2. **Stop**: finds the most recent swing low (buy) or swing high (sell) at least *Minimum Swing Distance* ticks beyond the entry price. Then places the stop *Stop Offset* ticks beyond it. A swing low is a bar whose low is lower than the *Swing Strength* bars before it and no higher than the same number of bars after it.
   If no swing qualifies within *Maximum Bars to Search Back*, the stop falls back to the lowest low (buy) or highest high (sell) of the last *Bars for Lowest Low / Highest High* bars, including the current one, kept at least *Minimum Swing Distance* beyond price, plus the offset. With the default of 1 bar that is the current candle's low or high, and the status box shows `(no swing, candle low)`; with more bars it shows, for example, `(no swing, 20-bar low)`. Set the input to No to refuse the entry instead.
3. **Size**: `floor(Risk Amount / (stop distance in ticks × $ per tick + commission))`, capped at *Maximum Quantity*. If even 1 contract risks more than the amount, nothing is sent.
4. **Targets**: limit orders at 2R / 4R / 6R / 8R by default (R = entry to stop distance). Quantity split 25% each (Target 4 gets whatever the first three leave). Remainders go to the nearest targets first, so 1 contract → T1, 2 → T1+T2, 5 → 2/1/1/1. Targets that end up with 0 contracts are skipped.
5. **Stops**: set by **Use One Common Stop for All Contracts**.
   - **No**: each target is paired OCO with its own stop at the stop price, so you get up to 4 stop orders. Each part of the position scales out on its own and the stops shrink as targets fill.
   - **Yes** (default): one Sierra "Stop All" order covers the whole position. Its quantity drops as each target fills, and if it is hit it closes everything and cancels the remaining targets.

## Draggable stop lines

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

## While in a position

As soon as the chart's symbol has an open position:

- The stop line is removed. Your working stop order is the stop now. The line comes back once you're flat.
- The status box switches to the position:
  `Position: LONG 4 @ 29722.25` / `Stop 29686.50 x4  Risk $286.00 (-1.0R)` / `Open P/L $40.00 (+0.14R)`.
  The stop's R and risk update if you move it (at breakeven it reads 0.0R and $0.00), and its quantity drops as targets fill.

**How R is measured:** 1R is the distance from your **average fill price** to the **stop sent with the entry**. Slippage therefore shows up in the stop's R value. If the study doesn't know the entry stop (the chart was reopened mid-trade, or the trade was entered some other way), it uses the current working stop instead.

## Inputs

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

## Install

1. Copy `MishMashTraderRiskEntry.cpp` into your Sierra Chart `ACS_Source` folder.
2. **Analysis >> Build Custom Studies DLL**, select the file, **Build >> Remote Build** (or Build with Visual C++ if installed).
3. On a chart: **Analysis >> Studies >> Add Custom Study**, then open *MishMashTrader Studies* and add *Risk Entry*.

## Hotkeys

1. Click into the chart, then press the hotkey. Sierra sends key presses only to the chart that has focus, so you can have Risk Entry on as many charts and chartbooks as you like: only the chart you're on acts, with its own direction and stop line.
2. Hiding the study (Hide Study in Study Settings) turns its hotkeys off. A press while hidden only adds a line to the Message Log.
3. Check your keys don't clash in **Global Settings >> Customize Keyboard Shortcuts**. A Sierra shortcut on the same keys can take the press first. Change the keys in the study's Hotkeys inputs if needed.
4. Turn on **Trade >> Auto Trading Enabled - Global** and **- Chart**. Leave **Trade Simulation Mode On** until you have tested it.

Execute, Execute 0.5X, Add 1 and Reduce 1 ignore a second press within 1 second, so holding a key down (Windows repeats it) can't send a second order. The Message Log says when a press was ignored.

## Behaviour to know

- Orders follow the global **Trade Simulation Mode** switch, so they go live as soon as simulation is off.
- By default it refuses to enter if you already have a position or working orders on the chart symbol.
- Targets and stops are absolute prices calculated from the Ask/Bid at the moment you press. With slippage, the real R-multiples will be slightly off.
- The swing is found on the chart's bars, including the current, unfinished bar as a right-hand neighbour. So the swing it picks depends on the chart timeframe and can change while the bar forms. The stop line shows the stop you would get.
- The stop lines are not saved with the Chartbook. The study recreates them at the swing when the chart opens.
- Test it in simulation first, with your own symbol and settings, before trading live.

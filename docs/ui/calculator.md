# Calculator

Modeless window in `src/apps/calc/calc.c`. DF menu, under Search and above CD-Player, on the Finder, editor, picture, and calculator bars. A second **Calculator** raises it. It is not in the gallery or the installer. Remember-open-windows skips it because it is a `UI_WK_DIALOG`.

Follow [UI-SPEC.md](../UI-SPEC.md) for the field and the push button. Do not add a percent key, a square root, a memory key, or parentheses.

## Frame

`ui_window_create(UI_WK_DIALOG, "Calculator", …)`, centered. Close box. `has_grow` and `has_zoom` are 0. The minimum is the same as the outer size.

```
CALC_PAD 12    CALC_GAP 8
CALC_FIELD_H 24
CALC_BTN_W 24  CALC_BTN_H 24
CALC_W = 2*UI_FRAME + 2*CALC_PAD + 4*CALC_BTN_W + 3*CALC_GAP    = 146
CALC_H = 2*UI_FRAME + UI_TITLEBAR_H + 2*CALC_PAD
         + CALC_FIELD_H + CALC_GAP + 5*CALC_BTN_H + 4*CALC_GAP   = 229
```

Content pad is 12 on every side. The readout is the content width and 24 px tall. The keypad is four columns and five rows. Gap between keys is 8.

## Keys

`ui_draw_button` for every key. Equals is the default, so it has the ring. Plus and Equals each span two rows. Zero spans two columns.

```
C    /    *    -
7    8    9    +
4    5    6    +
1    2    3    =
0    0    .    =
```

The readout is `ui_field_draw`, not `ui_field_key`. The caret sits at the end and uses the saved blink rate. The face does not accept 8.3 filtering.

A pointer press paints that button down until release inside it. A key press paints the matching button for `CALC_PRESS_MS` (100). Tab and Shift+Tab move through the keypad. Equals starts focused. Return or Space flashes and activates the focused key. Esc flashes C.

## Arithmetic

Operators run immediately, left to right. The readout holds 12 characters. A decimal result rounds to the places that fit. There is no exponent. Overflow and division by zero beep and show Error.

Digits or a decimal point start a new entry after a result or an error. C and Esc clear the whole calculation. Backspace edits only the current entry.

Digits, the decimal point, `+`, `-`, `*`, `/`, Equals, and Return work from the keyboard while this window is front. Other shortcuts stay with the menus.

## Menus while it is front

`menus_build_calc` in `src/apps/calc/menu.c`.

- With `menutitle=1` in `FINDER.INI`, the active program title beside DF reads **Calculator** in regular PC8x8.
- DF menu stays the shared one, including Search, Calculator, CD-Player, and Settings.
- File is Close (Ctrl+W).
- Edit is Cut (disabled), Copy (Ctrl+C), Paste (Ctrl+V), Clear, and Select All (Ctrl+A).
- Window is the shared window list.

Copy copies the displayed value. Paste replaces the entry with one signed decimal number of at most 12 characters, trims surrounding whitespace, and beeps on any other text. A pending operation is kept. Clear resets the calculation. Select All highlights the readout. A digit or a decimal point then replaces it. Backspace clears the selected entry.

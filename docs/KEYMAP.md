# a6500 key codes (measured with hello app, 2026-12-11)

| Button            | keyCode | scanCode |
|-------------------|---------|----------|
| Wheel up          | 19 (DPAD_UP)     | 103 |
| Wheel down        | 20 (DPAD_DOWN)   | 108 |
| Wheel right       | 22 (DPAD_RIGHT)  | 106 |
| Wheel left        | 21 (DPAD_LEFT)   | 105 |
| Wheel center      | 23 (DPAD_CENTER) | 232 |
| C1                | 0 | 622 |
| C2                | 0 | 623 |
| C3 (trash)        | 0 | 595 |
| Rear dial, right  | 0 | 525 (one DOWN/UP pair per click) |
| Rear dial, left   | 0 | 526 |
| MENU              | 82 (MENU) | 514 |
| Shutter half press | 0 | 516 + 517 |
| Shutter full press | 0 | 518 (after 516 + 517) |
| Control wheel rotate, one way / other | 0 | 529 / 528 (one DOWN/UP pair per click) |
| Fn                | 0 | 520 |
| AEL               | 0 | 638 |
| Movie (record)    | 0 | 515 |

Measured 2026-12-12 (a6500 has no front dial).
Sony keys have keyCode 0, so match on scanCode.

## CamDoom controls (2026-12-12)

| Button | In game | In menus |
|---|---|---|
| Shutter (full press) | Fire | - |
| C1 / C2 | Walk forward / back | Up / down |
| Control wheel rotate | Turn right (CW) / left (CCW); 120 ms per click | Down / up, one step per click |
| Wheel edge up / down | Walk forward / back | Up / down |
| Wheel edge left / right | Sidestep left / right | Left / right |
| Wheel centre | Use (doors, switches) | Select / "yes" |
| Touch ▲ / ▼ (bottom left) | Run forward / back | Up / down |
| AEL | (unused) | - |
| Rear dial | Next / previous weapon | - |
| C3 | Automap | - |
| Fn / Movie | Quick save (F6) / quick load (F9) | - |
| MENU | Doom menu (Esc) | Back |

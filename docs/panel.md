# The OXI ONE (MK1) front panel

Where each control sits, and what the SDK calls it. The layout is from the
OXI ONE Quick Guide 4.2. "Verified" means it was checked on a unit with the
SDK's controls test.

## Layout

```
 Power button: left side of the case

 +-------------------------------+  +--------------------------------------+
 |  OLED 128 x 64                |  |  16 x 8 pads                         |
 |                               |  |  x 0-15 left to right                |
 | (Enc 1) (Enc 2) (Enc 3) (Enc 4)|  |  y 0-7  top to bottom                |
 +-------------------------------+  |                                      |
 | Back    Load    Copy   Undo   1 |  |                                      |
 | Arrangr Save    Paste  Random 2 |  |                                      |
 | Keybd   Init    Mod    LFO    3 |  |                                      |
 |         End     Y Div  StepCh   |  |                                      |
 | Arp     16<  32^   48v   64>  4 |  |                                      |
 | Shift   Stop    Rec    Play Mute|  +--------------------------------------+
 +-------------------------------+
```

The left column (Back, Arranger, Keyboard, Arp, Shift) and the right column
(1-4, Mute) have larger buttons that don't line up exactly with the rows in
between; the drawing shows their order, not exact positions.

The encoders' labels on the panel: 1 Vel / tempo, 2 Oct / swing,
3 Gate / scale, 4 Mod / root. Pushing an encoder is a button of its own.

## Buttons and their LEDs

Each button is one input (`button_t` in `controls.h`). Many buttons have two
printed labels: the main one and a second one, printed in turquoise, for its
Shift function in the official firmware. Each label has its own LED
(`button_led_t` in `leds.h`), so a firmware can light the label of whichever
function is active.

| Button | `button_t` | LEDs: main label | second label |
|---|---|---|---|
| Back / config | `BTN_BACK` | `LED_BACK` | `LED_CONFIG` |
| Load | `BTN_LOAD` | `LED_LOAD` | |
| Copy / duplicate | `BTN_COPY` | `LED_COPY` | `LED_DUPLICATE` |
| Undo / redo | `BTN_UNDO` | `LED_UNDO` | `LED_REDO` |
| Arranger | `BTN_ARRANGER` | `LED_ARRANGER` | `LED_ARRANGER_STATE` |
| Save | `BTN_SAVE` | `LED_SAVE` | |
| Paste / clear | `BTN_PASTE` | `LED_PASTE` | `LED_CLEAR` |
| Random (two icons) | `BTN_RANDOM` | `LED_RANDOM` | `LED_RANDOM2` |
| Keyboard / preview | `BTN_KEYBOARD` | `LED_KEYBOARD` | `LED_PREVIEW` |
| Init / x2 | `BTN_INIT` | `LED_INIT` | `LED_X2` |
| Mod / follow | `BTN_MOD` | `LED_MOD` | `LED_FOLLOW` |
| LFO / cv gate | `BTN_LFO` | `LED_LFO` | `LED_CVOUT` |
| End / /2 | `BTN_END` | `LED_END` | `LED_DIV2` |
| Y Div / expand | `BTN_DIVISION` | `LED_DIVISION` | `LED_EXPAND` |
| Step Chord / condense | `BTN_STEP_CHORD` | `LED_STEP_CHORD` | `LED_CONDENSE` |
| Arp / hold | `BTN_ARP` | `LED_ARP` | `LED_ARP_HOLD` |
| 16 / left | `BTN_LEFT` | `LED_16` | `LED_LEFT` |
| 32 / up | `BTN_UP` | `LED_32` | `LED_UP` |
| 48 / down | `BTN_DOWN` | `LED_48` | `LED_DOWN` |
| 64 / right | `BTN_RIGHT` | `LED_64` | `LED_RIGHT` |
| 1-4 (sequencers) | `BTN_SEQ1`-`BTN_SEQ4` | `LED_SEQ1`-`LED_SEQ4` (the number) | `LED_SEQ1_SEL`-`LED_SEQ4_SEL` (the bar under it) |
| Shift | `BTN_SHIFT` | `LED_SHIFT` | |
| Stop / sync | `BTN_STOP` | `LED_STOP` | `LED_SYNC` |
| Rec | `BTN_REC` | `LED_REC` | |
| Play / tap | `BTN_PLAY` | `LED_PLAY` | `LED_PLAY2` (unverified) |
| Mute / nudge | `BTN_MUTE` | `LED_MUTE` | `LED_NUDGE` |
| Encoder pushes | `BTN_ENC1`-`BTN_ENC4` | | |

`LED_UNUSED` has no LED behind it.

Verified on a unit: the pad corners and orientation, all four encoders (1 is
the leftmost, clockwise counts up) and their pushes, and all function buttons
and Mute. The button LEDs were verified; `LED_PLAY2` is kept as named in the
official firmware.

## Jacks

From the OXI One manual; "verified" means checked on a unit.

| Jack | Contacts | SDK |
|---|---|---|
| USB-C | power, charging, USB MIDI | `midi.h` (`MIDI_USB`) |
| MIDI out (TRS) | MIDI, 5 V | `midi.h` (`MIDI_TRS_OUT`, verified with loopback to MIDI in) |
| MIDI in (TRS) | MIDI, 5 V or 3.3 V | `midi.h` (`MIDI_TRS_IN`, verified with loopback from MIDI out) |
| Clock OUT (TRS) | tip: clock out, ring: start/stop out | `clock.h` (verified with a cable to Clock IN) |
| Clock IN (TRS) | tip: clock in, ring: CV in / start-stop in | `clock.h`, `cv_in_read()` in `cv.h` (verified) |
| CV/gate connector, to the OXI Pipe breakout | CV 1-8 (-3 V to +5 V), gates 1-8 (5 V or 10 V) | `cv.h` (both DACs, calibration, CV 1/5 and Gate 1 verified via Clock IN loopback) |

A TRS to dual TS splitter cable separates the two signals of the clock jacks.

## Holding buttons at power-on

| Held while switching on | Effect |
|---|---|
| Mute | the OXI bootloader starts (firmware update over USB), whatever firmware is installed |

Everything else is up to the firmware.

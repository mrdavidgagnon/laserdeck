# LaserDeck

Live laser control for four Ether Dream projectors, an original Akai APC40 and a touchscreen, on a Raspberry Pi. Built on ofxLaser.

**Non-commercial use only.** That is ofxLaser's license. Paid shows need a license from Seb Lee-Delisle (see LICENSE.txt).

## What you need

- Raspberry Pi 4 or 5 with the **64-bit** Raspberry Pi OS (desktop version), a cooler, and about 5 GB free
- A touchscreen. Any size works; 1920 x 1080 at 15 inches or more is comfortable for fingers
- The original APC40 on USB. It draws a lot of power, so use its own power supply
- The Pi and all four Ether Dreams wired to the same router or network switch. Use the Pi's Ethernet port, not Wi-Fi. A small router is the easy choice because it gives every box an address

## Ready-made downloads

GitHub builds LaserDeck after every push. Get a tagged version from the **Releases** page, or the newest build from the **Actions** tab (open the latest *Build* run and scroll to Artifacts; you need to be signed in).

| Computer | File | To start it |
|---|---|---|
| Raspberry Pi 4 or 5 | `raspberry-pi-4-5-bookworm` or `-trixie`, to match your Raspberry Pi OS (`cat /etc/os-release` shows which) | Unpack it, run `bash install-pi.sh` in its folder, then restart the Pi once. Nothing is compiled |
| Mac with Intel | `mac-intel` | See below |
| Mac with Apple Silicon | `mac-apple-silicon` | See below |
| Windows, 64-bit | `windows-x64` | Unzip it and open `LaserDeck.exe`. If SmartScreen appears: More info, Run anyway. Allow it through the firewall, or it cannot find the Ether Dreams |

The Mac app is not signed by Apple, so macOS blocks it at first. Unzip it, then in Terminal run `xattr -dr com.apple.quarantine` followed by the folder's path, and open the app. Keep the `data` folder next to the app: your clips and zones are saved there.

To publish a version: `git tag v1.0 && git push origin v1.0`.

To build it yourself, use `build-mac.command` on a Mac, `build-windows.sh` on Windows (in MSYS2), or the steps below on a Pi.

## Install

1. Copy `LaserDeck.zip` to the Pi and unzip it somewhere without spaces in the path.
2. In a terminal, go to that folder and run `bash install-pi.sh`. Add ` --autostart` if you want it to start when the Pi boots. Compiling is slow the first time.
3. Restart the Pi once, so the touchscreen permission takes effect.
4. Open **LaserDeck** from the Sound & Video menu. To close it: Projector setup, then Close LaserDeck.

Your clips, zones and ILDA files are saved in `bin/data`. Back up that folder.

If the picture is turned but touches land in the wrong place, close the app, set `"touchRotation"` to 90, 180 or 270 in `bin/data/laserdeck.json`, and start it again.

## First run: do this before a show

Have a hardware E-stop within reach, and nobody in the beam area. Close Liberation first, because an Ether Dream takes one program at a time.

Tap **Setup**. Its four pages go in this order:

1. **Controllers.** Every Ether Dream on the network is listed. Tap 1-4 to say which laser it is; if that laser is taken, the two swap. Mark a dead or missing projector **Offline**: it cannot arm, and clips close up the gap.
2. **Zones.** Give each laser at least one projection zone (up to four), and danger zones where light must never go. Drag the middle to move, a corner to resize, or use the arrows. Each zone can flip or turn its picture.
3. Still in Zones, turn on **LINE-UP** and arm. Each laser draws its number and its zone edges at low power: green for projection, red for danger. **Check these with your eyes. They are the truth, whatever the screen shows.** Then tap **Confirm zones** on each laser and turn LINE-UP off.
4. **Placement.** Drag the lasers on the floor plan and set height, tilt and scan angle until the preview looks like your room. This never moves a real beam.
5. **Galvo tuning.** See below.

The **Fog** and **Irregularity** sliders on the audience view make the preview match your haze: how thick it is, and how much it breaks into cloud banks and gaps, which drift across the room and change shape. They change the preview only, not the lasers or a fog machine.

Leave each **Power limit** low. It starts at 25%.

## Galvo tuning

Speed runs from 12 to 60 kpps for each laser and starts at 30. The white mark is the rating, set to 50. Above it the slider turns red, because it can damage the galvos. Ratings normally assume a small picture, about 8 degrees, so a wide picture needs a lower speed.

Pick a test pattern, start small and slow, and arm that one laser. Raise the speed until the picture breaks up, then back off 10%. Listen too: stop if the galvos whine or get hot. Set **Colour delay** with *Colour lines* or *Blanking*, until colours change exactly at the corners and gaps are clean. Patterns stay inside that laser's zones and switch off when you leave the page.

## Zones and clips

In **Edit clip**, choose which zones a clip uses, and whether it plays **in each zone** or is stretched **across zones** as one wide picture. Zones run from laser 1 to 4, left to right. The **Zones** button above the master (Clip/Track on the APC40) overrides this for everything: as clip, each, or across.

## FX bank and tempo

The **FX bank** has 40 effects: movement (spin, up down, scroll, zoom, waves, wander), brightness and colour. Tap one, change its type, speed, strength, zone delay or detail, then tap a fader number to put it there. Tapping a name above a fader opens it.

With **LOCK** on, FX and clip loops follow the tempo. Tap **TAP** (Tap Tempo on the APC40) at least three times on the beat. With it off, they run at their own steady speed. ILDA loops are stretched to the nearest whole number of beats.

## ILDA files

Open the **ILDA files** tab and plug in a USB stick, or copy `.ild` files into `bin/data/ilda`. Tap a pad, then tap a file. Files play point for point as they were drawn, and every FX, colour and spread control works on them. In **Edit clip** you can set the speed or lock the file to a number of beats.

All common ILDA formats work (0, 1, 2, 4 and 5). Busy drawings flicker: the refresh rate under each laser shows it. Below about 18 Hz, turn the size down or pick a simpler file.

**Liberation** clip decks (.cpdk) cannot be read. They hold Liberation's own building blocks, not drawings.
**Pangolin** cues cannot be read either. BEYOND can export a cue as LDS, which Pangolin's older LD2000 can open and save as .ild. Protected content will not export.

## Projection and danger zones

- Light is allowed only inside a green **projection** rectangle and outside every red **danger** rectangle.
- They apply in the scanner's own space, after every effect, flip and test pattern.
- A line that would cross a danger zone is blanked for the whole crossing, with a small margin around every edge.
- No projection rectangle means no light.
- Changing a zone disarms that laser until you confirm again. So does moving it to a different controller.

**These zones are software. They are not a safety system.** If a scanner sticks, a cable fails or the computer misbehaves, software cannot protect anyone. Keep the E-stop, use physical masking for anything that must never be hit, and do not use this for audience scanning.

## APC40

At startup, pull the **master fader to the bottom** once. It takes over only from there, so it can never jump to full.

| Control | Does |
|---|---|
| Clip grid | Launch or stop. Yellow = loaded, green = playing, blinking green = waiting for the beat |
| SHIFT + pad | Flash while held |
| Clip stop row | Stop that column |
| Stop all clips | Stop everything |
| 8 track faders | The eight FX you put there |
| Activator | That FX on or off |
| Solo / cue | That FX at full while held |
| Record arm | That FX at double speed |
| Track select 1-4 | Laser on or off |
| Track select 5-8 | Same, mirror, alternate, run |
| Master fader | Brightness of all lasers |
| Crossfader | Clip fade time, 0 to 4 s |
| Device knobs | Size, position X, position Y, angle, speed (moving clips and FX), hue, white, width |
| Detail view | Reset the knobs |
| Track knobs 1-4 | Brightness of each laser |
| Track knobs 5-8 | Phase, fan out, twist and colour spread across the lasers |
| Scene launch | Clip colours, red, green, blue, rainbow. With SHIFT: white, magenta, yellow, cyan, orange |
| Pan / Send A / Send B | Layer (one clip per column), solo (one clip), flash (all pads momentary) |
| Send C | Launch on the beat |
| Up / down | Clip page |
| Left / right | Half or double BPM |
| Clip/Track | Zones: as clip, each, across |
| Metronome | Tempo lock |
| Tap tempo | Tap. SHIFT + tap = this is the downbeat |
| Nudge, cue level | BPM up or down |
| PLAY | Blackout on or off |
| **STOP** | **Disarm everything** |
| SHIFT + RECORD | Arm |
| SHIFT + MASTER | Line-up |
| Footswitch 1 | Blackout |

## Touch

Every finger works at once, so you can hold several faders. The master and power limits move by how far you drag, so a stray touch cannot jump them. Double-tap a knob to reset it. While **Edit clip** or **ILDA files** is open, tapping a pad on the screen picks it instead of playing it. The APC40 still plays.

## Keyboard

ESC disarms. SPACE is blackout. RETURN taps tempo. TAB opens ofxLaser's own panels. F11 is full screen. The number and letter rows launch the first four rows of pads.

## Making clips

Open **Edit clip** and tap a pad. There are 22 shapes. Page 1 has 40 still clips, which move only when you push up an FX fader. Page 2 has the same 40 looks moving by themselves, in time with the beat. Pages 3-10 are empty.

The **Movement** slider sets how long a clip takes to loop, or makes it still. A clip that moves by itself, including an ILDA animation, shows its movement on its pad all the time.

## Tests

`g++ -std=c++17 -O2 tests/test_core.cpp -o /tmp/t && /tmp/t` checks the zones, clips, FX and APC40 mapping. `tests/test_ilda.cpp` does the same for ILDA files. `tests/fake_etherdream.py` pretends to be four Ether Dreams, and `tests/check_wire.py` checks what they received.

## Mac

In Terminal, type `bash `, drag in `build-mac.command` and press Return. It downloads what it needs, compiles, and opens the app. If macOS asks about the local network, choose Allow. Keep `LaserDeck.app` inside `bin`, next to `data`. Touch works as a mouse, one finger at a time.

To try arming, zones and LINE-UP with no lasers connected, run `try-without-lasers.command` the same way and leave its window open.

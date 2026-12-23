# RAW-BEAM

The bridge between the RAW tools and your OSSC. Beam the popup **R**ight **A**way
to your screen.

A firmware mod for the OSSC: achievement popups and your achievement list right
in your TV picture.

[Project page](https://liquid-wq.github.io/raw-beam/) · [Watch the video](https://liquid-wq.github.io/raw-beam/#video) · [Setup guide](https://liquid-wq.github.io/raw-beam/setup.html)

![Achievement list opened with the OSSC remote while Castlevania Bloodlines keeps running](docs/img/achievement-list.gif)

## RAW-BEAM is so much more than a popup

It draws straight into your TV picture, right on top of your game.

- **Popups, right in your game.** Unlock an achievement and it slides in, clean and smooth. The game keeps running and is never changed.
- **Your achievement list.** Open it while you play, see what is still missing and read what each achievement asks for.
- **A full in-game menu.** Save, load, pick your slot. Opened and controlled with your controller. *Coming first to RAW-TURN on the Sega Saturn.*

No second screen. No phone. No looking away. **It all happens in the game.**

## Your achievement list, live in-game

Press **OK** on the OSSC remote and the achievement list of the current game
opens on top of the picture. Scroll through it, open the details of any
achievement, see what is unlocked and what each one takes. Press **BACK** and
you are back in the game. Recorded on a real OSSC, nothing added afterwards.

![Golden achievement popup in Sonic the Hedgehog, unlocked on a real Mega Drive](docs/img/achievement-popup.gif)

## Popups right in the picture

When you unlock an achievement, the OSSC shows it right in the picture, the
moment it happens. When you start a game, a popup tells you which game was
detected and how many achievements it has.

- **No capture card, no extra lag.** The OSSC draws the popup itself.
- **The game is untouched.** It is not paused, slowed down or changed.

## Where the popups come from

The popups come from [MULTI-RAW ESP](https://liquid-wq.github.io/multi-raw-esp/),
the RAW tools in a small wireless ESP32 board, and from
[MEGA-RAW](https://liquid-wq.github.io/mega-raw/),
[RAW-NES](https://liquid-wq.github.io/raw-nes/) and
[RAW-TURN](https://liquid-wq.github.io/raw-turn/) on the PC with a USB-Blaster.

## Install

RAW-BEAM 1.1.0 is based on the current OSSC firmware 1.22.

**Check your OSSC first.** Firmware 1.x needs an OSSC v1.8, or a v1.6 / v1.7
with the sync modification. Without it there may be no picture. For an
unmodified board use [RAW-BEAM 1.0.0](https://github.com/liquid-wq/raw-beam/releases/tag/v1.0.0),
which is based on firmware 0.88; its install steps are on that page.

1. Your OSSC should already run the official firmware 1.20 or newer.
2. Format an SD card as FAT32 or exFAT, create a folder named `fw` on it and
   copy the firmware file from the latest release into that folder.
3. Switch the OSSC off, insert the card, switch it on and choose
   Settings → Fw. update.
4. Switch the OSSC off and on.

To go back, install the official firmware 1.22 the same way.

Tested on OSSC v1.7. Use at your own risk: flashing modified firmware can
leave the OSSC unable to start; recovery then requires a USB-Blaster and the
official firmware.

## License

GPLv3, see [LICENSE](LICENSE). Based on the OSSC firmware 1.22 by Markus
Hiienkari ([marqs85/ossc](https://github.com/marqs85/ossc)); the full source
is in [firmware](firmware).

Liqui

# RAW-BEAM

The bridge between the RAW tools and your OSSC. Beam the popup **R**ight **A**way
to your screen.

A firmware mod for the OSSC: achievement popups and your achievement list right
in your TV picture.

[Project page](https://liquid-wq.github.io/raw-beam/) · [Watch the video](https://liquid-wq.github.io/raw-beam/#video) · [Setup guide](https://liquid-wq.github.io/raw-beam/setup.html)

![Achievement list opened with the OSSC remote while Castlevania Bloodlines keeps running](docs/img/achievement-list.gif)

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
[MEGA-RAW](https://liquid-wq.github.io/mega-raw/) on the PC with a USB-Blaster.

## Install

1. Download the firmware file from the latest release.
2. Write it to an SD card with balenaEtcher.
3. Put the card into the OSSC and choose Settings → Fw. update.

Tested on OSSC v1.7. Use at your own risk: flashing modified firmware can
leave the OSSC unable to start; recovery then requires a USB-Blaster and the
official firmware.

## License

GPLv3, see [LICENSE](LICENSE). Based on the OSSC firmware 0.88 by Markus
Hiienkari ([marqs85/ossc](https://github.com/marqs85/ossc)); the full source
is in [firmware](firmware).

Liqui

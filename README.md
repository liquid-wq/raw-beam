# RAW-BEAM

The bridge between the RAW tools and your OSSC. Beam the popup **R**ight **A**way
to your screen.

A firmware mod for the OSSC: achievement popups and your achievement list right
in your TV picture.

[Project page](https://liquid-wq.github.io/raw-beam/) · [Setup guide](https://liquid-wq.github.io/raw-beam/setup.html)

![Golden achievement popup in the TV picture](docs/img/popup-achievement.png)

When you unlock an achievement, the OSSC shows it right in the picture. The
game is not paused or changed. Press OK on the OSSC remote and the
achievement list of the current game appears.

The popups come from [MULTI-RAW ESP](https://liquid-wq.github.io/multi-raw-esp/).
MEGA-RAW on the PC with a USB-Blaster follows with the next MEGA-RAW update.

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

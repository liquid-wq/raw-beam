//
// Copyright (C) 2026  Liqui (github.com/liquid-wq)
//
// This file is part of Open Source Scan Converter project.
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//

#ifndef OSD_TEXT_H_
#define OSD_TEXT_H_

#include "alt_types.h"

extern alt_u32 osd_popup_misc;

void osd_text_poll(void);

// End a shown popup before the OSSC's own status line or menu uses the OSD.
void osd_text_yield(void);

// Remote control key pressed while the menu is closed.
#define OSD_KEY_OK      1
#define OSD_KEY_UP      2
#define OSD_KEY_DOWN    3
#define OSD_KEY_BACK    4
#define OSD_KEY_LEFT    5
#define OSD_KEY_RIGHT   6
// Returns 1 if the key was used by a list on screen.
alt_u8 osd_text_key(alt_u8 key);

#endif /* OSD_TEXT_H_ */

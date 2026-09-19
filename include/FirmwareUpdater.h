/*
 * Copyright (C) 2026 Marco Carvalho
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef FIRMWAREUPDATER_H
#define FIRMWAREUPDATER_H

// Firmware update from the SD card. Dropping /00update/firmware.bin on the
// card and rebooting installs that image into the inactive OTA slot and
// boots it — no USB needed (the board is battery-powered and enclosed).
//
// On the first boot after a swap, the running image confirms itself and
// deletes the .bin so it is not re-applied every boot. The previous slot
// is preserved, so a USB reflash is always available as a recovery path.
class FirmwareUpdater
{
public:
    enum class Result
    {
        None,    // no new firmware was applied; continue the normal boot
        Applied, // firmware was written to the inactive slot; reboot now
        Failed,  // an update file exists but flashing failed (old FW stays)
    };

    // Call once at boot, right after the SD filesystem is mounted and
    // before any audio/display work that contends for the shared SPI bus.
    Result applyFromSd();
};

#endif // FIRMWAREUPDATER_H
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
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

#include "FirmwareUpdater.h"

#include <Arduino.h>
#include <FS.h>
#include <SD.h>
#include <Preferences.h>

#include <esp_err.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

namespace
{
    constexpr const char* UPDATE_PATH  = "/00update/firmware.bin";
    constexpr const char* PREF_NS      = "fwupdate";
    constexpr const char* PREF_PENDING = "pending";
    constexpr const char* PREF_FROM    = "from";

    constexpr size_t FLASH_CHUNK_SIZE = 4096;

    // First byte of every ESP32 firmware image.
    constexpr uint8_t ESP_APP_MAGIC = 0xE9;

    bool pendingFlag()
    {
        Preferences prefs;
        if (!prefs.begin(PREF_NS, true))
            return false;
        const bool pending = prefs.getBool(PREF_PENDING, false);
        prefs.end();
        return pending;
    }

    void setPendingFlag(const char* fromPartition)
    {
        Preferences prefs;
        if (prefs.begin(PREF_NS, false))
        {
            prefs.putBool(PREF_PENDING, true);
            prefs.putString(PREF_FROM, fromPartition);
            prefs.end();
        }
    }

    void clearPendingFlag()
    {
        Preferences prefs;
        if (prefs.begin(PREF_NS, false))
        {
            prefs.remove(PREF_PENDING);
            prefs.remove(PREF_FROM);
            prefs.end();
        }
    }

    bool pendingFromPartition(char* label, size_t size)
    {
        Preferences prefs;
        if (!prefs.begin(PREF_NS, true))
            return false;
        const String from = prefs.getString(PREF_FROM, "");
        prefs.end();

        if (from.length() == 0 || from.length() >= size)
            return false;

        strncpy(label, from.c_str(), size - 1);
        label[size - 1] = '\0';
        return true;
    }

    // Streams the file into the inactive OTA partition. On success the
    // pending flag is recorded and the boot partition is switched.
    bool flashImage(File& image)
    {
        const esp_partition_t* running = esp_ota_get_running_partition();
        const esp_partition_t* update  = esp_ota_get_next_update_partition(nullptr);

        if (!running || !update || running->address == update->address)
        {
            Serial.println("[Update] no usable OTA target partition");
            return false;
        }

        const uint32_t imageSize = image.size();

        // Cheap pre-check so a random .bin is rejected before wiping a slot.
        uint8_t magic = 0;
        if (image.read(&magic, 1) != 1 || magic != ESP_APP_MAGIC)
        {
            Serial.println("[Update] not an ESP32 app image (bad magic byte)");
            return false;
        }
        image.seek(0);

        esp_ota_handle_t handle = 0;
        esp_err_t err = esp_ota_begin(update, imageSize, &handle);
        if (err != ESP_OK)
        {
            Serial.printf("[Update] esp_ota_begin: %s\n", esp_err_to_name(err));
            return false;
        }

        uint8_t buffer[FLASH_CHUNK_SIZE];
        uint32_t written = 0;
        bool ok = true;

        while (image.available())
        {
            const size_t n = image.read(buffer, sizeof(buffer));
            if (n == 0)
            {
                ok = false;
                break;
            }

            err = esp_ota_write(handle, buffer, n);
            if (err != ESP_OK)
            {
                Serial.printf("[Update] esp_ota_write: %s\n", esp_err_to_name(err));
                ok = false;
                break;
            }

            written += n;
        }

        if (ok)
        {
            err = esp_ota_end(handle);
            Serial.printf("[Update] esp_ota_end: %s\n", esp_err_to_name(err));
            if (err != ESP_OK)
                return false; // esp_ota_end aborted the inconsistent image

            // Remember which partition requested the update so the next
            // boot (from the new slot) can confirm itself and clean up.
            setPendingFlag(running->label);

            err = esp_ota_set_boot_partition(update);
            if (err != ESP_OK)
            {
                Serial.printf("[Update] esp_ota_set_boot_partition: %s\n",
                              esp_err_to_name(err));
                return false;
            }

            Serial.printf("[Update] flashed %u bytes to %s, booting it next\n",
                          (unsigned)written, update->label);
            return true;
        }

        esp_ota_abort(handle);
        return false;
    }
}

FirmwareUpdater::Result FirmwareUpdater::applyFromSd()
{
    const esp_partition_t* running = esp_ota_get_running_partition();
    if (running)
        Serial.printf("[Update] running on %s\n", running->label);
    else
        Serial.println("[Update] running partition unknown");

    File image = SD.open(UPDATE_PATH, FILE_READ);
    if (!image)
    {
        // No update file on the card. A stale pending flag means a prior
        // swap either got manually reverted or died before confirming:
        // clear it so it cannot interfere with a future update.
        if (pendingFlag())
        {
            Serial.println("[Update] stale pending flag, clearing");
            clearPendingFlag();
        }
        return Result::None;
    }

    // ---------------------------------------------------------------------
    // Case A: this boot is the freshly-swapped image confirming itself.
    // A pending flag from a *different* partition means the OTA already
    // happened: mark the image valid and remove the file.
    // ---------------------------------------------------------------------
    {
        char fromLabel[16] = {0};
        if (pendingFlag() && running && pendingFromPartition(fromLabel, sizeof(fromLabel)))
        {
            if (strcmp(fromLabel, running->label) != 0)
            {
                Serial.printf("[Update] new image on %s confirmed\n", running->label);

                // Best-effort: with bootloader rollback enabled, this marks
                // the image valid so a crash cannot roll it back later.
                const esp_err_t roll =
                    esp_ota_mark_app_valid_cancel_rollback();
                if (roll != ESP_OK && roll != ESP_ERR_NOT_FOUND &&
                    roll != ESP_ERR_INVALID_STATE)
                {
                    Serial.printf("[Update] mark_valid: %s\n",
                                  esp_err_to_name(roll));
                }

                // Deleting/renaming the file stops a re-apply on every boot.
                // If that fails, keep the pending flag so Case A still
                // short-circuits (no re-flash) and retries next boot.
                bool cleaned = false;
                if (SD.remove(UPDATE_PATH))
                    cleaned = true;
                else if (SD.rename(UPDATE_PATH, "/00update/firmware.bin.old"))
                    cleaned = true;
                else
                    Serial.println("[Update] could not remove update file");

                if (cleaned)
                {
                    clearPendingFlag();
                    Serial.println("[Update] update file consumed");
                }
                return Result::None;
            }

            // Pending flag names the partition we are already running: a
            // previous swap never took effect (set_boot failed / manual
            // revert). Drop the flag and let Case B retry the file.
            Serial.println("[Update] pending flag but partition unchanged, retrying");
            clearPendingFlag();
        }
    }

    // ---------------------------------------------------------------------
    // Case B: normal flow — flash the inactive slot and reboot into it.
    // ---------------------------------------------------------------------
    Serial.printf("[Update] found %s (%u bytes)\n",
                  UPDATE_PATH, (unsigned)image.size());

    const bool flashed = flashImage(image);
    image.close();

    return flashed ? Result::Applied : Result::Failed;
}
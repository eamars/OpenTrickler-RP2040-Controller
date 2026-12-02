/*
 * The image slots on the ESP32-S3 (update_slots.h; ADR-007, gate 6): ESP-IDF's two OTA partitions, ota_0 slot A and
 * ota_1 slot B (src/boards/esp32s3_pico/partitions.csv), and its bootloader's rollback
 * (CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE): an image set to boot is tried, and kept only once it confirms itself; a
 * restart before that boots the other again.
 *
 * What an image says of itself (its board, its block version, as the RP chips' metadata block gives them) is a
 * description of ours that ESP-IDF places right after its own app description, at the start of the image's first
 * segment (.rodata_custom_desc): within the first piece, so a wrong image is refused as it begins. The block version is
 * the RP chips' (scripts/gen_version.py --block-version), given by the build (cmake/ot_idf_project.cmake).
 *
 * The trial's watchdog is the bootloader's RTC watchdog, left running into the app
 * (CONFIG_BOOTLOADER_WDT_DISABLE_IN_USER_CODE): on a trial it runs from the boot's first moment to the confirmation, so a
 * trial that hangs anywhere, before our first line too, is ended, as the RP chips' boot watchdog ends one. A start that
 * is no trial stops it as the slots are read.
 *
 * The note lives in RTC memory, which a restart keeps and a power cut clears, with a check word, so what a power cut
 * leaves there is no note.
 */
#include "update_slots.h"

#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_attr.h"
#include "esp_image_format.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "hal/wdt_hal.h"
#include "soc/rtc.h"

#define SLOTS_DESC_MAGIC 0x3144544Fu        // "OTD1"
#define SLOTS_TRIAL_WATCHDOG_MS 8000        // the trial's watchdog, as the RP2040's
#define SLOTS_NOTE_CHECK 0x4E4F5445u        // "NOTE"

#ifndef OT_BLOCK_VERSION
#define OT_BLOCK_VERSION 0u                 // git gave no version: every update is refused as not newer
#endif

// What an image of ours says of itself, after ESP-IDF's app description
typedef struct {
    uint32_t magic;
    uint32_t block_version;     // the release, major x 256 + minor, in the high half; patch x 256 + commits in the low
    char board[32];             // the board's folder's name
} slots_desc_t;

__attribute__((used)) const __attribute__((section(".rodata_custom_desc"))) slots_desc_t slots_desc = {
    .magic = SLOTS_DESC_MAGIC,
    .block_version = OT_BLOCK_VERSION,
    .board = OT_BOARD_NAME,
};

// Where an image's two descriptions lie: its header, its first segment's, then ESP-IDF's and ours
#define SLOTS_APP_DESC_AT (sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t))
#define SLOTS_DESC_AT (SLOTS_APP_DESC_AT + sizeof(esp_app_desc_t))

static const esp_partition_t *slots_free;


// --- The trial's watchdog: the RTC watchdog the bootloader started

static void slots_watchdog(bool on, uint32_t ms) {
    wdt_hal_context_t rtc = RWDT_HAL_CONTEXT_DEFAULT();
    wdt_hal_write_protect_disable(&rtc);
    if (on) {
        uint32_t ticks = (uint32_t) ((uint64_t) ms * rtc_clk_slow_freq_get_hz() / 1000u);
        wdt_hal_config_stage(&rtc, WDT_STAGE0, ticks, WDT_STAGE_ACTION_RESET_SYSTEM);
        wdt_hal_enable(&rtc);
        wdt_hal_feed(&rtc);
    }
    else {
        wdt_hal_disable(&rtc);
    }
    wdt_hal_write_protect_enable(&rtc);
}


bool update_slots_read(update_slots_t *slots) {
    memset(slots, 0, sizeof(*slots));
    slots->running = -1;
    const esp_partition_t *running = esp_ota_get_running_partition();
    slots_free = esp_ota_get_next_update_partition(NULL);
    esp_ota_img_states_t state;
    slots->on_trial = running != NULL && esp_ota_get_state_partition(running, &state) == ESP_OK &&
                      state == ESP_OTA_IMG_PENDING_VERIFY;
    // No trial: the bootloader's watchdog is not this start's
    if (!slots->on_trial) {
        slots_watchdog(false, 0);
    }
    if (running == NULL || slots_free == NULL || running->type != ESP_PARTITION_TYPE_APP ||
        running->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_0 || running->subtype > ESP_PARTITION_SUBTYPE_APP_OTA_1) {
        printf("ESP32-S3: the image slots are not ESP-IDF's two: no update can be written\n");
        return false;
    }
    slots->running = (int8_t) (running->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_0);
    slots->free_offset = slots_free->address;
    slots->free_size = slots_free->size;
    slots->free_read_at = 0;        // read by the partition's calls, never as it lies
    slots->free_runs_at = 0;        // an image runs from either slot: the MMU maps it where it was linked
    slots->linked_per_slot = false;
    return true;
}


uint32_t update_slots_running_version(void) {
    // Read where the image holds it, through a pointer the compiler cannot fold. The link keeps the description by its
    // own root (CMakeLists.txt, -u slots_desc): ESP-IDF places its section with no KEEP
    const volatile slots_desc_t *desc = &slots_desc;
    return desc->block_version;
}


void update_slots_read_first(const uint8_t *first, uint32_t bytes, update_slots_image_t *image) {
    memset(image, 0, sizeof(*image));
    if (bytes < SLOTS_DESC_AT + sizeof(slots_desc_t)) {
        return;
    }
    esp_image_header_t header;
    esp_app_desc_t app;
    slots_desc_t desc;
    memcpy(&header, first, sizeof(header));
    memcpy(&app, first + SLOTS_APP_DESC_AT, sizeof(app));
    memcpy(&desc, first + SLOTS_DESC_AT, sizeof(desc));
    image->valid = header.magic == ESP_IMAGE_HEADER_MAGIC && app.magic_word == ESP_APP_DESC_MAGIC_WORD;
    image->this_chip = image->valid && header.chip_id == CONFIG_IDF_FIRMWARE_CHIP_ID && desc.magic == SLOTS_DESC_MAGIC;
    image->trial = image->valid;        // every image set to boot is tried first: the bootloader's rollback
    image->version = desc.magic == SLOTS_DESC_MAGIC ? desc.block_version : 0;
    image->fits = true;
}


bool update_slots_read_free(const update_slots_t *slots, update_slots_image_t *image) {
    (void) slots;
    memset(image, 0, sizeof(*image));
    static uint8_t first[UPDATE_SLOTS_PIECE_BYTES];
    if (slots_free == NULL || esp_partition_read(slots_free, 0, first, sizeof(first)) != ESP_OK) {
        return false;
    }
    update_slots_read_first(first, sizeof(first), image);
    // Whole: its header and every segment's in the slot, as the RP chips' image definition is found; its checksum and
    // hash are update_slots_free_hash_holds()'s, so a damaged image is refused as one (hash_mismatch)
    esp_partition_pos_t where = {.offset = slots_free->address, .size = slots_free->size};
    esp_image_metadata_t data;
    if (!image->valid || esp_image_get_metadata(&where, &data) != ESP_OK) {
        memset(image, 0, sizeof(*image));
        return false;
    }
    slots_desc_t desc;
    memcpy(&desc, first + SLOTS_DESC_AT, sizeof(desc));
    if (desc.magic == SLOTS_DESC_MAGIC) {
        memcpy(image->board, desc.board, sizeof(image->board));
        image->board[sizeof(image->board) - 1] = '\0';
    }
    return true;
}


// The image whole: every segment, its checksum and the SHA-256 esptool appends, as the bootloader checks it
bool update_slots_free_hash_holds(const update_slots_t *slots) {
    (void) slots;
    if (slots_free == NULL) {
        return false;
    }
    esp_partition_pos_t where = {.offset = slots_free->address, .size = slots_free->size};
    esp_image_metadata_t data;
    return esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &where, &data) == ESP_OK;
}


bool update_slots_write(const update_slots_t *slots, uint32_t at, const uint8_t *piece) {
    (void) slots;
    if (slots_free == NULL || at % UPDATE_SLOTS_PIECE_BYTES != 0 || at + UPDATE_SLOTS_PIECE_BYTES > slots_free->size) {
        return false;
    }
    return esp_partition_erase_range(slots_free, at, UPDATE_SLOTS_PIECE_BYTES) == ESP_OK &&
           esp_partition_write(slots_free, at, piece, UPDATE_SLOTS_PIECE_BYTES) == ESP_OK;
}


int update_slots_try_other(void) {
    if (slots_free == NULL) {
        return ESP_ERR_NOT_FOUND;
    }
    esp_err_t err = esp_ota_set_boot_partition(slots_free);
    if (err != ESP_OK) {
        return err;
    }
    esp_restart();
}


int update_slots_confirm(void) {
    return esp_ota_mark_app_valid_cancel_rollback();
}


void update_slots_trial_watchdog(bool on) {
    slots_watchdog(on, SLOTS_TRIAL_WATCHDOG_MS);
}


void update_slots_trial_feed(void) {
    wdt_hal_context_t rtc = RWDT_HAL_CONTEXT_DEFAULT();
    wdt_hal_write_protect_disable(&rtc);
    wdt_hal_feed(&rtc);
    wdt_hal_write_protect_enable(&rtc);
}


// --- The note: RTC memory, kept by a restart, cleared by a power cut, checked so a power cut's leavings are no note

// A root of the link (CMakeLists.txt, -u update_slots_note), so it lies first in RTC memory in every image of this tree:
// an image that never reaches it would otherwise put ESP-IDF's own RTC data there, and its start writes over it
RTC_NOINIT_ATTR uint32_t update_slots_note[3];

void update_slots_note_write(uint32_t first, uint32_t second) {
    update_slots_note[0] = first;
    update_slots_note[1] = second;
    update_slots_note[2] = first ^ second ^ SLOTS_NOTE_CHECK;
}


void update_slots_note_read(uint32_t *first, uint32_t *second) {
    esp_reset_reason_t reason = esp_reset_reason();
    bool kept = reason != ESP_RST_POWERON && reason != ESP_RST_BROWNOUT &&
                update_slots_note[2] == (update_slots_note[0] ^ update_slots_note[1] ^ SLOTS_NOTE_CHECK);
    *first = kept ? update_slots_note[0] : 0;
    *second = kept ? update_slots_note[1] : 0;
}

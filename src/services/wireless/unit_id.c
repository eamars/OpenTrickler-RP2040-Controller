#include <stdint.h>
#include <stdio.h>
#include <string.h>

// mbedTLS 3.6 on the Pico SDK, 4.1 on ESP-IDF v6.1 (ADR-007, gate 2): 4 keeps its hashes and random numbers
// behind PSA. The 3.6 lines are as they were, until the Pico SDK's mbedTLS is 4 too
#include "mbedtls/build_info.h"
#if MBEDTLS_VERSION_MAJOR < 4
#include "mbedtls/sha256.h"
#else
#include "psa/crypto.h"
#endif
#include "chip.h"

#include "unit_id.h"

// Letters and digits with none that the screen's font draws alike or nearly: no i, l, o, 0 or 1. 31 of them, so
// eight carry some 40 bits
static const char unit_key_alphabet[] = "abcdefghjkmnpqrstuvwxyz23456789";


// SHA-256 of a word and the chip's unique id: each word gives a hash that tells nothing of another word's
static void unit_id_hash(const char *word, uint8_t digest[32]) {
    uint8_t chip[CHIP_ID_BYTES];
    chip_id(chip);

    uint8_t input[32 + CHIP_ID_BYTES];
    size_t word_len = strlen(word);
    memcpy(input, word, word_len);
    memcpy(input + word_len, chip, CHIP_ID_BYTES);
#if MBEDTLS_VERSION_MAJOR < 4
    mbedtls_sha256(input, word_len + CHIP_ID_BYTES, digest, 0);
#else
    size_t digest_len = 0;
    psa_crypto_init();
    psa_hash_compute(PSA_ALG_SHA_256, input, word_len + CHIP_ID_BYTES, digest, 32, &digest_len);
#endif
}


void unit_id_get(char *id, size_t room) {
    uint8_t digest[32];
    unit_id_hash("opentrickler unit id", digest);
    snprintf(id, room, "%02X%02X%02X%02X", digest[0], digest[1], digest[2], digest[3]);
}


void unit_id_hotspot_key(char *key, size_t room) {
    uint8_t digest[32];
    unit_id_hash("opentrickler hotspot key", digest);

    // The hash's first 64 bits written in base 31: eight digits take some 40 of them, and the bias of the last digit
    // is some 2^-24, none to speak of
    uint64_t value = 0;
    for (size_t b = 0; b < 8; b++) {
        value = (value << 8) | digest[b];
    }
    size_t length = room - 1 < UNIT_HOTSPOT_KEY_LENGTH ? room - 1 : UNIT_HOTSPOT_KEY_LENGTH;
    for (size_t i = 0; i < length; i++) {
        key[i] = unit_key_alphabet[value % (sizeof(unit_key_alphabet) - 1)];
        value /= sizeof(unit_key_alphabet) - 1;
    }
    key[length] = '\0';
}

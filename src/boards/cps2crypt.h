/* CPS-2 decryption. See cps2crypt.c for license (BSD-3-Clause, MAME). */
#ifndef ARCADEPORT_CPS2CRYPT_H
#define ARCADEPORT_CPS2CRYPT_H
#include <stdint.h>
/* rom/dec are word arrays (big-endian 68000 words), length in bytes.
   Word addresses lower_limit..upper_limit are decrypted; others copied. */
void cps2_decrypt(const uint16_t *rom, uint16_t *dec, int length, const uint32_t *master_key, uint32_t lower_limit, uint32_t upper_limit);
/* Decode the 20-byte .key file: master key, encrypted range (word addresses),
   and the object-RAM output address bits. Returns 1 for a "dead" board key. */
int cps2_decode_key(const uint8_t key20[20], uint32_t master_key[2], uint32_t *lower_limit, uint32_t *upper_limit);
#endif

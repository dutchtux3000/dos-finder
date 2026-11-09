#ifndef GM_BANK_H
#define GM_BANK_H

/* 11-byte 2-operator patch. See gm_bank.c. */
const unsigned char *gm_program(int program);
/* Notes 35 through 81. Any other note returns NULL. */
const unsigned char *gm_drum(int note);

#endif

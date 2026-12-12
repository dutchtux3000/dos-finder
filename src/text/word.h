#ifndef FINDER_TEXT_WORD_H
#define FINDER_TEXT_WORD_H

static inline int
text_word_byte(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
           || c == '_';
}

static inline unsigned
text_word_next(const char *text, unsigned length, unsigned at)
{
    while (at < length && text_word_byte((unsigned char)text[at])) {
        at++;
    }
    while (at < length && !text_word_byte((unsigned char)text[at])) {
        at++;
    }
    return at;
}

static inline unsigned
text_word_prev(const char *text, unsigned at)
{
    if (at == 0) return 0;
    at--;
    while (at > 0 && !text_word_byte((unsigned char)text[at])) {
        at--;
    }
    while (at > 0 && text_word_byte((unsigned char)text[at - 1])) {
        at--;
    }
    return at;
}

#endif

#ifndef KYU_COMMON_H
#define KYU_COMMON_H

int kyu_lower(int c);
int kyu_is_digit(int c);
void kyu_copy_text(char *dst, int n, const char *src);
void kyu_leaf_name(const char *raw, char *out, int n);

/* Arrow, text cursor, and the progress arrow. No graphics types. */
enum { KYU_PTR_ARROW = 0, KYU_PTR_IBEAM = 1, KYU_PTR_PROGRESS = 2 };

/* loading is 1 while a page or its picture is still being fetched.
 * on_address is 1 when the pointer is over the address field. */
int kyu_pointer(int loading, int on_address);
/* Detail text and bar counts for a download. total 0 means the
 * length is not known. The bar total is then 1 and done stays 0. */
void kyu_download_meter(long now, long total, char *detail, int n, unsigned long *done,
                        unsigned long *bar_total);

enum {
    KYU_BAR_CLEAR = 0,
    KYU_BAR_DOWNLOADING,
    KYU_BAR_DONE,
    KYU_BAR_STOPPED,
    KYU_BAR_CANCELLED,
    KYU_BAR_FAILED
};

/* Downloading accepts transfer progress. Done accepts a formatted load time. */
void kyu_status_text(int phase, const char *detail, char *out, int n);

int kyu_download_dir(const char *download, char *dir, int n);
int kyu_clean_download_name(const char *raw, const char *dir, char *out, int n);
int kyu_save_download(const unsigned char *data, long nbytes, const char *download,
                      const char *raw_name, char *written, int written_n);

#endif

/* Headless replacement only for the final key. Production uses conio. */
#include <assert.h>
#include <stdio.h>
int __wrap_getch(void);
int __wrap_kbhit(void);
static int drained, typeahead;
int
__wrap_kbhit(void)
{
    typeahead = drained < 2;
    if (typeahead) {
        drained++;
    }
    return typeahead;
}
int
__wrap_getch(void)
{
    FILE *fp;
    int n;
    if (typeahead) return 'x';
    assert(drained == 2);
    drained = 0;
    n = 0;
    fp = fopen("C:/KEY.CNT", "r");
    if (fp != NULL) {
        assert(fscanf(fp, "%d", &n) == 1);
        fclose(fp);
    }
    fp = fopen("C:/KEY.CNT", "w");
    assert(fp);
    fprintf(fp, "%d", n + 1);
    assert(fclose(fp) == 0);
    return 13;
}

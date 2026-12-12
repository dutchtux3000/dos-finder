#ifndef FINDER_MARKDOWN_H
#define FINDER_MARKDOWN_H

/* Fixed PC8x14 cells, 16 pixel rows. kind: 0 paragraph, 1 title,
 * 2 section, 3 bullet, 4 table header, 5 table cell.
 * link is -1, or a recognized link source offset.
 * NULL paint measures without drawing. */
typedef void (*HelpGlyph)(void *ctx, int x, int y, char c, int bold, int kind,
                          int link);
int help_markdown(const char *text, int width, HelpGlyph paint, void *ctx);
/* Resolve an internal target to a topic, or -1 to leave its marks literal.
 * link is the opening bracket's source offset, or -1 for ordinary text. */
typedef int (*HelpLinkResolve)(const char *target, int length);
int help_markdown_linked(const char *text, int width, HelpGlyph paint, void *ctx,
                         HelpLinkResolve resolve);
/* Row edges are inclusive pixel coordinates. Adjacent rows share an edge. */
typedef void (*HelpRow)(void *ctx, int top, int bottom, int divider, int right,
                        int header);
int help_markdown_draw(const char *text, int width, HelpGlyph paint, HelpRow row,
                       void *ctx, HelpLinkResolve resolve);
int help_markdown_target(const char *text, int link, HelpLinkResolve resolve);
int help_markdown_section(const char *text, int width, int section);

#endif

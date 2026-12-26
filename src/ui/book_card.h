#ifndef MKT_UI_BOOK_CARD_H
#define MKT_UI_BOOK_CARD_H

#include <cui/cui.h>
#include <stdbool.h>

/* Data shown on a book card. All strings are read only for this frame. */
typedef struct mkt_book_card_data {
    const char *title;  /* document title, or the file name when there is none */
    const char *author; /* first author; empty when none */
    const char *format; /* badge text: PDF, DOC, DOCX or EPUB */
    const char *status; /* reading status label, or NULL/empty for no badge */
    bool missing;       /* the book file is missing */
    bool selected;      /* draw the selected border */
    cui_texture cover;  /* cached cover texture; 0 shows a placeholder */
} mkt_book_card_data;

/* Draw the cover or a "No cover" placeholder of the given size in points. */
void mkt_book_card_cover(cui_ctx *ui, cui_texture tex, float width, float height);

/* Draw the card content: cover, title, author, and format/missing badges.
 * grid = true is the vertical cover-on-top layout for grids.
 * grid = false is the compact card layout. */
void mkt_book_card_body(cui_ctx *ui, const mkt_book_card_data *card, bool grid);

/* Cover grid card height in points, including the outer focus-ring/press margin. */
#define MKT_BOOK_CARD_HEIGHT 296.0f

/* Draw a custom CUI canvas card: rounded surface, cover (or "No cover"
 * placeholder), up to two title lines, author, format/missing badges, and
 * selected state. The canvas is a keyboard-focusable Tab stop (Enter/Space
 * clicks it) with hover, press (0.98 scale), and focus-ring feedback.
 * Returns true when clicked or activated from the keyboard.
 * The card takes its identity from the current id scope; push a per-book id
 * (for example cui_push_id_int with the book id) around repeated cards. */
bool mkt_book_card(cui_ctx *ui, const mkt_book_card_data *card);

/* Data shown on a compact or detailed list row. All strings are read-only for
 * this frame. */
typedef struct mkt_book_row_data {
    const char *title;  /* document title, or the file name when there is none */
    const char *author; /* authors; empty shows the translated no-author text */
    const char *meta;   /* detailed row only: publisher, year, category, added */
    const char *format; /* badge text: PDF, DOC, DOCX or EPUB */
    const char *status; /* reading status label, or NULL/empty for no badge */
    bool missing;       /* the book file is missing */
    bool selected;      /* draw the selected border */
    cui_texture cover;  /* cached cover texture; 0 shows a placeholder */
} mkt_book_row_data;

/* List row heights in points: the canvas fills a fixed-height virtual row. */
#define MKT_BOOK_ROW_COMPACT_HEIGHT 56.0f
#define MKT_BOOK_ROW_DETAILED_HEIGHT 92.0f

/* Draw a keyboard-focusable book row for compact or detailed lists. The row
 * paints a thumbnail cover, title, author, format/missing badges and, when
 * detailed, one meta line. The canvas fills the width and takes the height
 * for the mode (MKT_BOOK_ROW_COMPACT_HEIGHT or MKT_BOOK_ROW_DETAILED_HEIGHT).
 * Returns true when clicked or activated with Enter/Space. Uses the current
 * id scope; push a per-book id around repeated rows. */
bool mkt_book_row(cui_ctx *ui, const mkt_book_row_data *row, bool detailed);

#endif /* MKT_UI_BOOK_CARD_H */

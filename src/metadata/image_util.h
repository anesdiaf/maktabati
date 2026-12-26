#ifndef MKT_METADATA_IMAGE_UTIL_H
#define MKT_METADATA_IMAGE_UTIL_H

#include <stdbool.h>
#include <stddef.h>

/* Identify a supported cover image (JPEG or PNG) from its bytes.
 * Fills ext ("jpg" or "png"), width and height when valid. */
bool mkt_image_identify(const unsigned char *data, size_t size,
                        char *ext, size_t ext_cap, int *width, int *height);

/* Decode a cover image and write a JPEG thumbnail that fits into max_w x max_h.
 * The image keeps its aspect ratio and is never enlarged. UTF-8 path. */
bool mkt_image_write_thumbnail(const unsigned char *data, size_t size,
                               const char *thumb_path, int max_w, int max_h);

/* Encode tightly packed RGB pixels (3 bytes per pixel) into a JPEG or PNG in
 * memory. On success *out holds malloc data and *out_size its size.
 * The caller frees *out. */
bool mkt_image_encode_jpeg(const unsigned char *rgb, int w, int h, int quality,
                           unsigned char **out, size_t *out_size);
bool mkt_image_encode_png(const unsigned char *rgb, int w, int h,
                          unsigned char **out, size_t *out_size);

#endif /* MKT_METADATA_IMAGE_UTIL_H */

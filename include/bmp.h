/**
 * @file bmp.h
 * @brief Uncompressed 24/32-bit BMP header parsing, validation, and buffered I/O.
 */

#ifndef BMP_H
#define BMP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "types.h"

#define BMP_MIN_HEADER_SIZE 54U

/**
 * @brief Parsed and validated BMP image metadata.
 */
typedef struct
{
    uint32_t file_size_header; /**< File size reported in the BMP file header */
    uint64_t actual_file_size; /**< Actual byte length on disk */
    uint32_t pixel_offset;     /**< Byte offset where pixel raster data begins */
    uint32_t dib_header_size;  /**< DIB header size (minimum 40 for BITMAPINFOHEADER) */
    uint32_t width;            /**< Image width in pixels */
    uint32_t height;           /**< Absolute image height in pixels */
    bool     top_down;         /**< True if DIB height was negative (top-down scanlines) */
    uint16_t bits_per_pixel;   /**< Color depth (supported: 24 or 32 bpp) */
    uint32_t compression;      /**< Compression method (must be 0 = BI_RGB) */
    uint64_t pixel_data_bytes; /**< Usable pixel raster byte count */
} BmpInfo;

/**
 * @brief Parse and validate a BMP file header from an open binary stream.
 *        Rewinds the stream to byte 0 on completion.
 */
Status bmp_parse_header(FILE *fptr, BmpInfo *info);

/**
 * @brief Compute the maximum secret payload size (in bytes) that fits in the BMP
 *        given a passcode length and file extension length.
 */
uint64_t bmp_max_payload_bytes(const BmpInfo *info, size_t passcode_len, size_t ext_len);

/**
 * @brief Copy the full BMP header (0 .. pixel_offset) verbatim using fixed-size chunks.
 */
Status bmp_copy_header(FILE *fptr_src, FILE *fptr_dest, uint32_t pixel_offset);

/**
 * @brief Copy all remaining bytes from source BMP to stego BMP using fixed-size chunks.
 */
Status bmp_copy_remaining_data(FILE *fptr_src, FILE *fptr_dest);

/**
 * @brief Open a BMP image and print human-readable metadata and LSB capacity.
 */
Status bmp_print_info(const char *bmp_path);

#endif /* BMP_H */

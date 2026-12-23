/**
 * @file common.h
 * @brief Shared protocol constants, LSB bit manipulation, and path/file helpers.
 */

#ifndef COMMON_H
#define COMMON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "types.h"

/* Application version */
#define LSB_STEG_VERSION       "1.0.0"

/* Magic delimiter marking the end of the optional passcode / signature block */
#define MAGIC_DELIMITER        '*'
#define MAGIC_STRING           "*"

/* LSB encoding geometry */
#define BITS_PER_BYTE          8U
#define SIZE_FIELD_BYTES       4U
#define SIZE_FIELD_BITS        (SIZE_FIELD_BYTES * BITS_PER_BYTE)

/* Protocol & buffer limits (strictly bounded, zero VLAs) */
#define MAX_FILE_SUFFIX        16U
#define MAX_PASSCODE_LEN       64U
#define MAX_PATH_LEN           512U
#define IO_CHUNK_BYTES         512U
#define IO_CHUNK_CARRIER_BYTES (IO_CHUNK_BYTES * BITS_PER_BYTE)
#define STREAM_BUF_SIZE        4096U

/* Default output file names when omitted on the CLI */
#define DEFAULT_STEGO_FILENAME "steged_img.bmp"
#define DEFAULT_DECODED_PREFIX "decoded"

/**
 * @brief Embed 1 byte (MSB-first) into the LSB of 8 consecutive carrier bytes.
 */
void encode_byte_to_lsb(uint8_t byte, uint8_t image_buf[BITS_PER_BYTE]);

/**
 * @brief Extract 1 byte (MSB-first) from the LSB of 8 consecutive carrier bytes.
 */
uint8_t decode_lsb_to_byte(const uint8_t image_buf[BITS_PER_BYTE]);

/**
 * @brief Embed a 32-bit unsigned integer (MSB-first) into 32 carrier bytes.
 */
void encode_uint32_to_lsb(uint32_t value, uint8_t image_buf[SIZE_FIELD_BITS]);

/**
 * @brief Extract a 32-bit unsigned integer (MSB-first) from 32 carrier bytes.
 */
uint32_t decode_lsb_to_uint32(const uint8_t image_buf[SIZE_FIELD_BITS]);

/**
 * @brief Return a pointer to the filename component after the last '/' or '\\'.
 */
const char *path_basename(const char *path);

/**
 * @brief Check whether two paths refer to the same file (via lexical normalization
 *        and, on POSIX systems, device/inode identity when both paths exist).
 */
bool is_same_file_path(const char *path_a, const char *path_b);

/**
 * @brief Check whether a path refers to an existing directory (or ends with a separator).
 */
bool is_directory_path(const char *path);

/**
 * @brief Check if a file path ends with a .bmp extension (case-insensitive).
 *        Safely handles relative paths like "./dir/file.bmp" and paths without dots.
 */
bool has_bmp_extension(const char *path);

/**
 * @brief Extract the file extension (including leading '.') from a path's basename.
 *        Produces an empty string if the file has no extension.
 *
 * @return e_success if valid (or empty), e_failure if the extension exceeds out_size - 1.
 */
Status extract_file_extension(const char *path, char *out_ext, size_t out_size);

/**
 * @brief Verify a decoded extension contains only safe filename characters
 *        (printable ASCII, no path separators or directory traversal).
 */
bool is_safe_extension(const char *ext);

/**
 * @brief Validate an optional passcode string (non-empty, bounded length, no '*').
 */
Status validate_passcode(const char *passcode);

/**
 * @brief Determine total size of an open binary stream in bytes and rewind to start.
 */
Status get_file_size_bytes(FILE *fptr, uint64_t *out_size);

#endif /* COMMON_H */

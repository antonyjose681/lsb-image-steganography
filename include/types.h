/**
 * @file types.h
 * @brief Core return status and CLI operation types for LSB Image Steganography.
 */

#ifndef TYPES_H
#define TYPES_H

/**
 * @brief Standard operation return status.
 */
typedef enum
{
    e_success = 0, /**< Operation completed successfully */
    e_failure = 1  /**< Operation failed */
} Status;

/**
 * @brief Command-line operation mode selected by the user.
 */
typedef enum
{
    e_encode,      /**< Embed a secret file into a BMP cover image (-e) */
    e_decode,      /**< Extract a hidden file from a stego BMP image (-d) */
    e_info,        /**< Inspect BMP metadata and embedding capacity (-i / --info) */
    e_help,        /**< Display CLI usage information (-h / --help) */
    e_version,     /**< Display program version (-v / --version) */
    e_unsupported  /**< Unknown or invalid CLI option */
} OperationType;

#endif /* TYPES_H */

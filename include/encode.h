/**
 * @file encode.h
 * @brief LSB Steganography encoding context and public API.
 */

#ifndef ENCODE_H
#define ENCODE_H

#include <stdint.h>
#include <stdio.h>

#include "bmp.h"
#include "common.h"
#include "types.h"

/**
 * @brief Holds all state and file handles for an encoding operation.
 */
typedef struct
{
    /* Source cover BMP image */
    const char *src_image_fname;
    FILE       *fptr_src_image;
    BmpInfo     bmp_info;

    /* Secret input file */
    const char *secret_fname;
    FILE       *fptr_secret;
    char        extn_secret_file[MAX_FILE_SUFFIX + 1];
    uint32_t    extn_size;
    uint32_t    size_secret_file;

    /* Output stego BMP image */
    const char *stego_image_fname;
    FILE       *fptr_stego_image;

    /* Optional passcode */
    const char *passcode;
    uint32_t    passcode_size;
} EncodeInfo;

/**
 * @brief Determine CLI operation type from argv[1].
 */
OperationType check_operation_type(int argc, char *argv[]);

/**
 * @brief Zero-initialize an EncodeInfo structure.
 */
void encode_info_init(EncodeInfo *encInfo);

/**
 * @brief Safely close any open file handles held by EncodeInfo.
 */
void encode_info_close(EncodeInfo *encInfo);

/**
 * @brief Parse and validate CLI arguments for encoding (-e).
 */
Status read_and_validate_encode_args(int argc, char *argv[], EncodeInfo *encInfo);

/**
 * @brief Compute required carrier bytes for the current EncodeInfo payload.
 */
uint64_t encode_required_carrier_bytes(const EncodeInfo *encInfo);

/**
 * @brief Verify that the cover BMP has enough pixel capacity for the secret payload.
 */
Status check_capacity(const EncodeInfo *encInfo);

/**
 * @brief Execute the complete LSB encoding pipeline.
 *        Always closes open streams before returning (on both success and failure).
 */
Status do_encoding(EncodeInfo *encInfo);

#endif /* ENCODE_H */

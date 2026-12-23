/**
 * @file decode.h
 * @brief LSB Steganography decoding context and public API.
 */

#ifndef DECODE_H
#define DECODE_H

#include <stdint.h>
#include <stdio.h>

#include "bmp.h"
#include "common.h"
#include "types.h"

/**
 * @brief Holds all state and file handles for a decoding operation.
 */
typedef struct
{
    /* Input stego BMP image */
    const char *stego_image_fname;
    FILE       *fptr_stego_image;
    BmpInfo     bmp_info;

    /* Decoded output file */
    const char *requested_output_fname;
    char        resolved_output_fname[MAX_PATH_LEN];
    FILE       *fptr_output_file;
    char        extn_output_file[MAX_FILE_SUFFIX + 1];
    uint32_t    extn_size;
    uint32_t    secret_file_size;

    /* Optional passcode */
    const char *passcode;
    uint32_t    passcode_size;
} DecodeInfo;

/**
 * @brief Zero-initialize a DecodeInfo structure.
 */
void decode_info_init(DecodeInfo *decInfo);

/**
 * @brief Safely close any open file handles held by DecodeInfo.
 */
void decode_info_close(DecodeInfo *decInfo);

/**
 * @brief Parse and validate CLI arguments for decoding (-d).
 */
Status read_and_validate_decode_args(int argc, char *argv[], DecodeInfo *decInfo);

/**
 * @brief Execute the complete LSB decoding pipeline.
 *        Always closes open streams before returning (on both success and failure).
 */
Status do_decoding(DecodeInfo *decInfo);

#endif /* DECODE_H */

/**
 * @file decode.c
 * @brief Streaming LSB image steganography decoder with strict bounds and path safety.
 */

#include "decode.h"

#include <limits.h>
#include <string.h>

void decode_info_init(DecodeInfo *decInfo)
{
    if (decInfo != NULL)
    {
        memset(decInfo, 0, sizeof(*decInfo));
    }
}

void decode_info_close(DecodeInfo *decInfo)
{
    if (decInfo == NULL)
    {
        return;
    }

    if (decInfo->fptr_stego_image != NULL)
    {
        fclose(decInfo->fptr_stego_image);
        decInfo->fptr_stego_image = NULL;
    }
    if (decInfo->fptr_output_file != NULL)
    {
        fclose(decInfo->fptr_output_file);
        decInfo->fptr_output_file = NULL;
    }
}

Status read_and_validate_decode_args(int argc, char *argv[], DecodeInfo *decInfo)
{
    if (decInfo == NULL || argv == NULL)
    {
        return e_failure;
    }

    decode_info_init(decInfo);

    if (argc < 3)
    {
        fprintf(stderr, "ERROR: Missing stego BMP file argument for decoding\n");
        return e_failure;
    }

    if (!has_bmp_extension(argv[2]))
    {
        fprintf(stderr, "ERROR: Stego image '%s' must have a .bmp extension\n", argv[2]);
        return e_failure;
    }
    decInfo->stego_image_fname = argv[2];

    /* Parse optional [output_file] and [-p <passcode>] in either order */
    for (int i = 3; i < argc; i++)
    {
        if (strcmp(argv[i], "-p") == 0)
        {
            if (decInfo->passcode != NULL)
            {
                fprintf(stderr, "ERROR: Duplicate -p passcode option\n");
                return e_failure;
            }
            if (i + 1 >= argc)
            {
                fprintf(stderr, "ERROR: Missing passcode value after -p\n");
                return e_failure;
            }
            const char *pass = argv[++i];
            if (validate_passcode(pass) == e_failure)
            {
                return e_failure;
            }
            decInfo->passcode = pass;
            decInfo->passcode_size = (uint32_t)strlen(pass);
        }
        else if (argv[i][0] == '-')
        {
            fprintf(stderr, "ERROR: Unknown option '%s'\n", argv[i]);
            return e_failure;
        }
        else
        {
            if (decInfo->requested_output_fname != NULL)
            {
                fprintf(stderr, "ERROR: Unexpected extra argument '%s'\n", argv[i]);
                return e_failure;
            }
            if (argv[i][0] == '\0')
            {
                fprintf(stderr, "ERROR: Output file name cannot be empty\n");
                return e_failure;
            }
            decInfo->requested_output_fname = argv[i];
        }
    }

    return e_success;
}

static Status decode_bytes_from_image(uint8_t *out, size_t size, FILE *fptr_stego)
{
    uint8_t carrier[IO_CHUNK_CARRIER_BYTES];
    size_t offset = 0U;

    while (offset < size)
    {
        size_t batch = size - offset;
        if (batch > IO_CHUNK_BYTES)
        {
            batch = IO_CHUNK_BYTES;
        }

        size_t carrier_needed = batch * BITS_PER_BYTE;
        if (fread(carrier, 1U, carrier_needed, fptr_stego) != carrier_needed)
        {
            fprintf(stderr, "ERROR: Unexpected EOF while reading stego BMP pixel data\n");
            return e_failure;
        }

        for (size_t i = 0; i < batch; i++)
        {
            out[offset + i] = decode_lsb_to_byte(&carrier[i * BITS_PER_BYTE]);
        }

        offset += batch;
    }

    return e_success;
}

static Status decode_uint32_field(uint32_t *out_value, FILE *fptr_stego)
{
    uint8_t carrier[SIZE_FIELD_BITS];

    if (fread(carrier, 1U, sizeof(carrier), fptr_stego) != sizeof(carrier))
    {
        fprintf(stderr, "ERROR: Unexpected EOF while decoding 32-bit field\n");
        return e_failure;
    }

    *out_value = decode_lsb_to_uint32(carrier);
    return e_success;
}

static Status decode_magic_string(DecodeInfo *decInfo, uint64_t *carrier_consumed)
{
    uint64_t magic_carrier = ((uint64_t)decInfo->passcode_size + 1ULL) * (uint64_t)BITS_PER_BYTE;
    if (*carrier_consumed + magic_carrier > decInfo->bmp_info.pixel_data_bytes)
    {
        fprintf(stderr, "ERROR: Stego image too small to contain magic signature\n");
        return e_failure;
    }

    if (decInfo->passcode != NULL && decInfo->passcode_size > 0U)
    {
        uint8_t decoded_pass[MAX_PASSCODE_LEN];
        if (decode_bytes_from_image(decoded_pass, decInfo->passcode_size,
                                    decInfo->fptr_stego_image) == e_failure)
        {
            return e_failure;
        }

        if (memcmp(decoded_pass, decInfo->passcode, decInfo->passcode_size) != 0)
        {
            fprintf(stderr, "ERROR: Incorrect passcode or invalid stego image\n");
            return e_failure;
        }
    }

    uint8_t delim = 0;
    if (decode_bytes_from_image(&delim, 1U, decInfo->fptr_stego_image) == e_failure)
    {
        return e_failure;
    }

    if (delim != (uint8_t)MAGIC_DELIMITER)
    {
        fprintf(stderr, "ERROR: Invalid magic signature or incorrect passcode\n");
        return e_failure;
    }

    *carrier_consumed += magic_carrier;
    return e_success;
}

static Status decode_extension(DecodeInfo *decInfo, uint64_t *carrier_consumed)
{
    if (*carrier_consumed + (uint64_t)SIZE_FIELD_BITS > decInfo->bmp_info.pixel_data_bytes)
    {
        fprintf(stderr, "ERROR: Stego image truncated before extension size field\n");
        return e_failure;
    }

    if (decode_uint32_field(&decInfo->extn_size, decInfo->fptr_stego_image) == e_failure)
    {
        return e_failure;
    }
    *carrier_consumed += (uint64_t)SIZE_FIELD_BITS;

    if (decInfo->extn_size > MAX_FILE_SUFFIX)
    {
        fprintf(stderr,
                "ERROR: Decoded extension length (%u) exceeds safe limit (%u); image may not be a valid stego BMP\n",
                decInfo->extn_size, MAX_FILE_SUFFIX);
        return e_failure;
    }

    uint64_t ext_carrier = (uint64_t)decInfo->extn_size * (uint64_t)BITS_PER_BYTE;
    if (*carrier_consumed + ext_carrier > decInfo->bmp_info.pixel_data_bytes)
    {
        fprintf(stderr, "ERROR: Stego image truncated while decoding extension\n");
        return e_failure;
    }

    if (decInfo->extn_size > 0U)
    {
        if (decode_bytes_from_image((uint8_t *)decInfo->extn_output_file,
                                    decInfo->extn_size,
                                    decInfo->fptr_stego_image) == e_failure)
        {
            return e_failure;
        }
    }
    decInfo->extn_output_file[decInfo->extn_size] = '\0';
    *carrier_consumed += ext_carrier;

    if (!is_safe_extension(decInfo->extn_output_file))
    {
        fprintf(stderr, "ERROR: Decoded file extension is malformed or unsafe\n");
        return e_failure;
    }

    return e_success;
}

static Status resolve_output_filename(DecodeInfo *decInfo)
{
    if (decInfo->requested_output_fname == NULL)
    {
        int written = snprintf(decInfo->resolved_output_fname,
                               sizeof(decInfo->resolved_output_fname),
                               "%s%s",
                               DEFAULT_DECODED_PREFIX,
                               decInfo->extn_output_file);
        if (written < 0 || (size_t)written >= sizeof(decInfo->resolved_output_fname))
        {
            fprintf(stderr, "ERROR: Default output filename exceeds maximum path length\n");
            return e_failure;
        }
        printf("INFO: Output file not mentioned. Creating %s as default\n",
               decInfo->resolved_output_fname);
    }
    else
    {
        if (is_directory_path(decInfo->requested_output_fname))
        {
            fprintf(stderr, "ERROR: Output path '%s' is a directory; specify a filename\n",
                    decInfo->requested_output_fname);
            return e_failure;
        }

        const char *base = path_basename(decInfo->requested_output_fname);
        if (base[0] == '\0' || strcmp(base, ".") == 0 || strcmp(base, "..") == 0)
        {
            fprintf(stderr, "ERROR: Output path '%s' must specify a valid filename\n",
                    decInfo->requested_output_fname);
            return e_failure;
        }

        /* Check whether the requested path already specifies a file extension */
        const char *dot = strrchr(base, '.');
        bool has_ext = (dot != NULL && dot != base);

        int written = 0;
        if (has_ext || decInfo->extn_output_file[0] == '\0')
        {
            written = snprintf(decInfo->resolved_output_fname,
                               sizeof(decInfo->resolved_output_fname),
                               "%s",
                               decInfo->requested_output_fname);
        }
        else
        {
            written = snprintf(decInfo->resolved_output_fname,
                               sizeof(decInfo->resolved_output_fname),
                               "%s%s",
                               decInfo->requested_output_fname,
                               decInfo->extn_output_file);
        }

        if (written < 0 || (size_t)written >= sizeof(decInfo->resolved_output_fname))
        {
            fprintf(stderr, "ERROR: Output filename exceeds maximum path length (%u)\n",
                    MAX_PATH_LEN - 1U);
            return e_failure;
        }
        printf("INFO: Output file resolved to %s\n", decInfo->resolved_output_fname);
    }

    if (is_same_file_path(decInfo->resolved_output_fname, decInfo->stego_image_fname))
    {
        fprintf(stderr, "ERROR: Output file cannot overwrite the input stego BMP image\n");
        return e_failure;
    }

    return e_success;
}

static Status decode_data_to_file(DecodeInfo *decInfo)
{
    uint8_t out_chunk[IO_CHUNK_BYTES];
    uint32_t remaining = decInfo->secret_file_size;

    while (remaining > 0U)
    {
        size_t batch = (remaining < sizeof(out_chunk)) ? (size_t)remaining : sizeof(out_chunk);
        if (decode_bytes_from_image(out_chunk, batch, decInfo->fptr_stego_image) == e_failure)
        {
            return e_failure;
        }

        if (fwrite(out_chunk, 1U, batch, decInfo->fptr_output_file) != batch)
        {
            fprintf(stderr, "ERROR: Failed to write decoded bytes to '%s'\n",
                    decInfo->resolved_output_fname);
            return e_failure;
        }

        remaining -= (uint32_t)batch;
    }

    return e_success;
}

Status do_decoding(DecodeInfo *decInfo)
{
    if (decInfo == NULL || decInfo->stego_image_fname == NULL)
    {
        return e_failure;
    }

    bool created_output = false;
    Status result = e_failure;
    uint64_t carrier_consumed = 0ULL;

    printf("INFO: ## Decoding Procedure Started ##\n");
    printf("INFO: Opening required files\n");

    /* Step 1: Open stego BMP image */
    if (is_directory_path(decInfo->stego_image_fname))
    {
        fprintf(stderr, "ERROR: Stego image path '%s' is a directory\n",
                decInfo->stego_image_fname);
        goto cleanup;
    }

    decInfo->fptr_stego_image = fopen(decInfo->stego_image_fname, "rb");
    if (decInfo->fptr_stego_image == NULL)
    {
        perror("fopen");
        fprintf(stderr, "ERROR: Unable to open stego image '%s'\n", decInfo->stego_image_fname);
        goto cleanup;
    }
    printf("INFO: Opened %s\n", decInfo->stego_image_fname);

    /* Step 2: Validate BMP header and seek to raster pixel data */
    if (bmp_parse_header(decInfo->fptr_stego_image, &decInfo->bmp_info) == e_failure)
    {
        goto cleanup;
    }

#if LONG_MAX < UINT32_MAX
    if (decInfo->bmp_info.pixel_offset > (uint32_t)LONG_MAX)
    {
        fprintf(stderr, "ERROR: BMP pixel data offset exceeds platform fseek limit\n");
        goto cleanup;
    }
#endif

    if (fseek(decInfo->fptr_stego_image, (long)decInfo->bmp_info.pixel_offset, SEEK_SET) != 0)
    {
        fprintf(stderr, "ERROR: Failed to seek to BMP pixel data offset\n");
        goto cleanup;
    }

    /* Step 3: Decode and verify magic string / passcode */
    printf("INFO: Decoding magic string signature\n");
    if (decode_magic_string(decInfo, &carrier_consumed) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done\n");

    /* Step 4: Decode secret file extension size and string */
    printf("INFO: Decoding output file extension\n");
    if (decode_extension(decInfo, &carrier_consumed) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done ('%s')\n", decInfo->extn_output_file);

    /* Step 5: Decode and validate secret payload size BEFORE creating output file */
    printf("INFO: Decoding secret file size\n");
    if (carrier_consumed + (uint64_t)SIZE_FIELD_BITS > decInfo->bmp_info.pixel_data_bytes)
    {
        fprintf(stderr, "ERROR: Stego image truncated before secret file size field\n");
        goto cleanup;
    }
    if (decode_uint32_field(&decInfo->secret_file_size, decInfo->fptr_stego_image) == e_failure)
    {
        goto cleanup;
    }
    carrier_consumed += (uint64_t)SIZE_FIELD_BITS;

    uint64_t payload_carrier = (uint64_t)decInfo->secret_file_size * (uint64_t)BITS_PER_BYTE;
    if (decInfo->secret_file_size == 0U ||
        carrier_consumed + payload_carrier > decInfo->bmp_info.pixel_data_bytes)
    {
        fprintf(stderr,
                "ERROR: Invalid decoded payload size (%u bytes) exceeds image carrier bounds\n",
                decInfo->secret_file_size);
        goto cleanup;
    }
    printf("INFO: Done (%u bytes)\n", decInfo->secret_file_size);

    /* Step 6: Resolve and open decoded output file */
    if (resolve_output_filename(decInfo) == e_failure)
    {
        goto cleanup;
    }

    decInfo->fptr_output_file = fopen(decInfo->resolved_output_fname, "wb");
    if (decInfo->fptr_output_file == NULL)
    {
        perror("fopen");
        fprintf(stderr, "ERROR: Unable to create output file '%s'\n",
                decInfo->resolved_output_fname);
        goto cleanup;
    }
    created_output = true;
    printf("INFO: Opened %s\n", decInfo->resolved_output_fname);

    /* Step 7: Extract secret payload */
    printf("INFO: Decoding secret file data\n");
    if (decode_data_to_file(decInfo) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done\n");

    if (fflush(decInfo->fptr_output_file) != 0 || ferror(decInfo->fptr_output_file))
    {
        fprintf(stderr, "ERROR: Failed to flush decoded output '%s' to disk\n",
                decInfo->resolved_output_fname);
        goto cleanup;
    }

    result = e_success;

cleanup:
    decode_info_close(decInfo);
    if (result == e_failure && created_output && decInfo->resolved_output_fname[0] != '\0')
    {
        (void)remove(decInfo->resolved_output_fname);
    }

    if (result == e_success)
    {
        printf("INFO: ## Decoding Done Successfully ##\n");
    }

    return result;
}

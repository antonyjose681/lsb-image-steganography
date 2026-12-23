/**
 * @file encode.c
 * @brief Streaming LSB image steganography encoder implementation.
 */

#include "encode.h"

#include <limits.h>
#include <string.h>

OperationType check_operation_type(int argc, char *argv[])
{
    if (argc < 2 || argv == NULL || argv[1] == NULL)
    {
        return e_unsupported;
    }

    if (strcmp(argv[1], "-e") == 0)
    {
        return e_encode;
    }
    if (strcmp(argv[1], "-d") == 0)
    {
        return e_decode;
    }
    if (strcmp(argv[1], "-i") == 0 || strcmp(argv[1], "--info") == 0)
    {
        return e_info;
    }
    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)
    {
        return e_help;
    }
    if (strcmp(argv[1], "-v") == 0 || strcmp(argv[1], "--version") == 0)
    {
        return e_version;
    }

    return e_unsupported;
}

void encode_info_init(EncodeInfo *encInfo)
{
    if (encInfo != NULL)
    {
        memset(encInfo, 0, sizeof(*encInfo));
    }
}

void encode_info_close(EncodeInfo *encInfo)
{
    if (encInfo == NULL)
    {
        return;
    }

    if (encInfo->fptr_src_image != NULL)
    {
        fclose(encInfo->fptr_src_image);
        encInfo->fptr_src_image = NULL;
    }
    if (encInfo->fptr_secret != NULL)
    {
        fclose(encInfo->fptr_secret);
        encInfo->fptr_secret = NULL;
    }
    if (encInfo->fptr_stego_image != NULL)
    {
        fclose(encInfo->fptr_stego_image);
        encInfo->fptr_stego_image = NULL;
    }
}

Status read_and_validate_encode_args(int argc, char *argv[], EncodeInfo *encInfo)
{
    if (encInfo == NULL || argv == NULL)
    {
        return e_failure;
    }

    encode_info_init(encInfo);

    if (argc < 4)
    {
        fprintf(stderr, "ERROR: Missing required arguments for encoding\n");
        return e_failure;
    }

    /* argv[2]: Cover BMP image */
    if (!has_bmp_extension(argv[2]))
    {
        fprintf(stderr, "ERROR: Cover image '%s' must have a .bmp extension\n", argv[2]);
        return e_failure;
    }
    encInfo->src_image_fname = argv[2];

    /* argv[3]: Secret file (any text or binary file with bounded extension) */
    if (argv[3][0] == '\0' || strcmp(argv[3], "-p") == 0)
    {
        fprintf(stderr, "ERROR: Missing secret file argument\n");
        return e_failure;
    }

    if (extract_file_extension(argv[3], encInfo->extn_secret_file,
                               sizeof(encInfo->extn_secret_file)) == e_failure)
    {
        fprintf(stderr, "ERROR: Secret file extension exceeds %u characters\n", MAX_FILE_SUFFIX);
        return e_failure;
    }
    encInfo->secret_fname = argv[3];
    encInfo->extn_size = (uint32_t)strlen(encInfo->extn_secret_file);

    /* Parse optional [stego.bmp] and [-p <passcode>] in either order */
    for (int i = 4; i < argc; i++)
    {
        if (strcmp(argv[i], "-p") == 0)
        {
            if (encInfo->passcode != NULL)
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
            encInfo->passcode = pass;
            encInfo->passcode_size = (uint32_t)strlen(pass);
        }
        else if (argv[i][0] == '-')
        {
            fprintf(stderr, "ERROR: Unknown option '%s'\n", argv[i]);
            return e_failure;
        }
        else
        {
            if (encInfo->stego_image_fname != NULL)
            {
                fprintf(stderr, "ERROR: Unexpected extra argument '%s'\n", argv[i]);
                return e_failure;
            }
            if (!has_bmp_extension(argv[i]))
            {
                fprintf(stderr, "ERROR: Output stego image '%s' must have a .bmp extension\n",
                        argv[i]);
                return e_failure;
            }
            encInfo->stego_image_fname = argv[i];
        }
    }

    if (encInfo->stego_image_fname != NULL)
    {
        if (is_same_file_path(encInfo->src_image_fname, encInfo->stego_image_fname))
        {
            fprintf(stderr, "ERROR: Source and destination BMP paths must be different\n");
            return e_failure;
        }
        if (is_same_file_path(encInfo->secret_fname, encInfo->stego_image_fname))
        {
            fprintf(stderr, "ERROR: Secret file and destination BMP paths must be different\n");
            return e_failure;
        }
    }

    return e_success;
}

uint64_t encode_required_carrier_bytes(const EncodeInfo *encInfo)
{
    if (encInfo == NULL)
    {
        return 0ULL;
    }

    uint64_t total_payload_bytes = (uint64_t)encInfo->passcode_size +
                                   1ULL + /* MAGIC_DELIMITER '*' */
                                   (uint64_t)SIZE_FIELD_BYTES +
                                   (uint64_t)encInfo->extn_size +
                                   (uint64_t)SIZE_FIELD_BYTES +
                                   (uint64_t)encInfo->size_secret_file;

    return total_payload_bytes * (uint64_t)BITS_PER_BYTE;
}

Status check_capacity(const EncodeInfo *encInfo)
{
    if (encInfo == NULL)
    {
        return e_failure;
    }

    uint64_t required = encode_required_carrier_bytes(encInfo);
    if (encInfo->bmp_info.pixel_data_bytes < required)
    {
        uint64_t max_payload = bmp_max_payload_bytes(&encInfo->bmp_info,
                                                     encInfo->passcode_size,
                                                     encInfo->extn_size);
        fprintf(stderr,
                "ERROR: Insufficient BMP capacity (secret=%u bytes, max=%llu bytes)\n",
                encInfo->size_secret_file,
                (unsigned long long)max_payload);
        return e_failure;
    }

    return e_success;
}

static Status encode_bytes_to_image(const uint8_t *data, size_t size,
                                    FILE *fptr_src, FILE *fptr_dest)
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
        if (fread(carrier, 1U, carrier_needed, fptr_src) != carrier_needed)
        {
            fprintf(stderr, "ERROR: Unexpected EOF while reading cover BMP pixel data\n");
            return e_failure;
        }

        for (size_t i = 0; i < batch; i++)
        {
            encode_byte_to_lsb(data[offset + i], &carrier[i * BITS_PER_BYTE]);
        }

        if (fwrite(carrier, 1U, carrier_needed, fptr_dest) != carrier_needed)
        {
            fprintf(stderr, "ERROR: Failed to write encoded pixel data to stego BMP\n");
            return e_failure;
        }

        offset += batch;
    }

    return e_success;
}

static Status encode_uint32_field(uint32_t value, FILE *fptr_src, FILE *fptr_dest)
{
    uint8_t carrier[SIZE_FIELD_BITS];

    if (fread(carrier, 1U, sizeof(carrier), fptr_src) != sizeof(carrier))
    {
        fprintf(stderr, "ERROR: Unexpected EOF while reading carrier bytes for 32-bit field\n");
        return e_failure;
    }

    encode_uint32_to_lsb(value, carrier);

    if (fwrite(carrier, 1U, sizeof(carrier), fptr_dest) != sizeof(carrier))
    {
        fprintf(stderr, "ERROR: Failed to write 32-bit encoded field to stego BMP\n");
        return e_failure;
    }

    return e_success;
}

static Status encode_magic_string(EncodeInfo *encInfo)
{
    if (encInfo->passcode != NULL && encInfo->passcode_size > 0U)
    {
        if (encode_bytes_to_image((const uint8_t *)encInfo->passcode,
                                  encInfo->passcode_size,
                                  encInfo->fptr_src_image,
                                  encInfo->fptr_stego_image) == e_failure)
        {
            return e_failure;
        }
    }

    uint8_t delim = (uint8_t)MAGIC_DELIMITER;
    return encode_bytes_to_image(&delim, 1U, encInfo->fptr_src_image, encInfo->fptr_stego_image);
}

static Status encode_secret_file_data(EncodeInfo *encInfo)
{
    uint8_t secret_chunk[IO_CHUNK_BYTES];
    uint32_t remaining = encInfo->size_secret_file;

    while (remaining > 0U)
    {
        size_t to_read = (remaining < sizeof(secret_chunk)) ? (size_t)remaining : sizeof(secret_chunk);
        if (fread(secret_chunk, 1U, to_read, encInfo->fptr_secret) != to_read)
        {
            fprintf(stderr, "ERROR: Failed to read secret file '%s'\n", encInfo->secret_fname);
            return e_failure;
        }

        if (encode_bytes_to_image(secret_chunk, to_read,
                                  encInfo->fptr_src_image,
                                  encInfo->fptr_stego_image) == e_failure)
        {
            return e_failure;
        }

        remaining -= (uint32_t)to_read;
    }

    return e_success;
}

Status do_encoding(EncodeInfo *encInfo)
{
    if (encInfo == NULL || encInfo->src_image_fname == NULL || encInfo->secret_fname == NULL)
    {
        return e_failure;
    }

    bool created_output = false;
    Status result = e_failure;

    printf("INFO: Opening input files\n");

    if (is_directory_path(encInfo->src_image_fname))
    {
        fprintf(stderr, "ERROR: Cover image path '%s' is a directory\n", encInfo->src_image_fname);
        goto cleanup;
    }
    if (is_directory_path(encInfo->secret_fname))
    {
        fprintf(stderr, "ERROR: Secret path '%s' is a directory\n", encInfo->secret_fname);
        goto cleanup;
    }

    encInfo->fptr_src_image = fopen(encInfo->src_image_fname, "rb");
    if (encInfo->fptr_src_image == NULL)
    {
        perror("fopen");
        fprintf(stderr, "ERROR: Unable to open cover image '%s'\n", encInfo->src_image_fname);
        goto cleanup;
    }
    printf("INFO: Opened %s\n", encInfo->src_image_fname);

    encInfo->fptr_secret = fopen(encInfo->secret_fname, "rb");
    if (encInfo->fptr_secret == NULL)
    {
        perror("fopen");
        fprintf(stderr, "ERROR: Unable to open secret file '%s'\n", encInfo->secret_fname);
        goto cleanup;
    }
    printf("INFO: Opened %s\n", encInfo->secret_fname);

    printf("INFO: ## Encoding Procedure Started ##\n");

    /* Step 1: Parse and validate source BMP header */
    printf("INFO: Validating %s BMP header\n", encInfo->src_image_fname);
    if (bmp_parse_header(encInfo->fptr_src_image, &encInfo->bmp_info) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done (%ux%u, %u-bit, %llu pixel bytes)\n",
           encInfo->bmp_info.width,
           encInfo->bmp_info.height,
           encInfo->bmp_info.bits_per_pixel,
           (unsigned long long)encInfo->bmp_info.pixel_data_bytes);

    /* Step 2: Check secret file size */
    printf("INFO: Checking %s size\n", encInfo->secret_fname);
    uint64_t secret_size_64 = 0;
    if (get_file_size_bytes(encInfo->fptr_secret, &secret_size_64) == e_failure)
    {
        fprintf(stderr, "ERROR: Unable to read size of '%s'\n", encInfo->secret_fname);
        goto cleanup;
    }
    if (secret_size_64 == 0ULL)
    {
        fprintf(stderr, "ERROR: Secret file '%s' is empty\n", encInfo->secret_fname);
        goto cleanup;
    }
    if (secret_size_64 > (uint64_t)UINT32_MAX)
    {
        fprintf(stderr, "ERROR: Secret file exceeds 4 GiB protocol limit\n");
        goto cleanup;
    }
    encInfo->size_secret_file = (uint32_t)secret_size_64;
    printf("INFO: Done (%u bytes)\n", encInfo->size_secret_file);

    /* Step 3: Verify BMP pixel capacity */
    printf("INFO: Checking %s capacity to hold %s\n",
           encInfo->src_image_fname, encInfo->secret_fname);
    if (check_capacity(encInfo) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done. Found OK\n");

    /* Step 4: Resolve and open output stego BMP */
    if (encInfo->stego_image_fname == NULL)
    {
        encInfo->stego_image_fname = DEFAULT_STEGO_FILENAME;
        printf("INFO: Output file not mentioned. Creating %s as default\n",
               encInfo->stego_image_fname);
    }

    if (is_same_file_path(encInfo->src_image_fname, encInfo->stego_image_fname))
    {
        fprintf(stderr,
                "ERROR: Output '%s' refers to the same file as cover image; specify a different output path\n",
                encInfo->stego_image_fname);
        goto cleanup;
    }
    if (is_same_file_path(encInfo->secret_fname, encInfo->stego_image_fname))
    {
        fprintf(stderr,
                "ERROR: Output '%s' refers to the same file as secret file; specify a different output path\n",
                encInfo->stego_image_fname);
        goto cleanup;
    }
    if (is_directory_path(encInfo->stego_image_fname))
    {
        fprintf(stderr, "ERROR: Output path '%s' is a directory\n", encInfo->stego_image_fname);
        goto cleanup;
    }

    encInfo->fptr_stego_image = fopen(encInfo->stego_image_fname, "wb");
    if (encInfo->fptr_stego_image == NULL)
    {
        perror("fopen");
        fprintf(stderr, "ERROR: Unable to create stego image '%s'\n", encInfo->stego_image_fname);
        goto cleanup;
    }
    created_output = true;
    printf("INFO: Opened %s\n", encInfo->stego_image_fname);

    /* Step 5: Copy BMP header verbatim */
    printf("INFO: Copying BMP header (%u bytes)\n", encInfo->bmp_info.pixel_offset);
    if (bmp_copy_header(encInfo->fptr_src_image,
                        encInfo->fptr_stego_image,
                        encInfo->bmp_info.pixel_offset) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done\n");

    /* Step 6: Encode magic string / passcode signature */
    printf("INFO: Encoding magic string signature%s\n",
           encInfo->passcode != NULL ? " (with passcode)" : "");
    if (encode_magic_string(encInfo) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done\n");

    /* Step 7: Encode secret file extension size */
    printf("INFO: Encoding %s file extension size (%u)\n",
           encInfo->secret_fname, encInfo->extn_size);
    if (encode_uint32_field(encInfo->extn_size,
                            encInfo->fptr_src_image,
                            encInfo->fptr_stego_image) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done\n");

    /* Step 8: Encode secret file extension */
    printf("INFO: Encoding %s file extension ('%s')\n",
           encInfo->secret_fname, encInfo->extn_secret_file);
    if (encInfo->extn_size > 0U &&
        encode_bytes_to_image((const uint8_t *)encInfo->extn_secret_file,
                              encInfo->extn_size,
                              encInfo->fptr_src_image,
                              encInfo->fptr_stego_image) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done\n");

    /* Step 9: Encode secret file size */
    printf("INFO: Encoding %s file size (%u bytes)\n",
           encInfo->secret_fname, encInfo->size_secret_file);
    if (encode_uint32_field(encInfo->size_secret_file,
                            encInfo->fptr_src_image,
                            encInfo->fptr_stego_image) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done\n");

    /* Step 10: Encode secret file payload */
    printf("INFO: Encoding %s file data\n", encInfo->secret_fname);
    if (encode_secret_file_data(encInfo) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done\n");

    /* Step 11: Copy remaining cover image bytes */
    printf("INFO: Copying remaining image data\n");
    if (bmp_copy_remaining_data(encInfo->fptr_src_image,
                                encInfo->fptr_stego_image) == e_failure)
    {
        goto cleanup;
    }
    printf("INFO: Done\n");

    if (fflush(encInfo->fptr_stego_image) != 0 || ferror(encInfo->fptr_stego_image))
    {
        fprintf(stderr, "ERROR: Failed to flush stego image '%s' to disk\n",
                encInfo->stego_image_fname);
        goto cleanup;
    }

    result = e_success;

cleanup:
    encode_info_close(encInfo);
    if (result == e_failure && created_output && encInfo->stego_image_fname != NULL)
    {
        (void)remove(encInfo->stego_image_fname);
    }

    if (result == e_success)
    {
        printf("INFO: ## Encoding Done Successfully ##\n");
    }

    return result;
}

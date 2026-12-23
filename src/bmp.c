/**
 * @file bmp.c
 * @brief Portable, validated 24/32-bit uncompressed BMP header parser and stream I/O.
 */

#include "bmp.h"
#include "common.h"

#include <limits.h>
#include <string.h>

static uint16_t read_le16(const uint8_t *buf)
{
    return (uint16_t)((uint16_t)buf[0] | ((uint16_t)buf[1] << 8U));
}

static uint32_t read_le32(const uint8_t *buf)
{
    return (uint32_t)buf[0] |
           ((uint32_t)buf[1] << 8U) |
           ((uint32_t)buf[2] << 16U) |
           ((uint32_t)buf[3] << 24U);
}

static int32_t read_le32_signed(const uint8_t *buf)
{
    uint32_t raw = read_le32(buf);
    int32_t value = 0;
    memcpy(&value, &raw, sizeof(value));
    return value;
}

Status bmp_parse_header(FILE *fptr, BmpInfo *info)
{
    if (fptr == NULL || info == NULL)
    {
        return e_failure;
    }

    memset(info, 0, sizeof(*info));

    uint64_t actual_size = 0;
    if (get_file_size_bytes(fptr, &actual_size) == e_failure)
    {
        fprintf(stderr, "ERROR: Failed to determine BMP file size\n");
        return e_failure;
    }

    if (actual_size < BMP_MIN_HEADER_SIZE)
    {
        fprintf(stderr, "ERROR: File is too small to be a valid BMP image\n");
        return e_failure;
    }

    uint8_t header[BMP_MIN_HEADER_SIZE];
    if (fread(header, 1U, sizeof(header), fptr) != sizeof(header))
    {
        fprintf(stderr, "ERROR: Failed to read BMP header\n");
        return e_failure;
    }
    rewind(fptr);

    /* Validate BMP magic signature "BM" */
    if (header[0] != 'B' || header[1] != 'M')
    {
        fprintf(stderr, "ERROR: Invalid BMP signature (expected 'BM')\n");
        return e_failure;
    }

    uint32_t file_size_header = read_le32(&header[2]);
    uint32_t pixel_offset = read_le32(&header[10]);
    uint32_t dib_header_size = read_le32(&header[14]);
    int32_t raw_width = read_le32_signed(&header[18]);
    int32_t raw_height = read_le32_signed(&header[22]);
    uint16_t planes = read_le16(&header[26]);
    uint16_t bpp = read_le16(&header[28]);
    uint32_t compression = read_le32(&header[30]);

    if (dib_header_size < 40U)
    {
        fprintf(stderr, "ERROR: Unsupported BMP DIB header size (%u bytes; expected >= 40)\n",
                dib_header_size);
        return e_failure;
    }

    if (pixel_offset < BMP_MIN_HEADER_SIZE ||
        (uint64_t)pixel_offset < 14ULL + (uint64_t)dib_header_size ||
        (uint64_t)pixel_offset >= actual_size)
    {
        fprintf(stderr, "ERROR: Invalid BMP pixel data offset (%u)\n", pixel_offset);
        return e_failure;
    }

    if (raw_width <= 0 || raw_height == 0 || raw_height == INT32_MIN)
    {
        fprintf(stderr, "ERROR: Invalid BMP dimensions (%d x %d)\n", raw_width, raw_height);
        return e_failure;
    }

    if (planes != 1U)
    {
        fprintf(stderr, "ERROR: Unsupported BMP color plane count (%u)\n", planes);
        return e_failure;
    }

    if (bpp != 24U && bpp != 32U)
    {
        fprintf(stderr, "ERROR: Unsupported BMP color depth (%u bpp; expected 24 or 32 bpp)\n",
                bpp);
        return e_failure;
    }

    if (compression != 0U)
    {
        fprintf(stderr, "ERROR: Compressed BMP images are not supported (compression=%u)\n",
                compression);
        return e_failure;
    }

    uint32_t width = (uint32_t)raw_width;
    bool top_down = (raw_height < 0);
    uint32_t height = top_down ? (uint32_t)(-raw_height) : (uint32_t)raw_height;

    /* BMP scanlines are padded to a 4-byte boundary */
    uint64_t bytes_per_pixel = (uint64_t)(bpp / 8U);
    uint64_t raw_row = (uint64_t)width * bytes_per_pixel;
    uint64_t row_stride = (raw_row + 3ULL) & ~3ULL;

    if (height > 0U && row_stride > (UINT64_MAX - (uint64_t)pixel_offset) / (uint64_t)height)
    {
        fprintf(stderr, "ERROR: BMP pixel dimensions overflow size limits\n");
        return e_failure;
    }

    uint64_t expected_pixel_bytes = row_stride * (uint64_t)height;
    uint64_t available_pixel_bytes = actual_size - (uint64_t)pixel_offset;

    if (available_pixel_bytes < expected_pixel_bytes)
    {
        fprintf(stderr,
                "ERROR: Truncated BMP file (expected at least %llu pixel bytes, found %llu)\n",
                (unsigned long long)expected_pixel_bytes,
                (unsigned long long)available_pixel_bytes);
        return e_failure;
    }

    info->file_size_header = file_size_header;
    info->actual_file_size = actual_size;
    info->pixel_offset = pixel_offset;
    info->dib_header_size = dib_header_size;
    info->width = width;
    info->height = height;
    info->top_down = top_down;
    info->bits_per_pixel = bpp;
    info->compression = compression;
    info->pixel_data_bytes = expected_pixel_bytes;

    return e_success;
}

uint64_t bmp_max_payload_bytes(const BmpInfo *info, size_t passcode_len, size_t ext_len)
{
    if (info == NULL)
    {
        return 0ULL;
    }

    uint64_t total_storable = info->pixel_data_bytes / BITS_PER_BYTE;
    uint64_t overhead = (uint64_t)passcode_len + 1ULL +
                        (uint64_t)SIZE_FIELD_BYTES + (uint64_t)ext_len +
                        (uint64_t)SIZE_FIELD_BYTES;

    if (total_storable <= overhead)
    {
        return 0ULL;
    }

    uint64_t max_payload = total_storable - overhead;
    if (max_payload > (uint64_t)UINT32_MAX)
    {
        max_payload = (uint64_t)UINT32_MAX;
    }

    return max_payload;
}

Status bmp_copy_header(FILE *fptr_src, FILE *fptr_dest, uint32_t pixel_offset)
{
    if (fptr_src == NULL || fptr_dest == NULL || pixel_offset < BMP_MIN_HEADER_SIZE)
    {
        return e_failure;
    }

    rewind(fptr_src);

    uint8_t buf[STREAM_BUF_SIZE];
    uint32_t remaining = pixel_offset;

    while (remaining > 0U)
    {
        size_t chunk = (remaining < sizeof(buf)) ? (size_t)remaining : sizeof(buf);
        if (fread(buf, 1U, chunk, fptr_src) != chunk)
        {
            fprintf(stderr, "ERROR: Failed to read BMP header from source image\n");
            return e_failure;
        }
        if (fwrite(buf, 1U, chunk, fptr_dest) != chunk)
        {
            fprintf(stderr, "ERROR: Failed to write BMP header to destination image\n");
            return e_failure;
        }
        remaining -= (uint32_t)chunk;
    }

    return e_success;
}

Status bmp_copy_remaining_data(FILE *fptr_src, FILE *fptr_dest)
{
    if (fptr_src == NULL || fptr_dest == NULL)
    {
        return e_failure;
    }

    uint8_t buf[STREAM_BUF_SIZE];
    size_t nread = 0;

    while ((nread = fread(buf, 1U, sizeof(buf), fptr_src)) > 0U)
    {
        if (fwrite(buf, 1U, nread, fptr_dest) != nread)
        {
            fprintf(stderr, "ERROR: Failed to write remaining image data\n");
            return e_failure;
        }
    }

    if (ferror(fptr_src))
    {
        fprintf(stderr, "ERROR: Failed while reading remaining source image data\n");
        clearerr(fptr_src);
        return e_failure;
    }

    return e_success;
}

Status bmp_print_info(const char *bmp_path)
{
    if (bmp_path == NULL || !has_bmp_extension(bmp_path))
    {
        fprintf(stderr, "ERROR: File '%s' must have a .bmp extension\n",
                bmp_path != NULL ? bmp_path : "(null)");
        return e_failure;
    }

    if (is_directory_path(bmp_path))
    {
        fprintf(stderr, "ERROR: '%s' is a directory, not a BMP file\n", bmp_path);
        return e_failure;
    }

    FILE *fptr = fopen(bmp_path, "rb");
    if (fptr == NULL)
    {
        perror("fopen");
        fprintf(stderr, "ERROR: Unable to open BMP file '%s'\n", bmp_path);
        return e_failure;
    }

    BmpInfo info;
    Status st = bmp_parse_header(fptr, &info);
    fclose(fptr);

    if (st == e_failure)
    {
        return e_failure;
    }

    uint64_t max_txt = bmp_max_payload_bytes(&info, 0U, 4U);
    printf("BMP Image Analysis: %s\n", bmp_path);
    printf("  Dimensions       : %u x %u px (%s)\n",
           info.width, info.height, info.top_down ? "top-down" : "bottom-up");
    printf("  Color Depth      : %u bpp (uncompressed BI_RGB)\n", info.bits_per_pixel);
    printf("  Header Size      : %u bytes\n", info.pixel_offset);
    printf("  File Size        : %llu bytes\n", (unsigned long long)info.actual_file_size);
    printf("  Pixel Data       : %llu bytes\n", (unsigned long long)info.pixel_data_bytes);
    printf("  Max Secret Size  : %llu bytes (%.2f KB) [for .txt, no passcode]\n",
           (unsigned long long)max_txt, (double)max_txt / 1024.0);

    return e_success;
}

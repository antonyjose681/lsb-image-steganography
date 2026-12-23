/**
 * @file common.c
 * @brief Shared LSB bit helpers, path/extension validation, and file utilities.
 */

#include "common.h"

#include <ctype.h>
#include <string.h>

void encode_byte_to_lsb(uint8_t byte, uint8_t image_buf[BITS_PER_BYTE])
{
    for (uint32_t i = 0; i < BITS_PER_BYTE; i++)
    {
        uint8_t bit = (uint8_t)((byte >> (7U - i)) & 0x01U);
        image_buf[i] = (uint8_t)((image_buf[i] & 0xFEU) | bit);
    }
}

uint8_t decode_lsb_to_byte(const uint8_t image_buf[BITS_PER_BYTE])
{
    uint8_t value = 0;
    for (uint32_t i = 0; i < BITS_PER_BYTE; i++)
    {
        value = (uint8_t)((value << 1U) | (image_buf[i] & 0x01U));
    }
    return value;
}

void encode_uint32_to_lsb(uint32_t value, uint8_t image_buf[SIZE_FIELD_BITS])
{
    for (uint32_t i = 0; i < SIZE_FIELD_BITS; i++)
    {
        uint8_t bit = (uint8_t)((value >> (31U - i)) & 0x01U);
        image_buf[i] = (uint8_t)((image_buf[i] & 0xFEU) | bit);
    }
}

uint32_t decode_lsb_to_uint32(const uint8_t image_buf[SIZE_FIELD_BITS])
{
    uint32_t value = 0;
    for (uint32_t i = 0; i < SIZE_FIELD_BITS; i++)
    {
        value = (value << 1U) | (uint32_t)(image_buf[i] & 0x01U);
    }
    return value;
}

static const char *find_basename(const char *path)
{
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *sep = slash;

    if (bslash != NULL && (sep == NULL || bslash > sep))
    {
        sep = bslash;
    }

    return (sep != NULL) ? (sep + 1) : path;
}

bool has_bmp_extension(const char *path)
{
    if (path == NULL)
    {
        return false;
    }

    const char *base = find_basename(path);
    const char *dot = strrchr(base, '.');
    if (dot == NULL || dot == base)
    {
        return false;
    }

    if (strlen(dot) != 4U)
    {
        return false;
    }

    return (tolower((unsigned char)dot[1]) == 'b' &&
            tolower((unsigned char)dot[2]) == 'm' &&
            tolower((unsigned char)dot[3]) == 'p');
}

Status extract_file_extension(const char *path, char *out_ext, size_t out_size)
{
    if (path == NULL || out_ext == NULL || out_size == 0U)
    {
        return e_failure;
    }

    const char *base = find_basename(path);
    const char *dot = strrchr(base, '.');

    /* No extension (or hidden dotfile like ".env" with no extension) */
    if (dot == NULL || dot == base || dot[1] == '\0')
    {
        out_ext[0] = '\0';
        return e_success;
    }

    size_t len = strlen(dot);
    if (len >= out_size)
    {
        return e_failure;
    }

    memcpy(out_ext, dot, len + 1U);
    return e_success;
}

bool is_safe_extension(const char *ext)
{
    if (ext == NULL)
    {
        return false;
    }

    size_t len = strlen(ext);
    if (len == 0U)
    {
        return true;
    }

    if (len > MAX_FILE_SUFFIX || len < 2U || ext[0] != '.')
    {
        return false;
    }

    for (size_t i = 0; i < len; i++)
    {
        unsigned char ch = (unsigned char)ext[i];
        if (ch < 0x21U || ch > 0x7EU)
        {
            return false;
        }
        if (ch == '/' || ch == '\\' || ch == ':' || ch == '*' ||
            ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|')
        {
            return false;
        }
        if (ch == '.' && i > 0U && ext[i - 1U] == '.')
        {
            return false;
        }
    }

    return true;
}

Status validate_passcode(const char *passcode)
{
    if (passcode == NULL)
    {
        return e_success;
    }

    size_t len = strlen(passcode);
    if (len == 0U || len > MAX_PASSCODE_LEN)
    {
        fprintf(stderr, "ERROR: Passcode length must be between 1 and %u characters\n",
                MAX_PASSCODE_LEN);
        return e_failure;
    }

    if (strchr(passcode, MAGIC_DELIMITER) != NULL)
    {
        fprintf(stderr, "ERROR: Passcode cannot contain reserved delimiter '%c'\n",
                MAGIC_DELIMITER);
        return e_failure;
    }

    return e_success;
}

Status get_file_size_bytes(FILE *fptr, uint64_t *out_size)
{
    if (fptr == NULL || out_size == NULL)
    {
        return e_failure;
    }

    if (fseek(fptr, 0L, SEEK_END) != 0)
    {
        return e_failure;
    }

    long pos = ftell(fptr);
    if (pos < 0L)
    {
        return e_failure;
    }

    rewind(fptr);
    *out_size = (uint64_t)pos;
    return e_success;
}

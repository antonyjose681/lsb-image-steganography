/**
 * @file test_unit.c
 * @brief Automated C11 unit and integration test suite for LSB Image Steganography.
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bmp.h"
#include "common.h"
#include "decode.h"
#include "encode.h"
#include "types.h"

static int tests_run = 0;

#define RUN_TEST(fn)                                    \
    do                                                  \
    {                                                   \
        printf("[TEST] %-48s ... ", #fn);               \
        fflush(stdout);                                 \
        fn();                                           \
        fflush(stderr);                                 \
        tests_run++;                                    \
        printf("PASS\n");                               \
    } while (0)

/* ---------- Helpers for generating synthetic test BMP & binary files ---------- */

static void write_le16(uint8_t *buf, uint16_t v)
{
    buf[0] = (uint8_t)(v & 0xFFU);
    buf[1] = (uint8_t)((v >> 8U) & 0xFFU);
}

static void write_le32(uint8_t *buf, uint32_t v)
{
    buf[0] = (uint8_t)(v & 0xFFU);
    buf[1] = (uint8_t)((v >> 8U) & 0xFFU);
    buf[2] = (uint8_t)((v >> 16U) & 0xFFU);
    buf[3] = (uint8_t)((v >> 24U) & 0xFFU);
}

static void create_synthetic_bmp_ex(const char *path, int32_t width, int32_t height,
                                    uint16_t bpp, uint32_t compression,
                                    uint32_t dib_size, uint32_t pixel_offset)
{
    assert(dib_size >= 40U);
    assert(pixel_offset >= BMP_MIN_HEADER_SIZE);
    assert(pixel_offset >= 14U + dib_size);
    assert(pixel_offset <= 256U);

    uint32_t abs_h = (height < 0) ? (uint32_t)(-height) : (uint32_t)height;
    uint32_t bytes_per_px = (uint32_t)(bpp / 8U);
    uint32_t row_stride = (((uint32_t)width * bytes_per_px) + 3U) & ~3U;
    uint32_t pixel_bytes = row_stride * abs_h;
    uint32_t file_size = pixel_offset + pixel_bytes;

    uint8_t header[256];
    memset(header, 0, sizeof(header));
    header[0] = 'B';
    header[1] = 'M';
    write_le32(&header[2], file_size);
    write_le32(&header[10], pixel_offset);
    write_le32(&header[14], dib_size);
    write_le32(&header[18], (uint32_t)width);
    write_le32(&header[22], (uint32_t)height);
    write_le16(&header[26], 1U);
    write_le16(&header[28], bpp);
    write_le32(&header[30], compression);
    write_le32(&header[34], pixel_bytes);

    /* Fill extended header region with deterministic pattern to verify verbatim copy */
    for (uint32_t i = BMP_MIN_HEADER_SIZE; i < pixel_offset; i++)
    {
        header[i] = (uint8_t)((i * 29U + 5U) & 0xFFU);
    }

    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(header, 1U, pixel_offset, fp) == pixel_offset);

    for (uint32_t i = 0; i < pixel_bytes; i++)
    {
        uint8_t px = (uint8_t)((i * 37U + 13U) & 0xFFU);
        assert(fputc(px, fp) != EOF);
    }
    fclose(fp);
}

static void create_synthetic_bmp(const char *path, int32_t width, int32_t height,
                                 uint16_t bpp, uint32_t compression)
{
    create_synthetic_bmp_ex(path, width, height, bpp, compression, 40U, BMP_MIN_HEADER_SIZE);
}

static bool file_exists(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL)
    {
        return false;
    }
    fclose(fp);
    return true;
}

static void craft_raw_stego_bmp(const char *path, int32_t width, int32_t height,
                                const uint8_t *embedded_bytes, size_t embedded_len)
{
    create_synthetic_bmp(path, width, height, 24, 0);

    FILE *fp = fopen(path, "r+b");
    assert(fp != NULL);
    assert(fseek(fp, (long)BMP_MIN_HEADER_SIZE, SEEK_SET) == 0);

    for (size_t i = 0; i < embedded_len; i++)
    {
        uint8_t carrier[BITS_PER_BYTE];
        long pos = ftell(fp);
        assert(pos >= 0L);
        assert(fread(carrier, 1U, sizeof(carrier), fp) == sizeof(carrier));
        encode_byte_to_lsb(embedded_bytes[i], carrier);
        assert(fseek(fp, pos, SEEK_SET) == 0);
        assert(fwrite(carrier, 1U, sizeof(carrier), fp) == sizeof(carrier));
        assert(fflush(fp) == 0);
    }

    fclose(fp);
}

static void write_file_bytes(const char *path, const uint8_t *data, size_t len)
{
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    if (len > 0U)
    {
        assert(fwrite(data, 1U, len, fp) == len);
    }
    fclose(fp);
}

static bool files_equal(const char *path_a, const char *path_b)
{
    FILE *fa = fopen(path_a, "rb");
    FILE *fb = fopen(path_b, "rb");
    if (fa == NULL || fb == NULL)
    {
        if (fa != NULL) fclose(fa);
        if (fb != NULL) fclose(fb);
        return false;
    }

    bool equal = true;
    for (;;)
    {
        int ca = fgetc(fa);
        int cb = fgetc(fb);
        if (ca != cb)
        {
            equal = false;
            break;
        }
        if (ca == EOF)
        {
            break;
        }
    }

    fclose(fa);
    fclose(fb);
    return equal;
}

/* ---------- Unit Tests ---------- */

static void test_lsb_byte_roundtrip_all_values(void)
{
    for (uint32_t v = 0; v <= 255U; v++)
    {
        uint8_t carrier[BITS_PER_BYTE] = {0xAA, 0x54, 0xFE, 0x01, 0x80, 0x7F, 0xC2, 0x3D};
        uint8_t original[BITS_PER_BYTE];
        memcpy(original, carrier, sizeof(carrier));

        encode_byte_to_lsb((uint8_t)v, carrier);
        uint8_t decoded = decode_lsb_to_byte(carrier);
        assert(decoded == (uint8_t)v);

        /* Verify upper 7 bits of every carrier byte remain untouched */
        for (size_t i = 0; i < BITS_PER_BYTE; i++)
        {
            assert((carrier[i] & 0xFEU) == (original[i] & 0xFEU));
        }
    }
}

static void test_lsb_uint32_roundtrip(void)
{
    const uint32_t values[] = {
        0U, 1U, 4U, 255U, 256U, 65535U, 0x12345678U, 0x80000000U, 0x55AA55AAU, 0xFFFFFFFFU
    };

    for (size_t idx = 0; idx < sizeof(values) / sizeof(values[0]); idx++)
    {
        uint8_t carrier[SIZE_FIELD_BITS];
        uint8_t original[SIZE_FIELD_BITS];
        for (size_t i = 0; i < SIZE_FIELD_BITS; i++)
        {
            carrier[i] = (uint8_t)((i * 19U + 7U) & 0xFFU);
        }
        memcpy(original, carrier, sizeof(carrier));

        encode_uint32_to_lsb(values[idx], carrier);
        assert(decode_lsb_to_uint32(carrier) == values[idx]);

        for (size_t i = 0; i < SIZE_FIELD_BITS; i++)
        {
            assert((carrier[i] & 0xFEU) == (original[i] & 0xFEU));
        }
    }
}

static void test_path_and_extension_helpers(void)
{
    /* has_bmp_extension */
    assert(has_bmp_extension("image.bmp"));
    assert(has_bmp_extension("IMAGE.BMP"));
    assert(has_bmp_extension("./sample_data/beautiful.bmp"));
    assert(has_bmp_extension("../dir.v1/photo.BmP"));
    assert(has_bmp_extension("C:\\dir.1\\cover.bmp"));
    assert(!has_bmp_extension("no_extension"));
    assert(!has_bmp_extension(".bmp"));
    assert(!has_bmp_extension("image.bmp.txt"));
    assert(!has_bmp_extension("image.png"));
    assert(!has_bmp_extension(NULL));

    /* extract_file_extension */
    char ext[MAX_FILE_SUFFIX + 1];
    assert(extract_file_extension("secret.txt", ext, sizeof(ext)) == e_success);
    assert(strcmp(ext, ".txt") == 0);

    assert(extract_file_extension("./dir.v2/archive.tar.gz", ext, sizeof(ext)) == e_success);
    assert(strcmp(ext, ".gz") == 0);

    assert(extract_file_extension("./dir.v2/Makefile", ext, sizeof(ext)) == e_success);
    assert(strcmp(ext, "") == 0);

    assert(extract_file_extension(".env", ext, sizeof(ext)) == e_success);
    assert(strcmp(ext, "") == 0);

    assert(extract_file_extension("file.averylongextensionname", ext, sizeof(ext)) == e_failure);

    /* is_safe_extension */
    assert(is_safe_extension(""));
    assert(is_safe_extension(".txt"));
    assert(is_safe_extension(".c"));
    assert(is_safe_extension(".json"));
    assert(!is_safe_extension("txt"));
    assert(!is_safe_extension(".."));
    assert(!is_safe_extension("./evil"));
    assert(!is_safe_extension(".a\\b"));
    assert(!is_safe_extension(".a*b"));
    assert(!is_safe_extension(".txt."));

    /* is_same_file_path */
    assert(is_same_file_path("cover.bmp", "cover.bmp"));
    assert(is_same_file_path("./cover.bmp", "cover.bmp"));
    assert(is_same_file_path("dir//./cover.bmp", "dir/cover.bmp"));
    assert(!is_same_file_path("cover.bmp", "stego.bmp"));
    assert(!is_same_file_path(NULL, "cover.bmp"));

    /* OperationType version check */
    char *v1[] = {"lsb_steg", "-v"};
    char *v2[] = {"lsb_steg", "--version"};
    assert(check_operation_type(2, v1) == e_version);
    assert(check_operation_type(2, v2) == e_version);

    /* validate_passcode */
    assert(validate_passcode(NULL) == e_success);
    assert(validate_passcode("secret123") == e_success);
    assert(validate_passcode("") == e_failure);
    assert(validate_passcode("bad*pass") == e_failure);

    char long_pass[MAX_PASSCODE_LEN + 2];
    memset(long_pass, 'a', MAX_PASSCODE_LEN + 1);
    long_pass[MAX_PASSCODE_LEN + 1] = '\0';
    assert(validate_passcode(long_pass) == e_failure);
}

static void test_bmp_parser_valid_and_invalid(void)
{
    const char *bmp24 = "build/test_24.bmp";
    const char *bmp32 = "build/test_32_topdown.bmp";
    const char *bmp_bad = "build/test_invalid.bmp";

    /* 24-bit odd width (11 px -> 33 bytes -> padded to 36 bytes/row * 10 = 360 bytes) */
    create_synthetic_bmp(bmp24, 11, 10, 24, 0);
    FILE *fp = fopen(bmp24, "rb");
    assert(fp != NULL);
    BmpInfo info;
    assert(bmp_parse_header(fp, &info) == e_success);
    assert(info.width == 11U && info.height == 10U && !info.top_down);
    assert(info.bits_per_pixel == 24U && info.pixel_data_bytes == 360ULL);
    fclose(fp);

    /* 32-bit top-down (negative height = -8) */
    create_synthetic_bmp(bmp32, 16, -8, 32, 0);
    fp = fopen(bmp32, "rb");
    assert(fp != NULL);
    assert(bmp_parse_header(fp, &info) == e_success);
    assert(info.width == 16U && info.height == 8U && info.top_down);
    assert(info.bits_per_pixel == 32U && info.pixel_data_bytes == 512ULL);
    fclose(fp);

    /* Compressed BMP rejected */
    create_synthetic_bmp(bmp_bad, 16, 16, 24, 1);
    fp = fopen(bmp_bad, "rb");
    assert(fp != NULL);
    assert(bmp_parse_header(fp, &info) == e_failure);
    fclose(fp);

    /* 8-bit palette BMP rejected */
    create_synthetic_bmp(bmp_bad, 16, 16, 8, 0);
    fp = fopen(bmp_bad, "rb");
    assert(fp != NULL);
    assert(bmp_parse_header(fp, &info) == e_failure);
    fclose(fp);

    /* Non-BM signature rejected */
    const uint8_t junk[64] = {'P', 'N', 'G', 0};
    write_file_bytes(bmp_bad, junk, sizeof(junk));
    fp = fopen(bmp_bad, "rb");
    assert(fp != NULL);
    assert(bmp_parse_header(fp, &info) == e_failure);
    fclose(fp);

    /* Truncated BMP rejected */
    create_synthetic_bmp(bmp_bad, 20, 20, 24, 0);
    FILE *ftrunc = fopen(bmp_bad, "rb");
    assert(ftrunc != NULL);
    uint8_t partial[100];
    assert(fread(partial, 1U, sizeof(partial), ftrunc) == sizeof(partial));
    fclose(ftrunc);
    write_file_bytes(bmp_bad, partial, sizeof(partial));
    fp = fopen(bmp_bad, "rb");
    assert(fp != NULL);
    assert(bmp_parse_header(fp, &info) == e_failure);
    fclose(fp);

    (void)remove(bmp24);
    (void)remove(bmp32);
    (void)remove(bmp_bad);
}

static void test_cli_arg_validation(void)
{
    EncodeInfo enc;
    DecodeInfo dec;

    /* Valid encode with output and passcode */
    char *e1[] = {"lsb_steg", "-e", "./dir.1/cover.bmp", "./dir.2/msg.txt", "out.bmp", "-p", "pass"};
    assert(read_and_validate_encode_args(7, e1, &enc) == e_success);
    assert(strcmp(enc.stego_image_fname, "out.bmp") == 0);
    assert(strcmp(enc.passcode, "pass") == 0);

    /* Valid encode with passcode and default output omitted */
    char *e2[] = {"lsb_steg", "-e", "cover.bmp", "msg.txt", "-p", "pass"};
    assert(read_and_validate_encode_args(6, e2, &enc) == e_success);
    assert(enc.stego_image_fname == NULL);
    assert(strcmp(enc.passcode, "pass") == 0);

    /* Reject identical source and output BMP */
    char *e3[] = {"lsb_steg", "-e", "cover.bmp", "msg.txt", "cover.bmp"};
    assert(read_and_validate_encode_args(5, e3, &enc) == e_failure);

    /* Reject missing passcode value */
    char *e4[] = {"lsb_steg", "-e", "cover.bmp", "msg.txt", "-p"};
    assert(read_and_validate_encode_args(5, e4, &enc) == e_failure);

    /* Valid decode with passcode and no output file */
    char *d1[] = {"lsb_steg", "-d", "stego.bmp", "-p", "pass"};
    assert(read_and_validate_decode_args(5, d1, &dec) == e_success);
    assert(dec.requested_output_fname == NULL);
    assert(strcmp(dec.passcode, "pass") == 0);

    /* Reject decode missing stego BMP */
    char *d2[] = {"lsb_steg", "-d"};
    assert(read_and_validate_decode_args(2, d2, &dec) == e_failure);
}

static void test_encode_decode_roundtrip_and_passcodes(void)
{
    const char *cover = "build/rt_cover.bmp";
    const char *secret = "build/rt_secret.txt";
    const char *stego = "build/rt_stego.bmp";
    const char *out = "build/rt_decoded.txt";

    create_synthetic_bmp(cover, 64, 64, 24, 0);
    const char *msg = "Hello, LSB Steganography! Testing passcode protection.\nLine 2.";
    write_file_bytes(secret, (const uint8_t *)msg, strlen(msg));

    /* Encode with passcode */
    EncodeInfo enc;
    char *eargv[] = {"lsb_steg", "-e", (char *)cover, (char *)secret, (char *)stego, "-p", "key42"};
    assert(read_and_validate_encode_args(7, eargv, &enc) == e_success);
    assert(do_encoding(&enc) == e_success);

    /* Decode with correct passcode */
    DecodeInfo dec;
    char *dargv_ok[] = {"lsb_steg", "-d", (char *)stego, (char *)out, "-p", "key42"};
    assert(read_and_validate_decode_args(6, dargv_ok, &dec) == e_success);
    assert(do_decoding(&dec) == e_success);
    assert(files_equal(secret, out));

    /* Wrong passcode must fail */
    char *dargv_bad[] = {"lsb_steg", "-d", (char *)stego, (char *)out, "-p", "wrong"};
    assert(read_and_validate_decode_args(6, dargv_bad, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);

    /* Missing passcode must fail */
    char *dargv_none[] = {"lsb_steg", "-d", (char *)stego, (char *)out};
    assert(read_and_validate_decode_args(4, dargv_none, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);

    /* Prefix passcode must fail */
    char *dargv_prefix[] = {"lsb_steg", "-d", (char *)stego, (char *)out, "-p", "key4"};
    assert(read_and_validate_decode_args(6, dargv_prefix, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);

    /* Decoding a plain unmodified cover image must fail */
    char *dargv_plain[] = {"lsb_steg", "-d", (char *)cover, (char *)out};
    assert(read_and_validate_decode_args(4, dargv_plain, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);

    (void)remove(cover);
    (void)remove(secret);
    (void)remove(stego);
    (void)remove(out);
}

static void test_binary_multichunk_and_no_extension(void)
{
    const char *cover = "build/bin_cover.bmp";
    const char *secret_bin = "build/bin_payload"; /* intentionally no extension */
    const char *stego = "build/bin_stego.bmp";
    const char *out = "build/bin_recovered";

    /* 32-bit top-down BMP: 200 x 120 * 4 = 96,000 pixel bytes -> ~12,000 bytes capacity */
    create_synthetic_bmp(cover, 200, -120, 32, 0);

    /* 5000-byte binary payload (spans ~10 streaming chunks) including 0x00, 0x1A, 0xFF, \r, \n */
    uint8_t payload[5000];
    for (size_t i = 0; i < sizeof(payload); i++)
    {
        payload[i] = (uint8_t)((i * 73U + (i >> 3U)) & 0xFFU);
    }
    payload[0] = 0x00;
    payload[1] = 0x1A;
    payload[2] = '\r';
    payload[3] = '\n';
    payload[4] = 0xFF;
    write_file_bytes(secret_bin, payload, sizeof(payload));

    EncodeInfo enc;
    char *eargv[] = {"lsb_steg", "-e", (char *)cover, (char *)secret_bin, (char *)stego};
    assert(read_and_validate_encode_args(5, eargv, &enc) == e_success);
    assert(enc.extn_size == 0U);
    assert(do_encoding(&enc) == e_success);

    DecodeInfo dec;
    char *dargv[] = {"lsb_steg", "-d", (char *)stego, (char *)out};
    assert(read_and_validate_decode_args(4, dargv, &dec) == e_success);
    assert(do_decoding(&dec) == e_success);
    assert(dec.extn_size == 0U);
    assert(dec.secret_file_size == sizeof(payload));
    assert(files_equal(secret_bin, out));

    (void)remove(cover);
    (void)remove(secret_bin);
    (void)remove(stego);
    (void)remove(out);
}

static void test_exact_capacity_boundary_and_empty_secret(void)
{
    const char *cover = "build/cap_cover.bmp";
    const char *secret_fit = "build/cap_fit.txt";
    const char *secret_over = "build/cap_over.txt";
    const char *secret_empty = "build/cap_empty.txt";
    const char *stego = "build/cap_stego.bmp";
    const char *out = "build/cap_out.txt";

    /* 16 x 10 x 3 = 480 pixel bytes -> 60 total storable bytes.
     * Overhead for ".txt" (4 bytes) + no passcode = 0 + 1 + 4 + 4 + 4 = 13 bytes.
     * Exact max payload = 60 - 13 = 47 bytes! */
    create_synthetic_bmp(cover, 16, 10, 24, 0);

    FILE *fp = fopen(cover, "rb");
    assert(fp != NULL);
    BmpInfo info;
    assert(bmp_parse_header(fp, &info) == e_success);
    fclose(fp);

    uint64_t max_bytes = bmp_max_payload_bytes(&info, 0U, 4U);
    assert(max_bytes == 47ULL);

    uint8_t exact_buf[47];
    memset(exact_buf, 'A', sizeof(exact_buf));
    write_file_bytes(secret_fit, exact_buf, sizeof(exact_buf));

    uint8_t over_buf[48];
    memset(over_buf, 'B', sizeof(over_buf));
    write_file_bytes(secret_over, over_buf, sizeof(over_buf));

    write_file_bytes(secret_empty, NULL, 0U);

    /* Exact boundary: 47 bytes MUST succeed and decode identically */
    EncodeInfo enc;
    char *e_fit[] = {"lsb_steg", "-e", (char *)cover, (char *)secret_fit, (char *)stego};
    assert(read_and_validate_encode_args(5, e_fit, &enc) == e_success);
    assert(do_encoding(&enc) == e_success);

    DecodeInfo dec;
    char *d_fit[] = {"lsb_steg", "-d", (char *)stego, (char *)out};
    assert(read_and_validate_decode_args(4, d_fit, &dec) == e_success);
    assert(do_decoding(&dec) == e_success);
    assert(files_equal(secret_fit, out));

    /* Overflow by 1 byte: 48 bytes MUST fail */
    char *e_over[] = {"lsb_steg", "-e", (char *)cover, (char *)secret_over, (char *)stego};
    assert(read_and_validate_encode_args(5, e_over, &enc) == e_success);
    assert(do_encoding(&enc) == e_failure);

    /* Empty secret file MUST fail */
    char *e_empty[] = {"lsb_steg", "-e", (char *)cover, (char *)secret_empty, (char *)stego};
    assert(read_and_validate_encode_args(5, e_empty, &enc) == e_success);
    assert(do_encoding(&enc) == e_failure);

    (void)remove(cover);
    (void)remove(secret_fit);
    (void)remove(secret_over);
    (void)remove(secret_empty);
    (void)remove(stego);
    (void)remove(out);
}

static void test_same_file_and_directory_guards(void)
{
    const char *cover = "build/sf_cover.bmp";
    const char *cover_alias = "./build//./sf_cover.bmp";
    const char *cover_backup = "build/sf_cover_bak.bmp";
    const char *secret_bmp = "build/sf_secret.bmp";
    const char *secret_alias = "./build/sf_secret.bmp";
    const char *stego = "build/sf_stego.bmp";
    const char *stego_alias = "./build/sf_stego.bmp";

    create_synthetic_bmp(cover, 32, 32, 24, 0);
    create_synthetic_bmp(cover_backup, 32, 32, 24, 0);
    create_synthetic_bmp(secret_bmp, 4, 4, 24, 0);

    /* Reject aliased cover == output without destroying cover */
    EncodeInfo enc;
    char *e_same_cover[] = {"lsb_steg", "-e", (char *)cover, (char *)secret_bmp, (char *)cover_alias};
    assert(read_and_validate_encode_args(5, e_same_cover, &enc) == e_failure);
    assert(files_equal(cover, cover_backup));

    /* Reject aliased secret == output without destroying secret */
    char *e_same_secret[] = {"lsb_steg", "-e", (char *)cover, (char *)secret_bmp, (char *)secret_alias};
    assert(read_and_validate_encode_args(5, e_same_secret, &enc) == e_failure);
    assert(file_exists(secret_bmp));

    /* Valid encode, then reject decode overwriting aliased stego */
    char *e_ok[] = {"lsb_steg", "-e", (char *)cover, (char *)secret_bmp, (char *)stego};
    assert(read_and_validate_encode_args(5, e_ok, &enc) == e_success);
    assert(do_encoding(&enc) == e_success);

    DecodeInfo dec;
    char *d_same[] = {"lsb_steg", "-d", (char *)stego, (char *)stego_alias};
    assert(read_and_validate_decode_args(4, d_same, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);
    assert(file_exists(stego));

    /* Directory path rejected as secret input */
    char *e_dir[] = {"lsb_steg", "-e", (char *)cover, "build", (char *)stego};
    assert(read_and_validate_encode_args(5, e_dir, &enc) == e_success);
    assert(do_encoding(&enc) == e_failure);

    (void)remove(cover);
    (void)remove(cover_backup);
    (void)remove(secret_bmp);
    (void)remove(stego);
}

static void test_odd_width_and_extended_bmp_header(void)
{
    const char *odd_cover = "build/odd_cover.bmp";
    const char *odd_stego = "build/odd_stego.bmp";
    const char *ext_cover = "build/ext_hdr_cover.bmp";
    const char *ext_stego = "build/ext_hdr_stego.bmp";
    const char *secret = "build/hdr_secret.dat";
    const char *out = "build/hdr_out.dat";

    const uint8_t payload[] = "Odd-width scanline padding + extended BMPV5 header test!";
    write_file_bytes(secret, payload, sizeof(payload) - 1U);

    /* 1. Odd width (11x40 24-bit -> 36 bytes/row * 40 = 1440 carrier bytes) */
    create_synthetic_bmp(odd_cover, 11, 40, 24, 0);

    EncodeInfo enc;
    char *e_odd[] = {"lsb_steg", "-e", (char *)odd_cover, (char *)secret, (char *)odd_stego};
    assert(read_and_validate_encode_args(5, e_odd, &enc) == e_success);
    assert(do_encoding(&enc) == e_success);

    DecodeInfo dec;
    char *d_odd[] = {"lsb_steg", "-d", (char *)odd_stego, (char *)out};
    assert(read_and_validate_decode_args(4, d_odd, &dec) == e_success);
    assert(do_decoding(&dec) == e_success);
    assert(files_equal(secret, out));
    (void)remove(out);

    /* 2. Extended BMP header (BITMAPV5HEADER: dib_size=124, pixel_offset=138) */
    create_synthetic_bmp_ex(ext_cover, 32, 32, 24, 0, 124U, 138U);

    char *e_ext[] = {"lsb_steg", "-e", (char *)ext_cover, (char *)secret, (char *)ext_stego};
    assert(read_and_validate_encode_args(5, e_ext, &enc) == e_success);
    assert(do_encoding(&enc) == e_success);

    /* Verify all 138 header bytes were preserved verbatim */
    FILE *fc = fopen(ext_cover, "rb");
    FILE *fs = fopen(ext_stego, "rb");
    assert(fc != NULL && fs != NULL);
    uint8_t hc[138], hs[138];
    assert(fread(hc, 1U, sizeof(hc), fc) == sizeof(hc));
    assert(fread(hs, 1U, sizeof(hs), fs) == sizeof(hs));
    assert(memcmp(hc, hs, sizeof(hc)) == 0);
    fclose(fc);
    fclose(fs);

    char *d_ext[] = {"lsb_steg", "-d", (char *)ext_stego, (char *)out};
    assert(read_and_validate_decode_args(4, d_ext, &dec) == e_success);
    assert(do_decoding(&dec) == e_success);
    assert(files_equal(secret, out));

    (void)remove(odd_cover);
    (void)remove(odd_stego);
    (void)remove(ext_cover);
    (void)remove(ext_stego);
    (void)remove(secret);
    (void)remove(out);
}

static void test_corrupted_stego_and_decode_path_safety(void)
{
    const char *stego = "build/corrupt_stego.bmp";
    const char *out = "build/corrupt_out.txt";
    DecodeInfo dec;

    /* Case 1: Malformed extn_size > MAX_FILE_SUFFIX (999) */
    const uint8_t bad_ext_len[] = {'*', 0x00, 0x00, 0x03, 0xE7};
    craft_raw_stego_bmp(stego, 32, 32, bad_ext_len, sizeof(bad_ext_len));
    char *d1[] = {"lsb_steg", "-d", (char *)stego, (char *)out};
    assert(read_and_validate_decode_args(4, d1, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);
    assert(!file_exists(out));

    /* Case 2: Unsafe path traversal extension ("../x") */
    const uint8_t bad_ext_str[] = {'*', 0x00, 0x00, 0x00, 0x04, '.', '.', '/', 'x'};
    craft_raw_stego_bmp(stego, 32, 32, bad_ext_str, sizeof(bad_ext_str));
    assert(read_and_validate_decode_args(4, d1, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);
    assert(!file_exists(out));

    /* Case 3: Decoded secret_file_size == 0 */
    const uint8_t zero_size[] = {
        '*', 0x00, 0x00, 0x00, 0x04, '.', 't', 'x', 't', 0x00, 0x00, 0x00, 0x00
    };
    craft_raw_stego_bmp(stego, 32, 32, zero_size, sizeof(zero_size));
    assert(read_and_validate_decode_args(4, d1, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);
    assert(!file_exists(out));

    /* Case 4: Decoded secret_file_size exceeds image carrier capacity */
    const uint8_t huge_size[] = {
        '*', 0x00, 0x00, 0x00, 0x04, '.', 't', 'x', 't', 0x00, 0x0F, 0x00, 0x00
    };
    craft_raw_stego_bmp(stego, 32, 32, huge_size, sizeof(huge_size));
    assert(read_and_validate_decode_args(4, d1, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);
    assert(!file_exists(out));

    /* Case 5: Valid stego, invalid decode output targets ("build/", ".", "..") */
    const uint8_t valid_raw[] = {
        '*', 0x00, 0x00, 0x00, 0x04, '.', 't', 'x', 't', 0x00, 0x00, 0x00, 0x02, 'O', 'K'
    };
    craft_raw_stego_bmp(stego, 32, 32, valid_raw, sizeof(valid_raw));

    char *d_dir[] = {"lsb_steg", "-d", (char *)stego, "build/"};
    assert(read_and_validate_decode_args(4, d_dir, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);

    char *d_dot[] = {"lsb_steg", "-d", (char *)stego, "."};
    assert(read_and_validate_decode_args(4, d_dot, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);

    char *d_dotdot[] = {"lsb_steg", "-d", (char *)stego, ".."};
    assert(read_and_validate_decode_args(4, d_dotdot, &dec) == e_success);
    assert(do_decoding(&dec) == e_failure);

    (void)remove(stego);
}

static void test_passcode_boundaries_and_flexible_cli(void)
{
    const char *cover = "build/pb_cover.bmp";
    const char *secret = "build/pb_secret.txt";
    const char *stego = "build/pb_stego.bmp";
    const char *out = "build/pb_out.txt";

    create_synthetic_bmp(cover, 64, 64, 24, 0);
    const char *msg = "Max-length passcode and reordered CLI option check.";
    write_file_bytes(secret, (const uint8_t *)msg, strlen(msg));

    /* Exact maximum 64-character passcode with special symbols (no '*') */
    char max_pass[MAX_PASSCODE_LEN + 1];
    for (size_t i = 0; i < MAX_PASSCODE_LEN; i++)
    {
        max_pass[i] = (char)('!' + (i % 8U)); /* '!'..'(' - none is '*' (0x2A) */
    }
    max_pass[MAX_PASSCODE_LEN] = '\0';
    assert(validate_passcode(max_pass) == e_success);

    /* Pass -p BEFORE optional output path in both encode and decode */
    EncodeInfo enc;
    char *eargv[] = {"lsb_steg", "-e", (char *)cover, (char *)secret, "-p", max_pass, (char *)stego};
    assert(read_and_validate_encode_args(7, eargv, &enc) == e_success);
    assert(do_encoding(&enc) == e_success);

    DecodeInfo dec;
    char *dargv[] = {"lsb_steg", "-d", (char *)stego, "-p", max_pass, (char *)out};
    assert(read_and_validate_decode_args(6, dargv, &dec) == e_success);
    assert(do_decoding(&dec) == e_success);
    assert(files_equal(secret, out));

    (void)remove(cover);
    (void)remove(secret);
    (void)remove(stego);
    (void)remove(out);
}

static void test_capacity_underflow_and_tiny_bmp(void)
{
    const char *tiny = "build/tiny_2x2.bmp";
    create_synthetic_bmp(tiny, 2, 2, 24, 0); /* row_stride=8, pixel_bytes=16 -> 2 storable bytes */

    FILE *fp = fopen(tiny, "rb");
    assert(fp != NULL);
    BmpInfo info;
    assert(bmp_parse_header(fp, &info) == e_success);
    fclose(fp);

    /* Overhead (9 bytes minimum) exceeds 2 storable bytes -> must return 0 safely */
    assert(bmp_max_payload_bytes(&info, 0U, 4U) == 0ULL);
    assert(bmp_max_payload_bytes(&info, 64U, 16U) == 0ULL);
    assert(bmp_max_payload_bytes(NULL, 0U, 0U) == 0ULL);

    (void)remove(tiny);
}

int main(void)
{
    printf("=== Running LSB Steganography Unit & Integration Tests ===\n");

    RUN_TEST(test_lsb_byte_roundtrip_all_values);
    RUN_TEST(test_lsb_uint32_roundtrip);
    RUN_TEST(test_path_and_extension_helpers);
    RUN_TEST(test_bmp_parser_valid_and_invalid);
    RUN_TEST(test_cli_arg_validation);
    RUN_TEST(test_encode_decode_roundtrip_and_passcodes);
    RUN_TEST(test_binary_multichunk_and_no_extension);
    RUN_TEST(test_exact_capacity_boundary_and_empty_secret);
    RUN_TEST(test_same_file_and_directory_guards);
    RUN_TEST(test_odd_width_and_extended_bmp_header);
    RUN_TEST(test_corrupted_stego_and_decode_path_safety);
    RUN_TEST(test_passcode_boundaries_and_flexible_cli);
    RUN_TEST(test_capacity_underflow_and_tiny_bmp);

    printf("=== All %d unit/integration tests PASSED ===\n", tests_run);
    return EXIT_SUCCESS;
}

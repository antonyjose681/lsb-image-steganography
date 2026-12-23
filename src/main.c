/**
 * @file main.c
 * @brief CLI entry point for LSB Image Steganography (lsb_steg).
 */

#include <stdio.h>
#include <stdlib.h>

#include "bmp.h"
#include "common.h"
#include "decode.h"
#include "encode.h"
#include "types.h"

static void print_usage(const char *prog)
{
    printf("LSB Image Steganography v%s (24/32-bit Uncompressed BMP)\n\n", LSB_STEG_VERSION);
    printf("Usage:\n");
    printf("  Encode : %s -e <cover.bmp> <secret_file> [stego.bmp] [-p <passcode>]\n", prog);
    printf("  Decode : %s -d <stego.bmp> [output_file] [-p <passcode>]\n", prog);
    printf("  Inspect: %s -i <image.bmp>\n", prog);
    printf("  Version: %s -v | --version\n", prog);
    printf("  Help   : %s -h | --help\n\n", prog);
    printf("Examples:\n");
    printf("  %s -e sample_data/beautiful.bmp sample_data/secret.txt stego.bmp\n", prog);
    printf("  %s -e sample_data/beautiful.bmp sample_data/secret.txt stego.bmp -p mysecret\n", prog);
    printf("  %s -d stego.bmp recovered.txt -p mysecret\n", prog);
    printf("  %s -i sample_data/beautiful.bmp\n", prog);
}

int main(int argc, char *argv[])
{
    const char *prog = (argc > 0 && argv[0] != NULL) ? argv[0] : "lsb_steg";
    OperationType op = check_operation_type(argc, argv);

    switch (op)
    {
        case e_encode:
        {
            EncodeInfo encInfo;
            if (read_and_validate_encode_args(argc, argv, &encInfo) == e_failure)
            {
                print_usage(prog);
                return EXIT_FAILURE;
            }
            if (do_encoding(&encInfo) == e_failure)
            {
                return EXIT_FAILURE;
            }
            return EXIT_SUCCESS;
        }

        case e_decode:
        {
            DecodeInfo decInfo;
            if (read_and_validate_decode_args(argc, argv, &decInfo) == e_failure)
            {
                print_usage(prog);
                return EXIT_FAILURE;
            }
            if (do_decoding(&decInfo) == e_failure)
            {
                return EXIT_FAILURE;
            }
            return EXIT_SUCCESS;
        }

        case e_info:
        {
            if (argc != 3)
            {
                fprintf(stderr, "ERROR: Inspect mode requires exactly one .bmp file path\n");
                print_usage(prog);
                return EXIT_FAILURE;
            }
            return (bmp_print_info(argv[2]) == e_success) ? EXIT_SUCCESS : EXIT_FAILURE;
        }

        case e_help:
            print_usage(prog);
            return EXIT_SUCCESS;

        case e_version:
            printf("lsb_steg %s\n", LSB_STEG_VERSION);
            return EXIT_SUCCESS;

        case e_unsupported:
        default:
            if (argc > 1)
            {
                fprintf(stderr, "ERROR: Invalid option '%s'\n", argv[1]);
            }
            print_usage(prog);
            return EXIT_FAILURE;
    }
}

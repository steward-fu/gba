// SPDX-License-Identifier: GPL-2.0-or-later

#include <time.h>
#include <zlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <pthread.h>

#include "cpu.h"
#include "memory.h"
#include "video.h"
#include "input.h"
#include "sound.h"
#include "main.h"
#include "menu.h"
#include "zip.h"
#include "cheat.h"


#define ZIP_BUFFER_SIZE (128 * 1024)

struct SZIPFileDataDescriptor {
    int32_t CRC32;
    int32_t CompressedSize;
    int32_t UncompressedSize;
} __attribute__((packed));

struct SZIPFileHeader {
    char Sig[4];
    int16_t VersionToExtract;
    int16_t GeneralBitFlag;
    int16_t CompressionMethod;
    int16_t LastModFileTime;
    int16_t LastModFileDate;
    struct SZIPFileDataDescriptor DataDescriptor;
    int16_t FilenameLength;
    int16_t ExtraFieldLength;
} __attribute__((packed));

extern uint8_t *gamepak_rom;
extern uint32_t gamepak_ram_buffer_size;

uint32_t load_file_zip(char *filename)
{
    struct SZIPFileHeader data;
    char tmp[1024];
    int32_t retval = -1;
    uint8_t *buffer = NULL;
    uint8_t *cbuffer;
    char *ext;
    int ret;

    file_open(fd, filename, read);

    if (!file_check_valid(fd)) {
        return -1;
    }

    while (1) {
        ret = file_read(fd, &data, sizeof(data));
        if (ret != sizeof(data)) {
            break;
        }

        // It checks for the following: 0x50 0x4B 0x03 0x04 (PK..)
        if (data.Sig[0] != 0x50 || data.Sig[1] != 0x4B || data.Sig[2] != 0x03 || data.Sig[3] != 0x04) {
            break;
        }

        ret = file_read(fd, tmp, data.FilenameLength);
        if (ret != data.FilenameLength) {
            break;
        }

        tmp[data.FilenameLength] = 0;

        if (data.ExtraFieldLength) {
            file_seek(fd, data.ExtraFieldLength, SEEK_CUR);
        }

        if (data.GeneralBitFlag & 0x0008) {
            file_read(fd, &data.DataDescriptor, sizeof(struct SZIPFileDataDescriptor));
        }

        ext = strrchr(tmp, '.') + 1;

        // file is too big
        if (data.DataDescriptor.UncompressedSize > gamepak_ram_buffer_size) {
            goto skip;
        }

        if (!strcasecmp(ext, "bin") || !strcasecmp(ext, "gba")) {
            buffer = gamepak_rom;

            // ok, found
            switch (data.CompressionMethod) {
            case 0:
                retval = data.DataDescriptor.UncompressedSize;
                file_read(fd, buffer, retval);
                goto outcode;

            case 8: {
                z_stream stream;
                int32_t err;

                cbuffer = malloc(ZIP_BUFFER_SIZE);

                stream.next_in = (Bytef *)cbuffer;
                stream.avail_in = (uint32_t)ZIP_BUFFER_SIZE;

                stream.next_out = (Bytef *)buffer;

                // EDIT: Now uses proper conversion of data types for retval.
                retval = (uint32_t)data.DataDescriptor.UncompressedSize;
                stream.avail_out = data.DataDescriptor.UncompressedSize;

                stream.zalloc = (alloc_func)0;
                stream.zfree = (free_func)0;

                err = inflateInit2(&stream, -MAX_WBITS);

                file_read(fd, cbuffer, ZIP_BUFFER_SIZE);

                if (err == Z_OK) {
                    while (err != Z_STREAM_END) {
                        err = inflate(&stream, Z_SYNC_FLUSH);
                        if (err == Z_BUF_ERROR) {
                            stream.avail_in = ZIP_BUFFER_SIZE;
                            stream.next_in = (Bytef *)cbuffer;
                            file_read(fd, cbuffer, ZIP_BUFFER_SIZE);
                        }
                    }
                    err = Z_OK;
                    inflateEnd(&stream);
                }
                free(cbuffer);
                goto outcode;
            }
            }
        }

    skip:
        file_seek(fd, data.DataDescriptor.CompressedSize, SEEK_CUR);
    }

outcode:
    file_close(fd);

    return retval;
}

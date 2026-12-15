#include "serialport.h"
#include "shmem.h"

#include <stdint.h>
#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"

#include <stdio.h>
#include <stdlib.h>

#define WAV_FPATH "assets/i16_droneyt-38s.wav"

/// IPC SHARED MEMORY
#define SHM_NAME       "/patronus_mem"
#define SEM_FULL_NAME  "/patronus_full"
#define SEM_EMPTY_NAME "/patronus_empty"

#define SHMAP_SIZE sizeof(Full_Packet)

#define BAUD 4194304
#define FRAME_COUNT 1200 // 31.25ms * frames -> x seconds

Full_Packet Packet;
AudioFrame  FramesWrite[FRAME_COUNT];

// TODO: BAAAAD! Fix!
size_t write_frames_to_disk(char* port_path, char* wav_path, char* magic, int baud, int frames, void* packet, size_t size, size_t sample_count);

int main(void)
{
    // write_frames_to_disk("/dev/ttyACM0", WAV_FPATH, "0xDEADBEA7", BAUD, FRAME_COUNT, &Packet, sizeof(Packet), AUDIO_SAMPLES);

    // PtySymlink pty = pty_link_open(PTY_PATH);

    // ------------------ Read Start --------------------- //
    drwav wav_read;
    if (!drwav_init_file(&wav_read, WAV_FPATH, NULL))
    {
        fprintf(stderr, "[ERROR]: opening file <%s>", WAV_FPATH);
        return 1;
    }
    size_t n_bytes = wav_read.totalPCMFrameCount * wav_read.channels * sizeof(drwav_int16);
    drwav_int16* pcm_frames = malloc(n_bytes);
    size_t n_samples_decoded = drwav_read_pcm_frames_s16(&wav_read, wav_read.totalPCMFrameCount, pcm_frames);
    if (!n_samples_decoded)
    {
        fprintf(stderr, "[ERROR]: reading wav at <%s>\n", WAV_FPATH);
    }

    FFT_Spectrum spec = {};
    AudioFrameView view = {
        .frame = (AudioFrame*)pcm_frames,
        .seq   = 0,
    };
    // ------------------ Read End --------------------- //

    // ------------------ DSP Sim & Send --------------------- //
    dsp_init_spectrum();

    Shmem shm = {};
    if (!shmem_init(&shm, SHMEM_PRODUCER, SHM_NAME, SEM_FULL_NAME, SEM_EMPTY_NAME, sizeof(Packet)))
    {
        return 1;
    }

    for (size_t i = 0; i < FRAME_COUNT; ++i)
    {
        dsp_compute_spectrum(view.frame, &spec);

        Packet.magic = 0x50415452;
        Packet.seq   = (uint32_t)view.seq;
        memcpy(&Packet.frame, view.frame, sizeof(Packet.frame));

        shmem_wait_write(&shm, &Packet, sizeof(Packet));

        ++view.seq;
        ++view.frame;

        // Just assume everything in for loop is ~free. The tx speed is
        // controlled by sleeping ~31.25ms after each frame is delivered
        uint32_t microseconds = 0.03000 * 1000000;
        usleep(microseconds);
    }

    shmem_free(&shm);
    printf("Finished!\n");

    return 0;
}

// TODO: CONSIDER NOT COUPLING SERIALPORT WITH THIS SHIT MAYBE? - yea think so, this is too messy
size_t write_frames_to_disk(char* port_path, char* wav_path, char* magic, int baud, int frames, void* packet, size_t size, size_t sample_count)
{
    sample_t* tmp_buf = (sample_t*)malloc(frames * size);

    SerialPort port = serial_open(port_path, baud);
    if (port.state != OPEN)
    {
        return 0;
    }

    for (size_t i = 0; i < frames; ++i)
    {
        if (!serial_read_from_magic(&port, magic, packet, size));
        {
            fprintf(stderr, "[ERROR]: reading from port <%s>\n", port_path);
            return 0;
        }
        // will this work?
        memcpy(&tmp_buf[i], packet, size);
        if (i % 10 == 0)
        {
            printf("sampled: %ld/%d\n", i, frames);
        }
    }
    serial_close(&port);

    // NOTE: Write samples to disk
    drwav wav_write = {};
    drwav_data_format format = {
        .container     = drwav_container_riff,
        .format        = DR_WAVE_FORMAT_PCM, // i16 or i32
        .channels      = MIC_COUNT,
        .sampleRate    = 16000,
        .bitsPerSample = 16, // i16
    };

    if (!drwav_init_file_write(&wav_write, wav_path, &format, NULL))
    {
        fprintf(stderr, "[ERROR]: opening file to write wav <%s>\n", wav_path);
        return 0;
    }
    drwav_uint64 samples_written = drwav_write_pcm_frames(&wav_write, (drwav_uint64)(sample_count * frames), FramesWrite);
    if (!samples_written)
    {
        fprintf(stderr, "[ERROR]: writing wav to <%s>\n", wav_path);
        return 0;
    }

    free(tmp_buf);
    drwav_uninit(&wav_write);

    return samples_written;
}

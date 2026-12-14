#include "serialport.h"
#include <stdint.h>
#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"

#include <stdio.h>
#include <stdlib.h>

#define WAV_FPATH "assets/i16_droneyt-38s.wav"
#define PORT_PATH "/dev/ttyACM0"
#define PTY_PATH  "/tmp/ttySIM0"

#define BAUD 4194304
#define FRAME_COUNT 1200 // 31.25ms * frames -> x seconds

Full_Packet  Packet;
AudioFrame FramesWrite[FRAME_COUNT];

void write_frames_to_disk(void);

int main(void)
{
    // write_frames_to_disk();

    PtySymlink pty = pty_link_open(PTY_PATH);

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

    for (size_t i = 0; i < FRAME_COUNT; ++i)
    {
        dsp_compute_spectrum(view.frame, &spec);
        pty_link_write(&pty, spec.bins[0], sizeof(spec.bins[0]));

        ++view.seq;
        ++view.frame;

        // Just assume everything in for loop is ~free. The tx speed is
        // controlled by sleeping ~31.25ms after each frame is delivered
        uint32_t microseconds = 0.03000 * 1000000;
        usleep(microseconds);
    }

    pty_link_close(&pty);
    printf("Finished!\n");

    return 0;
}

void write_frames_to_disk(void)
{
    SerialPort port = serial_open(PORT_PATH, BAUD);

    for (size_t i = 0; i < FRAME_COUNT; ++i)
    {
        if (!read_latest_packet(&port, &Packet))
        {
            fprintf(stderr, "[ERROR]: reading from port <%s>\n", PORT_PATH);
        }
        // will this work?
        memcpy(&FramesWrite[i], Packet.frame.pcm, sizeof(Packet.frame.pcm));
        if (i % 10 == 0)
        {
            printf("sampled: %ld/%d\n", i, FRAME_COUNT);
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

    if (!drwav_init_file_write(&wav_write, WAV_FPATH, &format, NULL))
    {
        fprintf(stderr, "[ERROR]: opening file to write wav <%s>\n", WAV_FPATH);
    }
    drwav_uint64 samples_written = drwav_write_pcm_frames(&wav_write, (drwav_uint64)(AUDIO_SAMPLES * FRAME_COUNT), FramesWrite);
    if (!samples_written)
    {
        fprintf(stderr, "[ERROR]: writing wav to <%s>\n", WAV_FPATH);
    }
    printf("written %lld frames\n", samples_written / AUDIO_SAMPLES);
    drwav_uninit(&wav_write);
}

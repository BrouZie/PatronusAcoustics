#include "serialport.h"
#include "shmem.h"

#include <stdint.h>
#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>

#define PORT_PATH "/dev/ttyACM0"
#define BAUD 4194304

#define WAV_FPATH "assets/i16_droneyt-38s.wav"

/// IPC SHARED MEMORY
#define SHM_NAME       "/patronus_mem"
#define SEM_FULL_NAME  "/patronus_full"
#define SEM_EMPTY_NAME "/patronus_empty"

#define SHMAP_SIZE sizeof(Full_Packet)

#define PACK_COUNT 100 // 31.25ms * frames -> x seconds

Full_Packet Packet;
bool32 Quit = false;

size_t wav_write_i16(const char* path, int16_t* buf, size_t size, int channels);
size_t wav_write_i32(const char* path, int32_t* buf, size_t size, int channels);
size_t wav_stream_packet_to_disk(const char* path, SerialPort* port, Full_Packet* packet, float seconds);

void signal_handler(int signum)
{
    (void)signum;
    Quit = true;
}

int main(void)
{
    SerialPort port = serial_open(PORT_PATH, BAUD);
    while (port.state != OPEN)
    {
        port = serial_open(PORT_PATH, BAUD);
        sleep(2);
    }

    // TODO(sok):
    // - [ ] What should "size" be and where/how should it be defined
    // - [ ] Callback function and/or astract "Packet" away?
    // - [ ] Error handling (interrupts etc.)
    // - [ ] Verify correctness
    wav_stream_packet_to_disk("STREAM-TEST.wav", &port, &Packet, 10.0f);
    serial_close(&port);

    // struct sigaction sa = {};
    // sa.sa_handler = signal_handler;
    // sigemptyset(&sa.sa_mask);
    //
    // if (sigaction(SIGINT, &sa, NULL) == -1)
    // {
    //     perror("sigaction");
    //     return 1;
    // }
    //
    // // // ------------------ Stream to Disk ---------------------- //
    // const char* path = "stream-test.wav";
    //
    // drwav wav_write = {};
    // drwav_data_format format = {
    //     .container     = drwav_container_riff,
    //     .format        = DR_WAVE_FORMAT_PCM, // i16 or i32
    //     .channels      = MIC_COUNT,
    //     .sampleRate    = SAMPLE_RATE_HZ,
    //     .bitsPerSample = sizeof(sample_t) * 8, // 16 or 32 bits
    // };
    // if (!drwav_init_file_write(&wav_write, path, &format, NULL))
    // {
    //     fprintf(stderr, "[ERROR]: opening file to write wav <%s>\n", path);
    //     return 0;
    // }
    // drwav_uint64 framesToWrite = (sizeof(Packet.frame.pcm) / sizeof(sample_t)) / MIC_COUNT; // amount of samples each microphone (in int16_t)
    //
    // while (!Quit)
    // {
    //     if (!serial_read_from_magic(&port, MAGIC, &Packet, sizeof(Packet)))
    //     {
    //         continue;
    //     }
    //     drwav_uint64 samples_written = drwav_write_pcm_frames(&wav_write, framesToWrite, Packet.frame.pcm);
    //     printf("samples_written: %lld\n", samples_written);
    //     if (!samples_written)
    //     {
    //         fprintf(stderr, "[ERROR]: writing wav to <%s>\n", path);
    //         return 1;
    //     }
    // }
    // drwav_uninit(&wav_write);

    // // ------------------ Disk-Read Start --------------------- //
    // drwav wav_read;
    // if (!drwav_init_file(&wav_read, WAV_FPATH, NULL))
    // {
    //     fprintf(stderr, "[ERROR]: opening file <%s>", WAV_FPATH);
    //     return 1;
    // }
    // size_t n_bytes = wav_read.totalPCMFrameCount * wav_read.channels * sizeof(drwav_int16);
    // drwav_int16* pcm_frames = malloc(n_bytes);
    // size_t n_samples_decoded = drwav_read_pcm_frames_s16(&wav_read, wav_read.totalPCMFrameCount, pcm_frames);
    // if (!n_samples_decoded)
    // {
    //     fprintf(stderr, "[ERROR]: reading wav at <%s>\n", WAV_FPATH);
    // }
    //
    // FFT_Spectrum spec = {};
    // AudioFrameView view = {
    //     .frame = (AudioFrame*)pcm_frames,
    //     .seq   = 0,
    // };
    // // ------------------ Read End --------------------- //

    // // ------------------ DSP Sim & Send --------------------- //
    // dsp_init_spectrum();
    //
    // Shmem shm = {};
    // if (!shmem_init(&shm, SHMEM_PRODUCER, SHM_NAME, SEM_FULL_NAME, SEM_EMPTY_NAME, sizeof(Packet)))
    // {
    //     return 1;
    // }
    //
    // for (size_t i = 0; i < FRAME_COUNT; ++i)
    // {
    //     dsp_compute_spectrum(view.frame, &spec);
    //     Packet.magic = 0x50415452;
    //     Packet.seq   = (uint32_t)view.seq;
    //     memcpy(&Packet.frame, view.frame, sizeof(Packet.frame));
    //     shmem_wait_write(&shm, &Packet, sizeof(Packet));
    //     ++view.seq;
    //     ++view.frame;
    //     uint32_t microseconds = 0.03000 * 1000000;
    //     usleep(microseconds);
    // }
    //
    // shmem_free(&shm);
    // printf("Finished!\n");

    // // -------------------- STREAM ALONG ------------------- //
    // Shmem shm = {};
    // if (!shmem_init(&shm, SHMEM_PRODUCER, SHM_NAME, SEM_FULL_NAME, SEM_EMPTY_NAME, sizeof(Full_Packet)))
    // {
    //     return 1;
    // }
    // // dsp_init_spectrum();
    // while (!Quit)
    // {
    //     if (!serial_read_from_magic(&port, MAGIC, &Packet, sizeof(Full_Packet)))
    //     {
    //         continue;
    //     }
    //     shmem_wait_write(&shm, &Packet, sizeof(Full_Packet));
    // }
    //
    // shmem_free(&shm);
    // printf("Finished!\n");

    return 0;
}

size_t wav_stream_packet_to_disk(const char* path, SerialPort* port, Full_Packet* packet, float seconds)
{
    // ~18 hours with base settings and one mic
    size_t size = sizeof(packet->frame.pcm);
    uint32_t max_wav_size = 1u << 31; // 2GiB
    uint64_t samples_in_frame = (size / sizeof(sample_t)) / MIC_COUNT; // AUDIO_SAMPLES
    uint64_t num_packets = (seconds * SAMPLE_RATE_HZ) / samples_in_frame;
    size_t total_size = size * num_packets * MIC_COUNT;
    if (total_size > max_wav_size)
    {
        fprintf(stderr, "[ERROR]: %.2fs cost %zu MB. Max capacity is %u MB!\n", seconds, total_size/1000000, max_wav_size/1000000);
        return 0;
    }

    drwav wav_write = {};
    drwav_data_format format = {
        .container     = drwav_container_riff,
        .format        = DR_WAVE_FORMAT_PCM, // i16 or i32
        .channels      = MIC_COUNT,
        .sampleRate    = SAMPLE_RATE_HZ,
        .bitsPerSample = sizeof(sample_t) * 8, // 16 or 32 bits
    };
    if (!drwav_init_file_write(&wav_write, path, &format, NULL))
    {
        fprintf(stderr, "[ERROR]: opening file to write wav <%s>\n", path);
        return 0;
    }
    while (num_packets > 0)
    {
        if (!serial_read_from_magic(port, MAGIC, packet, size))
        {
            continue;
        }
        drwav_uint64 pcm_frames_written = drwav_write_pcm_frames(&wav_write, samples_in_frame, packet->frame.pcm);
        printf("pcm_frames_written: %lu\n", pcm_frames_written);
        if (!pcm_frames_written)
        {
            fprintf(stderr, "[ERROR]: writing wav to <%s>\t %u packets left!\n", path, num_packets);
            return num_packets;
        }
        --num_packets;
    }
    drwav_uninit(&wav_write);
}

// TODO(sok): Changes we need for this function:
// - [ ] Just delete the whole shit maybe?
// - [ ] Support streaming of frames
// - [ ] Move file init and deinit someplace else (shouldn't happen per call)
// - [ ] Funcptr to provide audio frames? Some sort of callback (which in our case would be `serial_read_from_magic` or something)
size_t wav_write_i16(const char* path, int16_t* buf, size_t size, int channels)
{
    drwav wav_write = {};
    drwav_data_format format = {
        .container     = drwav_container_riff,
        .format        = DR_WAVE_FORMAT_PCM, // i16 or i32
        .channels      = channels,
        .sampleRate    = 16000,
        .bitsPerSample = 16, // i16
    };

    if (!drwav_init_file_write(&wav_write, path, &format, NULL))
    {
        fprintf(stderr, "[ERROR]: opening file to write wav <%s>\n", path);
        return 0;
    }

    if (channels == 0) return 0;
    drwav_uint64 framesToWrite = (size / sizeof(int16_t)) / channels; // amount of samples each microphone (in int16_t)
    drwav_uint64 samples_written = drwav_write_pcm_frames(&wav_write, framesToWrite, buf);
    if (!samples_written)
    {
        fprintf(stderr, "[ERROR]: writing wav to <%s>\n", path);
        return 0;
    }
    drwav_uninit(&wav_write);

    return samples_written;
}

size_t wav_write_i32(const char* path, int32_t* buf, size_t size, int channels)
{
    drwav wav_write = {};
    drwav_data_format format = {
        .container     = drwav_container_riff,
        .format        = DR_WAVE_FORMAT_PCM, // i16 or i32
        .channels      = channels,
        .sampleRate    = 16000,
        .bitsPerSample = 32, // i32
    };

    if (!drwav_init_file_write(&wav_write, path, &format, NULL))
    {
        fprintf(stderr, "[ERROR]: opening file to write wav <%s>\n", path);
        return 0;
    }

    if (channels == 0) return 0;
    drwav_uint64 framesToWrite = (size / sizeof(int32_t)) / channels; // amount of samples each microphone (in int16_t)
    drwav_uint64 samples_written = drwav_write_pcm_frames(&wav_write, framesToWrite, buf);
    if (!samples_written)
    {
        fprintf(stderr, "[ERROR]: writing wav to <%s>\n", path);
        return 0;
    }
    drwav_uninit(&wav_write);

    return samples_written;
}

#ifndef SHMEM_H
#define SHMEM_H

#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <semaphore.h>

typedef enum
{
    SHMEM_CONSUMER = 0,
    SHMEM_PRODUCER = 1,
} ShmMode;

typedef struct
{
    ShmMode mode;

    int    fd;
    void*  map;
    size_t size;

    sem_t* empty;
    sem_t* full;

    const char* name;
    const char* sem_full_name;
    const char* sem_empty_name;
} Shmem;

int  shmem_init(Shmem* shm, ShmMode mode, const char* shm_name, const char* sem_full_name, const char* sem_empty_name, size_t size);
void shmem_wait_write(Shmem* shm, const void* buf, size_t size);
void shmem_wait_read(const Shmem* shm, void* buf, size_t size);
void shmem_free(Shmem* shm);

#endif

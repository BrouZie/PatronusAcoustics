#include "shmem.h"

#include <string.h>
#include <stdio.h>

int shmem_init(Shmem* shm, ShmMode mode, const char* shm_name, const char* sem_full_name, const char* sem_empty_name, size_t size)
{
    shm->mode           = mode;
    shm->size           = size;
    shm->name           = shm_name;
    shm->sem_full_name  = sem_full_name;
    shm->sem_empty_name = sem_empty_name;

    int fd_flags;
    int prot_flags;
    int sem_flags;
    int init_value;
    if (shm->mode == SHMEM_PRODUCER)
    {
        shm_unlink(shm->name);
        sem_unlink(shm->sem_full_name);
        sem_unlink(shm->sem_empty_name);

        fd_flags = O_CREAT | O_RDWR;
        prot_flags = PROT_READ | PROT_WRITE;
        sem_flags = O_CREAT;
        init_value = 1;
    }
    else if (shm->mode == SHMEM_CONSUMER)
    {
        fd_flags = O_RDONLY;
        prot_flags = PROT_READ;
        sem_flags = 0;
        init_value = 0;
    }

    shm->empty = sem_open(shm->sem_empty_name, sem_flags, 0644, init_value);
    shm->full = sem_open(shm->sem_full_name, sem_flags, 0644, 0);
    if (shm->empty == SEM_FAILED || shm->full == SEM_FAILED)
    {
        perror("sem_open");
        close(shm->fd);
        shm_unlink(shm->name);
        return 0;
    }

    shm->fd = shm_open(shm->name, fd_flags, 0666);
    if (shm->fd == -1)
    {
        perror("shm_open");
        return 0;
    }

    if (shm->mode == SHMEM_PRODUCER)
    {
        if (ftruncate(shm->fd, (__off_t)shm->size) == -1)
        {
            perror("ftruncate");
            close(shm->fd);
            return 0;
        }
    }

    shm->map = mmap(0,
                    shm->size,
                    prot_flags,
                    MAP_SHARED,
                    shm->fd,
                    0);
    if (shm->map == MAP_FAILED)
    {
        perror("mmap");
        close(shm->fd);
        return 0;
    }

    return 1;
}

void shmem_wait_write(Shmem* shm, const void* buf, size_t size)
{
    sem_wait(shm->empty);
    memcpy(shm->map, buf, size);
    sem_post(shm->full);
}

void shmem_wait_read(const Shmem* shm, void* buf, size_t size)
{
    sem_wait(shm->full);
    memcpy(buf, shm->map, size);
    sem_post(shm->empty);
}

void shmem_free(Shmem* shm)
{
    if (shm->mode == SHMEM_PRODUCER)
    {
        sem_unlink(shm->sem_full_name);
        sem_unlink(shm->sem_empty_name);
        shm_unlink(shm->name);
    }

    sem_close(shm->empty);
    sem_close(shm->full);
    close(shm->fd);
    munmap(shm->map, shm->size);
}

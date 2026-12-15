# Helper functions allowing for IPC between C and python processes.
# The C writer creates and owns everything; this side only opens, reads and closes.

import mmap
import posix_ipc as ipc


def shmem_init(shm_name: str, sem_full_name: str, sem_empty_name: str, size: int):
    """Open the writer's objects. Raises ipc.ExistentialError if the writer isn't up yet."""
    shm       = ipc.SharedMemory(shm_name, read_only=True)  # no O_CREAT: open existing
    sem_full  = ipc.Semaphore(sem_full_name)  # no O_CREAT: writer set the values
    sem_empty = ipc.Semaphore(sem_empty_name)
    map = mmap.mmap(shm.fd, size, mmap.MAP_SHARED, mmap.PROT_READ)

    shm.close_fd()  # the mapping stays valid

    return map, sem_full, sem_empty


def shmem_read(map: mmap.mmap) -> bytes:
    """Raw copy of the whole mapping. No semaphores here, so call it only while holding 'full'."""
    return map[:]


def shmem_wait_read(map, sem_full, sem_empty) -> bytes:
    """Blocking: waits until the writer has posted a packet."""
    sem_full.acquire()
    try:
        return shmem_read(map)
    finally:
        sem_empty.release()  # always hand the slot back, even if the read failed


def shmem_try_read(map, sem_full, sem_empty) -> bytes | None:
    """Non-blocking (use this from a Qt timer): a packet, or None if nothing is ready."""
    try:
        sem_full.acquire(0)  # sem_trywait
    except ipc.BusyError:
        return None
    try:
        return shmem_read(map)
    finally:
        sem_empty.release()


def shmem_free(map, sem_full, sem_empty):
    map.close()
    sem_full.close()
    sem_empty.close()
    # No unlink: the C writer owns these objects.

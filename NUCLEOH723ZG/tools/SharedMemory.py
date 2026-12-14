# Helper functions allowing for IPC between C and python processes

# https://github.com/osvenskan/posix_ipc/blob/develop/USAGE.md#the-sharedmemory-class
import posix_ipc as ipc
import mmap

def shmem_init(shm_name: str, sem_read_name: str, size: int):
    """
    Initialize shared memory region for reading (not writing).
    We only care about reading - as all python tool-scripts are leaf processes.
    """
    shm      = ipc.SharedMemory(shm_name, ipc.O_CREAT, size=size)
    sem_read = ipc.Semaphore(sem_read_name, ipc.O_CREAT, initial_value=0)
    m        = mmap.mmap(shm.fd, size, mmap.MAP_SHARED, mmap.PROT_READ)

    shm.close_fd()

    return m, sem_read


def shmem_read(map: mmap.mmap):
    try:
        buf = map.read(map.size()).rstrip(b"\x00")
        map.seek(0)
        return buf.decode("utf-8")

    except Exception as e:
        print(f"[ERROR]: reading from shared memory: {e}")
        return None


def shmem_free(map: mmap.mmap):
    map.close()


SHMEM_SIZE = 4096  # TODO: Should be sizeof(Full_Packet)
SHMEM_NAME = "/shared_memory"
SHMEM_READ_NAME = "/semaphore_read"

map, sem = shmem_init(SHMEM_NAME, SHMEM_READ_NAME, SHMEM_SIZE)
shmem_free(map)

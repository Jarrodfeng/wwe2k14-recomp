"""capped (S111 2026-11-29): run ONE command inside a Windows Job Object whose committed-memory limit is CAP_GB, kill the whole
process tree at TIMEOUT_S, print the tree's peak memory.

    py -I tools\\harness\\capped.py CAP_GB TIMEOUT_S CWD -- PROGRAM ARGS...

The KERNEL enforces the limit on every process in the job: the command, and every child it starts (q.py can start one), so a
grandchild cannot escape the cap the way it could when only the started process was measured. An allocation past the limit fails
inside the process (a Python MemoryError, exit != 0); the job is reported `over memory cap` when its peak reached the limit.
Closing the job handle kills the tree (KILL_ON_JOB_CLOSE), so nothing outlives this script. Windows only.
Why: a q decomp of one 12 KB library function (82D007E0) grew to 13 GB and left the shared PC 6 GB free.
"""
import ctypes
import ctypes.wintypes as W
import subprocess
import sys
import time

K = ctypes.WinDLL('kernel32', use_last_error=True)
JobObjectExtendedLimitInformation = 9
LIMIT_JOB_MEMORY = 0x200
LIMIT_KILL_ON_JOB_CLOSE = 0x2000


class IO(ctypes.Structure):
    _fields_ = [(n, ctypes.c_ulonglong) for n in ('r', 'w', 'o', 'rb', 'wb', 'ob')]


class BASIC(ctypes.Structure):
    _fields_ = [('PerProcessUserTimeLimit', ctypes.c_longlong), ('PerJobUserTimeLimit', ctypes.c_longlong), ('LimitFlags', W.DWORD),
                ('MinimumWorkingSetSize', ctypes.c_size_t), ('MaximumWorkingSetSize', ctypes.c_size_t), ('ActiveProcessLimit', W.DWORD),
                ('Affinity', ctypes.c_size_t), ('PriorityClass', W.DWORD), ('SchedulingClass', W.DWORD)]


class EXT(ctypes.Structure):
    _fields_ = [('Basic', BASIC), ('Io', IO), ('ProcessMemoryLimit', ctypes.c_size_t), ('JobMemoryLimit', ctypes.c_size_t),
                ('PeakProcessMemoryUsed', ctypes.c_size_t), ('PeakJobMemoryUsed', ctypes.c_size_t)]


K.CreateJobObjectW.restype = W.HANDLE
K.OpenProcess.restype = W.HANDLE


def job_with_limit(cap):
    job = K.CreateJobObjectW(None, None)
    if not job:
        raise OSError(ctypes.get_last_error(), 'CreateJobObject')
    info = EXT()
    info.Basic.LimitFlags = LIMIT_JOB_MEMORY | LIMIT_KILL_ON_JOB_CLOSE
    info.JobMemoryLimit = int(cap)
    if not K.SetInformationJobObject(W.HANDLE(job), JobObjectExtendedLimitInformation, ctypes.byref(info), ctypes.sizeof(info)):
        raise OSError(ctypes.get_last_error(), 'SetInformationJobObject')
    return job


def peak(job):
    info = EXT()
    K.QueryInformationJobObject(W.HANDLE(job), JobObjectExtendedLimitInformation, ctypes.byref(info), ctypes.sizeof(info), None)
    return info.PeakJobMemoryUsed


def main(argv):
    if '--' not in argv or len(argv) < 5:
        print(__doc__)
        return 2
    cap, tmo, cwd = float(argv[0]) * 2 ** 30, float(argv[1]), argv[2]
    cmd = argv[argv.index('--') + 1:]
    job = job_with_limit(cap)
    t0 = time.time()
    pr = subprocess.Popen(cmd, cwd=cwd)
    if not K.AssignProcessToJobObject(W.HANDLE(job), W.HANDLE(int(pr._handle))):
        pr.kill()
        raise OSError(ctypes.get_last_error(), 'AssignProcessToJobObject')
    why = 'exited'
    try:
        pr.wait(timeout=tmo)
    except subprocess.TimeoutExpired:
        why = 'KILLED over time cap'
        K.TerminateJobObject(W.HANDLE(job), 1)
        pr.wait()
    pk = peak(job)
    if why == 'exited' and pk >= cap * 0.98:
        why = 'KILLED over memory cap'
    K.TerminateJobObject(W.HANDLE(job), 1)           # anything the command left running
    K.CloseHandle(W.HANDLE(job))
    print('capped: %s rc=%s after %.0f s, peak working set %.2f GB (the whole process tree, committed memory)' % (why, pr.returncode, time.time() - t0, pk / 2 ** 30))
    return 0 if why == 'exited' else 3


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))

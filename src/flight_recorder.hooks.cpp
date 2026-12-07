// flight_recorder.hooks.cpp: the strong definitions of flight_recorder.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of flight_recorder.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "flight_recorder.h"

//@ hook_units: mark replaces=1 wrap=0 lines=23
REX_HOOK(__imp__NtWaitForSingleObjectEx, wwe2k14::FlightNtWaitForSingleObjectEx)
REX_HOOK(__imp__KeWaitForSingleObject, wwe2k14::FlightKeWaitForSingleObject)
REX_HOOK(__imp__KeWaitForMultipleObjects, wwe2k14::FlightKeWaitForMultipleObjects)
REX_HOOK(__imp__NtWaitForMultipleObjectsEx, wwe2k14::FlightNtWaitForMultipleObjectsEx)
REX_HOOK(__imp__KeDelayExecutionThread, wwe2k14::FlightKeDelayExecutionThread)
REX_HOOK(__imp__KeSetEvent, wwe2k14::FlightKeSetEvent)
REX_HOOK(__imp__KeResetEvent, wwe2k14::FlightKeResetEvent)
REX_HOOK(__imp__NtCreateEvent, wwe2k14::FlightNtCreateEvent)
REX_HOOK(__imp__NtSetEvent, wwe2k14::FlightNtSetEvent)
REX_HOOK(__imp__NtClearEvent, wwe2k14::FlightNtClearEvent)
REX_HOOK(__imp__NtReleaseSemaphore, wwe2k14::FlightNtReleaseSemaphore)
REX_HOOK(__imp__ExCreateThread, wwe2k14::FlightExCreateThread)
REX_HOOK(__imp__NtResumeThread, wwe2k14::FlightNtResumeThread)
REX_HOOK(__imp__ExTerminateThread, wwe2k14::FlightExTerminateThread)
REX_HOOK(__imp__NtAllocateVirtualMemory, wwe2k14::FlightNtAllocateVirtualMemory)
REX_HOOK(__imp__NtFreeVirtualMemory, wwe2k14::FlightNtFreeVirtualMemory)
REX_HOOK(__imp__MmFreePhysicalMemory, wwe2k14::FlightMmFreePhysicalMemory)
REX_HOOK(__imp__NtClose, wwe2k14::FlightNtClose)
REX_HOOK(__imp__NtWriteFile, wwe2k14::FlightNtWriteFile)
REX_HOOK(__imp__NtQueryInformationFile, wwe2k14::CacheNtQueryInformationFile)
REX_HOOK(__imp__NtSetInformationFile, wwe2k14::CacheNtSetInformationFile)
REX_HOOK(__imp__NtFlushBuffersFile, wwe2k14::CacheNtFlushBuffersFile)
REX_HOOK(__imp__NtReleaseMutant, wwe2k14::CacheNtReleaseMutant)

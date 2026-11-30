#include "kernel.h"
#include <stdio.h>
#include <string.h>

/* Runtime libraries also reference the generated title's dispatch symbols. */
typedef void (*recomp_func_t)(void);
recomp_func_t recomp_lookup(uint32_t va) { (void)va; return NULL; }
recomp_func_t recomp_lookup_manual(uint32_t va) { (void)va; return NULL; }

int main(void)
{
    WCHAR cwd[MAX_PATH], full[MAX_PATH];
    char name[64];
    WCHAR wide_name[64];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    snprintf(name, sizeof name, "wrath_collision_%lu.tmp", GetCurrentProcessId());
    MultiByteToWideChar(CP_ACP, 0, name, -1, wide_name, 64);
    swprintf_s(full, MAX_PATH, L"%s\\%s", cwd, wide_name);
    HANDLE initial = CreateFileW(full, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    if (initial == INVALID_HANDLE_VALUE) return 2;
    CloseHandle(initial);
    HANDLE dir = CreateFileW(cwd, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    XBOX_ANSI_STRING path = { (USHORT)strlen(name), (USHORT)(strlen(name) + 1), name };
    XBOX_OBJECT_ATTRIBUTES oa = { dir, &path, 0 };
    XBOX_IO_STATUS_BLOCK ios = {0};
    HANDLE result = NULL;
    NTSTATUS st = xbox_NtCreateFile(&result, XBOX_GENERIC_WRITE, &oa, &ios, NULL,
                                    0, 0, XBOX_FILE_CREATE, 0);
    int collision_ok = st == STATUS_OBJECT_NAME_COLLISION && ios.Status == st && ios.Information == 0;
    CloseHandle(dir);
    /* Ordinary writable storage must still reject a second exclusive read. */
    initial = CreateFileW(full, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    dir = CreateFileW(cwd, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                     NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    oa.RootDirectory = dir;
    NTSTATUS exclusive = xbox_NtCreateFile(&result, XBOX_GENERIC_READ, &oa, &ios,
        NULL, 0, 0, XBOX_FILE_OPEN, 0);
    int exclusive_ok = initial != INVALID_HANDLE_VALUE && exclusive != STATUS_SUCCESS &&
                       xbox_LastFileError() == ERROR_SHARING_VIOLATION;
    if (exclusive == STATUS_SUCCESS) CloseHandle(result);
    CloseHandle(initial);
    CloseHandle(dir);
    DeleteFileW(full);
    int ok = collision_ok;
    printf("Existing-file create returns collision in status and I/O block: %s (0x%08lX)\n",
           ok ? "PASS" : "FAIL", (ULONG)st);
    printf("Writable-storage exclusive read retained: %s\n", exclusive_ok ? "PASS" : "FAIL");
    xbox_path_init("../OriginalGame/Wrath Unleashed Xbox", "diagnostics/controls-test");
    char disc[] = "\\Device\\CdRom0\\Sound\\dsstdfx.bin";
    path.Buffer = disc; path.Length = (USHORT)strlen(disc); path.MaximumLength = path.Length + 1;
    oa.RootDirectory = NULL;
    HANDLE first = NULL, second = NULL;
    NTSTATUS a = xbox_NtCreateFile(&first, XBOX_GENERIC_READ, &oa, &ios, NULL, 0, 0, XBOX_FILE_OPEN, 0);
    NTSTATUS b = xbox_NtCreateFile(&second, XBOX_GENERIC_READ, &oa, &ios, NULL, 0, 0, XBOX_FILE_OPEN, 0);
    int shared_ok = a == STATUS_SUCCESS && b == STATUS_SUCCESS;
    if (first) CloseHandle(first);
    if (second) CloseHandle(second);
    printf("Virtual-disc concurrent read: %s\n", shared_ok ? "PASS" : "FAIL");
    return ok && exclusive_ok && shared_ok ? 0 : 1;
}

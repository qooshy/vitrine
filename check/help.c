// What the checker needs from Windows: worker processes, a shared job counter, and the branch counters.
#include <windows.h>
#include <tlhelp32.h>
#include <stdint.h>
#include <string.h>

static LONG volatile *turn;
void ck_share(const uint8_t *p, size_t n) {
  char s[128] = "Local\\"; memcpy(s + 6, p, n < 100 ? n : 100);
  HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 4096, s);
  turn = MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, 64);
}
uint32_t ck_next(void) { return (uint32_t)InterlockedIncrement(turn) - 1; }

// Workers run at idle priority and end with the program that started them.
static HANDLE job, kids[64]; static DWORD nkids;
int32_t ck_spawn(const uint8_t *p, size_t n) {
  if (!job) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION l = { 0 }; l.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    job = CreateJobObjectW(0, 0); SetInformationJobObject(job, JobObjectExtendedLimitInformation, &l, sizeof l);
  }
  wchar_t exe[1024], w[4096]; GetModuleFileNameW(0, exe, 1024);
  int k = wsprintfW(w, L"\"%s\" ", exe); k += MultiByteToWideChar(CP_UTF8, 0, (const char *)p, (int)n, w + k, 3000); w[k] = 0;
  STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
  if (nkids == 64 || !CreateProcessW(exe, w, 0, 0, FALSE, IDLE_PRIORITY_CLASS | CREATE_NO_WINDOW | CREATE_SUSPENDED, 0, 0, &si, &pi)) return 0;
  AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); CloseHandle(pi.hThread); kids[nkids++] = pi.hProcess;
  return 1;
}
uint32_t ck_failed(void) { uint32_t f = 0; for (DWORD i = 0; i < nkids; i++) { DWORD c = 1; WaitForSingleObject(kids[i], INFINITE); GetExitCodeProcess(kids[i], &c); f += c != 0; } nkids = 0; return f; }
uint32_t ck_cores(void) { SYSTEM_INFO i; GetSystemInfo(&i); return i.dwNumberOfProcessors; }
void ck_sleep(uint32_t ms) { Sleep(ms); }
double ck_cpu(void) { FILETIME c, e, k, u; GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u); return (*(int64_t *)&k + *(int64_t *)&u) / 1e7; }

// Whether a match is on, from the list of program names alone; nothing is opened or attached to.
int32_t ck_match(void) {
  HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); PROCESSENTRY32W e = { sizeof e }; int32_t y = 0;
  for (BOOL ok = Process32FirstW(h, &e); ok; ok = Process32NextW(h, &e)) if (!lstrcmpiW(e.szExeFile, L"League of Legends.exe")) y = 1;
  CloseHandle(h); return y;
}
void ck_say(const uint8_t *p, size_t n) { DWORD g; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), p, (DWORD)n, &g, 0); }

// One byte per branch of the app's code, filled in by the compiler in the coverage build and absent from the plain one.
#pragma section(".SCOV$CA", read, write)
#pragma section(".SCOV$CZ", read, write)
__declspec(allocate(".SCOV$CA")) uint64_t __start___sancov_cntrs = 0;
__declspec(allocate(".SCOV$CZ")) uint8_t __stop___sancov_cntrs = 0;
#define FROM ((uint8_t *)(&__start___sancov_cntrs + 1))
#define SIZE ((size_t)(&__stop___sancov_cntrs - FROM))
void __sanitizer_cov_8bit_counters_init(uint8_t *a, uint8_t *b) { (void)a; (void)b; }
size_t ck_branches(uint8_t *b, size_t n) { if (n >= SIZE) { memcpy(b, FROM, SIZE); memset(FROM, 0, SIZE); } return SIZE; }

/* MarioLuigiDreamTeam.exe --setup: builds a playable Mario & Luigi: Dream Team Bros. folder from the player's own copy.
 * The window is the Tales of Hearts R kit's setup design (design.h, languages.h); the steps run here, on a thread:
 *   1. checks the ROM (a 3DS title, decrypted) and the compiler; with none on the machine, and the player's yes, Zig is
 *      downloaded into _build (as Zakuro does: Zig's mirrors, then ziglang.org, checked against its SHA-256)
 *   2. copies this executable and its support files and copies the ROM into the install folder (game\)
 *   3. 3dsrecomp build <ROM> <install>\_build\out: the game's code to C, compiled into a DLL
 *   4. the DLL into recompiled\. D-pad movement is built into Settings > Mods.
 *   5. _build deleted (Zig with it), unless "Keep build files"
 * Nothing is written outside the install folder: 3dsrecomp runs with APPDATA / LOCALAPPDATA / Zig's cache inside _build.
 * Win32 only (mingw-w64 or llvm-mingw: see build_setup.sh). The fields are kept in MarioLuigiDreamTeam-Setup.ini. */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#define COBJMACROS
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <bcrypt.h>

#define APP_VERSION L"1.1"
#define ZAKURO_VERSION L"0.2.33"
#define KIT_VERSION L"0.1-test"   /* shown in the header: "<game> Recomp - v1.0" */
#define WM_APP_OUT (WM_APP + 1)
#define WM_APP_DONE (WM_APP + 2)
#define WM_APP_STEP (WM_APP + 3)
#define WM_BUILD_BEGIN (WM_APP + 4)
#define WM_BUILD_END (WM_APP + 5)
#define BUILD_TIMER 43
#define STEPS 5
#define TITLE_ID 0x00040000000D9000ull   /* Mario & Luigi: Dream Team Bros., EUR */
/* the game's update this kit knows: 1.1 of the EUR copy */
#define UPDATE_ID 0x0004000E000D9000ULL
#define UPDATE_VERSION 1024
enum { F_ROM, F_UPD, F_CC, F_DEST, NF };
enum { ID_EDIT=100, ID_BROWSE=120, ID_START=200, ID_OPEN, ID_KEEP, ID_LANG, ID_COPY, ID_LOG };
#include "languages.h"
#define GAME L"Mario & Luigi: Dream Team Bros."
#define REGION L"EUR"
#define ACCENT RGB(104,66,170)
#define BRIGHT RGB(182,146,255)
static HINSTANCE hinst;
static HWND hwnd,h_label[NF],h_edit[NF],h_browse[NF],h_keep,h_log,h_status,h_start,h_open;
static HFONT f_ui,f_title,f_small,f_mono,f_title2,f_title3,f_small2;
static UINT dpi = 96;
static HANDLE job;
static volatile LONG running, cancel;
static int finished_ok;
static wchar_t here[MAX_PATH], ini[MAX_PATH];
static wchar_t a_upd[MAX_PATH], a_rom[MAX_PATH], a_cc[MAX_PATH], a_dest[MAX_PATH]; static int a_keep, a_zig;   /* (the worker's copy of the fields) */

static int S(int v) { return MulDiv(v, dpi, 96); }
static int exists(const wchar_t *p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
static int is_dir(const wchar_t *p) { DWORD a = GetFileAttributesW(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static void get_text(int i, wchar_t *out, int n) {
	GetWindowTextW(h_edit[i], out, n);
	wchar_t *e = out + wcslen(out); while (e > out && (e[-1] == L' ' || e[-1] == L'"' || e[-1] == L'\\')) *--e = 0;
	wchar_t *s = out; while (*s == L' ' || *s == L'"') s++; memmove(out, s, (wcslen(s) + 1) * sizeof *s);
}
static void full(const wchar_t *rel, wchar_t *out) { wchar_t t[MAX_PATH * 2]; swprintf(t, MAX_PATH * 2, L"%ls\\%ls", here, rel); if (!GetFullPathNameW(t, MAX_PATH, out, NULL)) wcscpy(out, t); }

static HFONT make_font(int pt, int weight, const wchar_t *face) {
	NONCLIENTMETRICSW m = { .cbSize = sizeof m }; SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof m, &m, 0);
	LOGFONTW lf = m.lfMessageFont; lf.lfHeight = -MulDiv(pt, dpi, 72); lf.lfWeight = weight; if (face) wcscpy(lf.lfFaceName, face);
	return CreateFontIndirectW(&lf);
}

#include "design.h"

/* Only the window thread edits the log and the progress range. */
static struct {
    ULONGLONG start;
    unsigned done, total;
    int first, last, running;
    wchar_t line[256];
    size_t used;
    int long_line;
} progress;

static void append(const wchar_t *s) {
	size_t n = wcslen(s); wchar_t *c = malloc((n * 2 + 1) * sizeof *c), *w = c; if (!c) return;
	for (size_t i = 0; i < n; i++) { if (s[i] == L'\r') continue; if (s[i] == L'\n') *w++ = L'\r'; *w++ = s[i]; }
	*w = 0;
	int len = GetWindowTextLengthW(h_log);
	if (len > 1500000) {
        if (progress.first >= len / 2) {
            progress.first -= len / 2;
            progress.last -= len / 2;
        } else {
            progress.first = -1;
        }
        SendMessageW(h_log, EM_SETSEL, 0, len / 2); SendMessageW(h_log, EM_REPLACESEL, FALSE, (LPARAM)L""); len = GetWindowTextLengthW(h_log); }
	SendMessageW(h_log, EM_SETSEL, len, len); SendMessageW(h_log, EM_REPLACESEL, FALSE, (LPARAM)c);
	free(c);
}

static void show_progress(void) {
    if (!progress.running || !progress.total) return;
    ULONGLONG seconds = (GetTickCount64() - progress.start) / 1000;
    unsigned percent = (unsigned)(100ULL * progress.done / progress.total);
    wchar_t text[128];
    swprintf(text, 128, L"compiled %u of %u (%u%% - %02llu:%02llu)",
        progress.done, progress.total, percent, seconds / 60, seconds % 60);
    if (progress.first < 0) {
        append(L"\n");
        progress.first = GetWindowTextLengthW(h_log) - 2;
        progress.last = progress.first;
    }
    DWORD start, end;
    SendMessageW(h_log, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
    int follow = start == end && (int)end == GetWindowTextLengthW(h_log);
    SendMessageW(h_log, EM_SETSEL, progress.first, progress.last);
    SendMessageW(h_log, EM_REPLACESEL, FALSE, (LPARAM)text);
    progress.last = progress.first + (int)wcslen(text);
    if (follow) {
        int len = GetWindowTextLengthW(h_log);
        SendMessageW(h_log, EM_SETSEL, len, len);
        SendMessageW(h_log, EM_SCROLLCARET, 0, 0);
    } else {
        SendMessageW(h_log, EM_SETSEL, start, end);
    }
}

/* A pipe read may contain multiple compiler messages or part of a line. */
static void build_output(const wchar_t *s, int flush) {
    while (*s || (flush && progress.used)) {
        wchar_t ch = *s ? *s++ : L'\n';
        if (ch == L'\r') continue;
        if (ch != L'\n') {
            progress.line[progress.used++] = ch;
            if (progress.used == 255) {
                progress.line[progress.used] = 0;
                append(progress.line);
                progress.used = 0;
                progress.long_line = 1;
            }
            continue;
        }
        progress.line[progress.used] = 0;
        unsigned done, total;
        wchar_t extra;
        if (!progress.long_line &&
            swscanf(progress.line, L"compiled %u of %u %lc", &done, &total, &extra) == 2 &&
            total && done <= total) {
            progress.done = done;
            progress.total = total;
            show_progress();
            if (done == total) {
                KillTimer(hwnd, BUILD_TIMER);
                progress.running = 0;
            }
        } else {
            append(progress.line);
            append(L"\n");
        }
        progress.used = 0;
        progress.long_line = 0;
    }
}

/* ---- the log, from any thread */
static void post(const wchar_t *fmt, ...) {
	wchar_t buf[2048]; va_list ap; va_start(ap, fmt); vswprintf(buf, 2048, fmt, ap); va_end(ap);
	PostMessageW(hwnd, WM_APP_OUT, 0, (LPARAM)_wcsdup(buf));
}
/* ---- the ROM: NCSD (.cci/.3ds) or a bare NCCH (.cxi); its first partition's program id, and whether it is decrypted */
static int read_rom(const wchar_t *path, unsigned long long *id, int *decrypted) {
	HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (f == INVALID_HANDLE_VALUE) return 0;
	unsigned char h[0x200]; DWORD n = 0; LONGLONG off = 0; int ok = 0;
	if (ReadFile(f, h, sizeof h, &n, NULL) && n == sizeof h) {
		if (!memcmp(h + 0x100, "NCSD", 4)) {
			off = (LONGLONG)(*(unsigned *)(h + 0x120)) * 0x200;
			LARGE_INTEGER li; li.QuadPart = off; SetFilePointerEx(f, li, NULL, FILE_BEGIN);
			ok = ReadFile(f, h, sizeof h, &n, NULL) && n == sizeof h;
		} else ok = 1;
		if (ok && !memcmp(h + 0x100, "NCCH", 4)) { memcpy(id, h + 0x118, 8); *decrypted = (h[0x18F] & 4) != 0; } else ok = 0;
	}
	CloseHandle(f);
	return ok;
}

/* ---- the update: a .cia (header, certificates, ticket, TMD, content, each 64-byte aligned) of title UPDATE_ID, version
   UPDATE_VERSION, whose program is a decrypted NCCH */
static int read_update(const wchar_t *path) {
	HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (f == INVALID_HANDLE_VALUE) return 0;
	unsigned char h[0x200]; DWORD n = 0; int ok = 0;
	#define UP64(x) (((LONGLONG)(x) + 63) & ~63LL)
	if (ReadFile(f, h, 0x20, &n, NULL) && n == 0x20 && *(unsigned *)h == 0x2020) {
		LONGLONG tmd = UP64(*(unsigned *)h) + UP64(*(unsigned *)(h + 8)) + UP64(*(unsigned *)(h + 12));
		LONGLONG content = tmd + UP64(*(unsigned *)(h + 16));
		LARGE_INTEGER li; li.QuadPart = tmd; SetFilePointerEx(f, li, NULL, FILE_BEGIN);
		if (ReadFile(f, h, sizeof h, &n, NULL) && n == sizeof h && !memcmp(h, "\x00\x01\x00\x04", 4)) {   /* (RSA-2048 signature) */
			unsigned long long id = 0; for (int i = 0; i < 8; i++) id = id << 8 | h[0x18C + i];
			unsigned version = h[0x1DC] << 8 | h[0x1DD];
			li.QuadPart = content; SetFilePointerEx(f, li, NULL, FILE_BEGIN);
			ok = id == UPDATE_ID && version == UPDATE_VERSION && ReadFile(f, h, sizeof h, &n, NULL) && n == sizeof h && !memcmp(h + 0x100, "NCCH", 4) && (h[0x18F] & 4);
		}
	}
	#undef UP64
	CloseHandle(f);
	return ok;
}

/* ---- the C compiler when the field is empty: Zig. One Zakuro already downloaded if there is one (else the setup offers
   to download it for this install). A compiler picked in the field (gcc, clang, zig) is used as it is. */
static int find_cc(wchar_t *out) {
	wchar_t t[MAX_PATH];
	/* a Zig that Zakuro downloaded */
	wchar_t pat[MAX_PATH], base[3][MAX_PATH]; int nb = 0;
	full(L"..\\bin\\cache\\zakuro\\tools", base[nb++]); full(L"bin\\cache\\zakuro\\tools", base[nb++]);
	if (GetEnvironmentVariableW(L"LOCALAPPDATA", t, MAX_PATH)) swprintf(base[nb++], MAX_PATH, L"%ls\\zakuro\\tools", t);
	for (int i = 0; i < nb; i++) {
		swprintf(pat, MAX_PATH, L"%ls\\zig-*", base[i]);
		WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
		if (h != INVALID_HANDLE_VALUE) {
			do { swprintf(t, MAX_PATH, L"%ls\\%ls\\zig.exe", base[i], fd.cFileName); if (exists(t)) { FindClose(h); wcscpy(out, t); return 1; } } while (FindNextFileW(h, &fd));
			FindClose(h);
		}
	}
	return 0;
}

/* ---- running 3dsrecomp, its output into the log; in the job (closing the window stops it and its compilers) */
static int run_child(wchar_t *cmd, const wchar_t *cwd, wchar_t *env) {
	SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
	HANDLE rd, wr; if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
	SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
	STARTUPINFOW si = { .cb = sizeof si, .dwFlags = STARTF_USESTDHANDLES, .hStdOutput = wr, .hStdError = wr, .hStdInput = GetStdHandle(STD_INPUT_HANDLE) };
	PROCESS_INFORMATION pi;
	if (!CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT, env, cwd, &si, &pi)) {
		post(L"could not start %ls (error %lu)\n", cmd, GetLastError()); CloseHandle(rd); CloseHandle(wr); return -1;
	}
	PostMessageW(hwnd, WM_BUILD_BEGIN, 0, 0);
	AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); CloseHandle(pi.hThread); CloseHandle(wr);
	char buf[8192], carry[8]; int nc = 0; DWORD n;
	while (ReadFile(rd, buf, sizeof buf - 8, &n, NULL) && n) {
		char all[8200]; memcpy(all, carry, nc); memcpy(all + nc, buf, n); int len = nc + (int)n, cut = len; nc = 0;
		for (int k = 1; k <= 3 && k <= len; k++) {   /* (a UTF-8 sequence split between reads waits for its end) */
			unsigned char b = (unsigned char)all[len - k]; if ((b & 0xC0) == 0x80) continue;
			int need = b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : b >= 0xC0 ? 2 : 1; if (need > k) cut = len - k; break;
		}
		nc = len - cut; memcpy(carry, all + cut, nc);
		int wn = MultiByteToWideChar(CP_UTF8, 0, all, cut, NULL, 0); wchar_t *w = malloc((wn + 1) * sizeof *w); if (!w) continue;
		MultiByteToWideChar(CP_UTF8, 0, all, cut, w, wn); w[wn] = 0; PostMessageW(hwnd, WM_APP_OUT, 1, (LPARAM)w);
	}
	CloseHandle(rd);
	WaitForSingleObject(pi.hProcess, INFINITE);
	DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hProcess);
	PostMessageW(hwnd, WM_BUILD_END, 0, 0);
	return (int)code;
}

/* an environment block: this process's, with the given NAME=value pairs replaced or added (NULL-terminated list) */
static wchar_t *make_env(const wchar_t **set) {
	wchar_t *cur = GetEnvironmentStringsW(); size_t total = 0;
	for (wchar_t *p = cur; *p; p += wcslen(p) + 1) total += wcslen(p) + 1;
	for (int i = 0; set[i]; i++) total += wcslen(set[i]) + 1;
	wchar_t *out = malloc((total + 2) * sizeof *out), *w = out;
	for (wchar_t *p = cur; *p; p += wcslen(p) + 1) {
		int skip = 0;
		for (int i = 0; set[i] && !skip; i++) { const wchar_t *eq = wcschr(set[i], L'='); size_t k = eq - set[i] + 1; if (!_wcsnicmp(p, set[i], k)) skip = 1; }
		if (!skip) { wcscpy(w, p); w += wcslen(p) + 1; }
	}
	for (int i = 0; set[i]; i++) { wcscpy(w, set[i]); w += wcslen(set[i]) + 1; }
	*w = 0;
	FreeEnvironmentStringsW(cur);
	return out;
}

static void rmtree(const wchar_t *dir) {   /* (SHFileOperation wants a double-NUL-terminated list) */
	wchar_t from[MAX_PATH + 2] = { 0 }; wcsncpy(from, dir, MAX_PATH);
	SHFILEOPSTRUCTW op = { .wFunc = FO_DELETE, .pFrom = from, .fFlags = FOF_NO_UI };
	SHFileOperationW(&op);
}
static void mkdirs(const wchar_t *dir) { SHCreateDirectoryExW(NULL, dir, NULL); }

static DWORD CALLBACK copy_progress(LARGE_INTEGER total, LARGE_INTEGER done, LARGE_INTEGER a, LARGE_INTEGER b, DWORD c, DWORD d, HANDLE e, HANDLE f, LPVOID last) {
	(void)a; (void)b; (void)c; (void)d; (void)e; (void)f;
	int pct = total.QuadPart ? (int)(done.QuadPart * 100 / total.QuadPart) : 100;
	if (pct >= *(int *)last + 10) { *(int *)last = pct; post(L"  %d%%\n", pct); }
	return cancel ? PROGRESS_CANCEL : PROGRESS_CONTINUE;
}

/* ---- Zig, downloaded for this install only (the release and checksum Zakuro 0.2.33 uses) */
#define ZIG_NAME L"zig-x86_64-windows-0.17.0"
#define ZIG_SIZE 100268137LL
static const char ZIG_SHA256[] = "b5663f69581dcf391293fbf16c06cb80d81d806545ce618b4d0bab7f0eb8c428";

/* runs a program with no window and waits, every second telling how big file has grown (when given) */
static int run_wait(wchar_t *cmd, const wchar_t *file, LONGLONG size) {
	STARTUPINFOW si = { .cb = sizeof si }; PROCESS_INFORMATION pi;
	if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, NULL, &si, &pi)) return -1;
	AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); CloseHandle(pi.hThread);
	int last = -10;
	while (WaitForSingleObject(pi.hProcess, 1000) == WAIT_TIMEOUT) {
		if (cancel) { TerminateProcess(pi.hProcess, 1); break; }
		WIN32_FILE_ATTRIBUTE_DATA fa;
		if (file && size && GetFileAttributesExW(file, GetFileExInfoStandard, &fa)) {
			int pct = (int)((((LONGLONG)fa.nFileSizeHigh << 32 | fa.nFileSizeLow) * 100) / size);
			if (pct >= last + 10) { last = pct - pct % 10; post(L"  %d%%\n", pct); }
		}
	}
	DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hProcess);
	return (int)code;
}

static int sha256_is(const wchar_t *path, const char *want) {
	HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
	if (f == INVALID_HANDLE_VALUE) return 0;
	BCRYPT_ALG_HANDLE alg; BCRYPT_HASH_HANDLE h; unsigned char d[32], *buf = malloc(1 << 20); DWORD n; int ok = 0;
	if (buf && !BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0)) {
		if (!BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0)) {
			while (ReadFile(f, buf, 1 << 20, &n, NULL) && n) BCryptHashData(h, buf, n, 0);
			if (!BCryptFinishHash(h, d, 32, 0)) {
				char hex[65]; for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", d[i]);
				ok = !strcmp(hex, want);
			}
			BCryptDestroyHash(h);
		}
		BCryptCloseAlgorithmProvider(alg, 0);
	}
	free(buf); CloseHandle(f);
	return ok;
}

/* downloads and unpacks Zig into work\zig; its zig.exe in out */
static int get_zig(const wchar_t *work, wchar_t *out) {
	wchar_t sys[MAX_PATH], curl[MAX_PATH], tar[MAX_PATH], dir[MAX_PATH], zip[MAX_PATH], list[MAX_PATH];
	GetSystemDirectoryW(sys, MAX_PATH);
	swprintf(curl, MAX_PATH, L"%ls\\curl.exe", sys); swprintf(tar, MAX_PATH, L"%ls\\tar.exe", sys);
	if (!exists(curl) || !exists(tar)) { post(L"ERROR: Windows' curl.exe / tar.exe are missing (Windows 10 1803 or later has them): install a C compiler instead\n"); return 0; }
	swprintf(dir, MAX_PATH, L"%ls\\zig", work); mkdirs(dir);
	swprintf(out, MAX_PATH, L"%ls\\" ZIG_NAME L"\\zig.exe", dir);
	if (exists(out)) { post(L"  Zig already downloaded\n"); return 1; }
	swprintf(zip, MAX_PATH, L"%ls\\" ZIG_NAME L".zip", dir); swprintf(list, MAX_PATH, L"%ls\\mirrors.txt", dir);
	static wchar_t cmd[4 * MAX_PATH], urls[24][300]; int nu = 0;
	/* the mirrors the Zig project lists first, in a random order, then ziglang.org itself, as it asks of tools */
	swprintf(cmd, 4 * MAX_PATH, L"\"%ls\" -sSfL --max-time 30 -o \"%ls\" https://ziglang.org/download/community-mirrors.txt", curl, list);
	if (run_wait(cmd, NULL, 0) == 0) {
		FILE *f = _wfopen(list, L"r"); char line[512];
		while (f && fgets(line, sizeof line, f) && nu < 20) {
			char *e = line + strlen(line); while (e > line && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ' || e[-1] == '/')) *--e = 0;
			if (!strncmp(line, "https://", 8)) swprintf(urls[nu++], 300, L"%hs/" ZIG_NAME L".zip", line);
		}
		if (f) fclose(f);
		srand(GetTickCount());
		for (int i = nu - 1; i > 0; i--) { int j = rand() % (i + 1); wchar_t t[300]; wcscpy(t, urls[i]); wcscpy(urls[i], urls[j]); wcscpy(urls[j], t); }
	}
	swprintf(urls[nu++], 300, L"https://ziglang.org/download/0.17.0/" ZIG_NAME L".zip");
	for (int i = 0; i < nu && !cancel; i++) {
		post(L"  downloading Zig from %ls\n", urls[i]);
		DeleteFileW(zip);
		swprintf(cmd, 4 * MAX_PATH, L"\"%ls\" -sSfL --connect-timeout 20 --speed-time 30 --speed-limit 1024 -o \"%ls\" \"%ls\"", curl, zip, urls[i]);
		if (run_wait(cmd, zip, ZIG_SIZE)) { post(L"  that one failed\n"); continue; }
		if (!sha256_is(zip, ZIG_SHA256)) { post(L"  the download doesn't match Zig's SHA-256: trying another\n"); continue; }
		post(L"  unpacking\n");
		swprintf(cmd, 4 * MAX_PATH, L"\"%ls\" -xf \"%ls\" -C \"%ls\"", tar, zip, dir);
		int rc = run_wait(cmd, NULL, 0);
		DeleteFileW(zip);
		if (rc || !exists(out)) { post(L"ERROR: could not unpack Zig\n"); return 0; }
		return 1;
	}
	post(L"ERROR: could not download Zig from ziglang.org or its mirrors\n");
	return 0;
}

static int step(int n) { PostMessageW(hwnd, WM_APP_STEP, n, 0); post(L"%ls\n", T->steps[n]); return !cancel; }

/* Keep the installer usable from either the ZIP or the installed copy.
 * Never overwrite a running executable or its loaded SDL library in place. */
static BOOL install_program(void) {
	wchar_t src[MAX_PATH], dst[MAX_PATH];
	if (!GetModuleFileNameW(NULL, src, MAX_PATH)) return FALSE;
	swprintf(dst, MAX_PATH, L"%ls\\MarioLuigiDreamTeam.exe", a_dest);
	if (!_wcsicmp(here, a_dest)) return TRUE;
	if (!CopyFileW(src, dst, FALSE)) return FALSE;
	swprintf(dst, MAX_PATH, L"%ls\\files", a_dest);
	mkdirs(dst);
	const wchar_t *files[] = { L"SDL3.dll", L"SDL3-LICENSE.txt", L"Zakuro-LICENSE.txt",
		L"files\\3dsrecomp.exe", L"LICENSE", 0 };
	for (int i = 0; files[i]; ++i) {
		full(files[i], src);
		swprintf(dst, MAX_PATH, L"%ls\\%ls", a_dest, files[i]);
		if (!CopyFileW(src, dst, FALSE)) {
			post(L"ERROR: could not copy %ls (error %lu)\n", src, GetLastError());
			return FALSE;
		}
	}
	return TRUE;
}

static DWORD WINAPI worker(LPVOID arg) {
	(void)arg;
	int ok = 0;
	wchar_t t[MAX_PATH * 2], work[MAX_PATH], out[MAX_PATH], game_rom[MAX_PATH], cc[MAX_PATH];
	unsigned long long id = 0; int decrypted = 0;
	/* 1 */
	step(0);
	if (!read_rom(a_rom, &id, &decrypted)) { post(L"ERROR: %ls is not a 3DS game (no NCSD / NCCH header)\n", a_rom); goto end; }
	if (!decrypted) { post(L"ERROR: this copy is encrypted. The setup needs a decrypted one (GodMode9's \"Decrypt\", or a tool such as 3dstool / Batch CIA 3DS Decryptor).\n"); goto end; }
	post(L"  title %016llX%ls\n", id, id == TITLE_ID ? L" (EUR)" : L" (not the EUR copy this kit was made for)");
	if (id != TITLE_ID) { post(L"ERROR: Dream Team Bros. EUR (00040000000D9000) required.\n"); goto end; }
    int updated = *a_upd != 0;
	if (updated && (id != TITLE_ID || !read_update(a_upd))) { post(L"ERROR: %ls\n", T->need[F_UPD]); goto end; }
	if (updated) post(L"  update 1.1\n");
	swprintf(work, MAX_PATH, L"%ls\\_build", a_dest); swprintf(out, MAX_PATH, L"%ls\\out", work);
	wcscpy(cc, a_cc);
	if (!*cc && !a_zig && !find_cc(cc)) { post(L"ERROR: %ls\n", T->no_cc); goto end; }
	if (!*cc && a_zig) { mkdirs(work); if (!get_zig(work, cc)) goto end; }
	if (!exists(cc)) { post(L"ERROR: compiler not found: %ls\n", cc); goto end; }
	post(L"  compiler: %ls\n", cc);
	/* 2 */
	if (!step(1)) goto end;
	mkdirs(a_dest);
	const wchar_t *subs[] = { L"game", L"recompiled", L"saves", L"textures", L"cheats", L"states", L"logs", L"data", 0 };
	for (int i = 0; subs[i]; i++) { swprintf(t, MAX_PATH, L"%ls\\%ls", a_dest, subs[i]); mkdirs(t); }
	if (!install_program()) {
		post(L"ERROR: could not install the program (error %lu). Close the game and check the extracted files.\n", GetLastError());
		goto end;
	}
	{	/* Trace.cmd: the game w/ Zakuro's frame pacing tracer, see the kit's README */
		static const char TRACE[] = "@echo off\r\nrem Starts the game with Zakuro's frame pacing tracer: every 5 seconds logs\\zakuro.log gets the pictures\r\nrem a second, the waits by caller and the changes of the words in ZAKURO_TRACE_WATCH (hex, comma separated).\r\nset ZAKURO_TRACE_FRAMES=1\r\nstart \"\" \"%~dp0MarioLuigiDreamTeam.exe\" %*\r\n";
		wchar_t tc[MAX_PATH]; swprintf(tc, MAX_PATH, L"%ls\\Trace.cmd", a_dest);
		HANDLE tf = CreateFileW(tc, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL); DWORD tn;
		if (tf != INVALID_HANDLE_VALUE) { WriteFile(tf, TRACE, sizeof TRACE - 1, &tn, NULL); CloseHandle(tf); }
	}
	const wchar_t *name = wcsrchr(a_rom, L'\\'); name = name ? name + 1 : a_rom;
	swprintf(game_rom, MAX_PATH, L"%ls\\game\\%ls", a_dest, name);
	{	/* the update goes to game\update.cia, where the game looks for it; with none chosen, that one goes */
		wchar_t game_upd[MAX_PATH]; swprintf(game_upd, MAX_PATH, L"%ls\\game\\update.cia", a_dest);
		if (!updated) DeleteFileW(game_upd);
		else if (_wcsicmp(game_upd, a_upd)) {
			post(L"  update -> game\\update.cia\n");
			int last = 0;
			if (!CopyFileExW(a_upd, game_upd, copy_progress, &last, NULL, 0)) { post(L"ERROR: could not copy the update (error %lu)\n", GetLastError()); goto end; }
			wcscpy(a_upd, game_upd);
		}
	}
	if (_wcsicmp(game_rom, a_rom)) {
		/* (one copy of the game in game\: any other ROM there goes) */
		swprintf(t, MAX_PATH, L"%ls\\game\\*", a_dest);
		WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(t, &fd);
		if (h != INVALID_HANDLE_VALUE) { do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && _wcsicmp(fd.cFileName, name) && _wcsicmp(fd.cFileName, L"update.cia")) { swprintf(t, MAX_PATH, L"%ls\\game\\%ls", a_dest, fd.cFileName); DeleteFileW(t); } } while (FindNextFileW(h, &fd)); FindClose(h); }
		post(L"  %ls -> game\\\n", name);
		int last = 0;
		if (!CopyFileExW(a_rom, game_rom, copy_progress, &last, NULL, 0)) { post(L"ERROR: could not copy the game (error %lu)\n", GetLastError()); goto end; }
	}
	/* 3 */
	if (!step(2)) goto end;
	swprintf(t, MAX_PATH, L"%ls\\appdata\\3dsrecomp", work); mkdirs(t);
	swprintf(t, MAX_PATH, L"%ls\\local", work); mkdirs(t);
	/* recompiled\<title>.update says the last library was built w/ the update */
	wchar_t mark[MAX_PATH]; swprintf(mark, MAX_PATH, L"%ls\\recompiled\\%016llX.update", a_dest, id);
	{	/* the hints Zakuro wrote beside the last library (functions it found running the game) help the next build, when it
		   was of the same version of the game */
		wchar_t from[MAX_PATH], to[MAX_PATH];
		swprintf(from, MAX_PATH, L"%ls\\recompiled\\%016llX.hints", a_dest, id); swprintf(to, MAX_PATH, L"%ls\\appdata\\3dsrecomp\\%016llX.hints", work, id);
		if (exists(from) && exists(mark) == updated) CopyFileW(from, to, FALSE);
		else if (exists(from)) DeleteFileW(from);
	}
	/* (3dsrecomp splits CC at spaces: the compiler goes by its file name, its folder first on PATH) */
	wchar_t e_cc[MAX_PATH + 8], e_app[MAX_PATH + 16], e_loc[MAX_PATH + 16], e_zig[MAX_PATH + 32], ccdir[MAX_PATH];
	static wchar_t e_path[32768], oldpath[32000];
	size_t cl = wcslen(cc); int zig = cl >= 7 && !_wcsicmp(cc + cl - 7, L"zig.exe");
	wcscpy(ccdir, cc); wchar_t *slash = wcsrchr(ccdir, L'\\'); const wchar_t *ccname = slash ? slash + 1 : cc; if (slash) *slash = 0;
	if (!GetEnvironmentVariableW(L"PATH", oldpath, 32000)) oldpath[0] = 0;
	swprintf(e_path, 32768, L"PATH=%ls;%ls", ccdir, oldpath);
	swprintf(e_cc, MAX_PATH + 8, L"CC=%ls%ls", ccname, zig ? L" cc" : L"");
	swprintf(e_app, MAX_PATH + 16, L"APPDATA=%ls\\appdata", work); swprintf(e_loc, MAX_PATH + 16, L"LOCALAPPDATA=%ls\\local", work);
	swprintf(e_zig, MAX_PATH + 32, L"ZIG_GLOBAL_CACHE_DIR=%ls\\zig-cache", work);
	const wchar_t *set[] = { e_cc, e_path, e_app, e_loc, e_zig, 0 };
	wchar_t *env = make_env(set);
	wchar_t tool[MAX_PATH]; full(L"files\\3dsrecomp.exe", tool);
	static wchar_t cmd[4 * MAX_PATH];
	swprintf(cmd, 4 * MAX_PATH, L"\"%ls\" build \"%ls\" \"%ls\"", tool, game_rom, out);
	if (updated) swprintf(cmd + wcslen(cmd), 4 * MAX_PATH - wcslen(cmd), L" --update \"%ls\"", a_upd);
	int rc = run_child(cmd, work, env);
	free(env);
	if (rc) { post(L"ERROR: 3dsrecomp stopped (code %d): see the messages above\n", rc); goto end; }
	/* 4 */
	if (!step(3)) goto end;
	{
		wchar_t lib[MAX_PATH], dst[MAX_PATH], old[MAX_PATH];
		swprintf(lib, MAX_PATH, L"%ls\\%016llX.dll", out, id); swprintf(dst, MAX_PATH, L"%ls\\recompiled\\%016llX.dll", a_dest, id);
		swprintf(old, MAX_PATH, L"%ls\\recompiled\\%016llX.dll.old", a_dest, id);
		if (!exists(lib)) { post(L"ERROR: 3dsrecomp made no %ls\n", lib); goto end; }
		DeleteFileW(old); MoveFileW(dst, old);   /* (a running game keeps the one it loaded) */
		if (!CopyFileW(lib, dst, FALSE)) { post(L"ERROR: could not copy the library to %ls (error %lu)\n", dst, GetLastError()); goto end; }
		DeleteFileW(old);
		/* --prepare stamps refer to the previous portable build. */
		swprintf(t, MAX_PATH, L"%ls\\prepared-version", a_dest);
		DeleteFileW(t);
		post(L"  recompiled\\%016llX.dll\n", id);
		if (updated != exists(mark)) {
			wchar_t states[MAX_PATH]; swprintf(states, MAX_PATH, L"%ls\\states\\*", a_dest);
			WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(states, &fd); int any = 0;
			if (h != INVALID_HANDLE_VALUE) { do { if (fd.cFileName[0] != L'.') any = 1; } while (FindNextFileW(h, &fd)); FindClose(h); }
			if (any) post(L"  note: save states made with the other version of the game don't work with this one (the game's own saves do)\n");
		}
		if (updated) { HANDLE m = CreateFileW(mark, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (m != INVALID_HANDLE_VALUE) CloseHandle(m); }
		else DeleteFileW(mark);
	}
	/* 5 */
	step(4);
	if (!a_keep) { rmtree(work); post(L"  _build removed\n"); }
	else post(L"  build files kept in %ls\n", work);
	ok = 1;
end:
	PostMessageW(hwnd, WM_APP_DONE, ok, 0);
	return 0;
}


/* ---- the window */
static int pick_folder(const wchar_t *title, wchar_t *out) {
	IFileOpenDialog *d; int ok = 0;
	if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d))) return 0;
	DWORD o; IFileOpenDialog_GetOptions(d, &o); IFileOpenDialog_SetOptions(d, o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
	if (title && *title) IFileOpenDialog_SetTitle(d, title);
	wchar_t start[MAX_PATH]; wcscpy(start, out);
	while (*start && !is_dir(start)) { wchar_t *s = wcsrchr(start, L'\\'); if (!s) { *start = 0; break; } *s = 0; }   /* (the nearest folder that exists) */
	if (*start) { IShellItem *f; if (SUCCEEDED(SHCreateItemFromParsingName(start, NULL, &IID_IShellItem, (void **)&f))) { IFileOpenDialog_SetFolder(d, f); IShellItem_Release(f); } }
	if (SUCCEEDED(IFileOpenDialog_Show(d, hwnd))) {
		IShellItem *r; if (SUCCEEDED(IFileOpenDialog_GetResult(d, &r))) {
			wchar_t *p; if (SUCCEEDED(IShellItem_GetDisplayName(r, SIGDN_FILESYSPATH, &p))) { wcsncpy(out, p, MAX_PATH - 1); out[MAX_PATH - 1] = 0; CoTaskMemFree(p); ok = 1; }
			IShellItem_Release(r);
		}
	}
	IFileOpenDialog_Release(d);
	return ok;
}
static int pick_file(int which, wchar_t *out) {
	wchar_t buf[MAX_PATH]; wcscpy(buf, out);
	OPENFILENAMEW o = { .lStructSize = sizeof o, .hwndOwner = hwnd, .lpstrFile = buf, .nMaxFile = MAX_PATH, .Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR };
	o.lpstrTitle = T->label[which];
	o.lpstrFilter = which == F_UPD ? L"Update (*.cia)\0*.cia\0All files\0*.*\0" : which == F_ROM ? L"3DS game (*.cci, *.3ds, *.cxi)\0*.cci;*.3ds;*.cxi\0All files\0*.*\0" : L"C compiler (clang.exe, gcc.exe, zig.exe)\0clang.exe;gcc.exe;zig.exe;*clang.exe;*gcc.exe\0All files\0*.*\0";
	if (!GetOpenFileNameW(&o)) return 0;
	wcscpy(out, buf); return 1;
}

static const wchar_t *KEYS[NF] = { L"rom", L"update", L"cc", L"dest" };
static void load_fields(void) {
	wchar_t v[MAX_PATH], t[MAX_PATH];
	for (int i = 0; i < NF; i++) { GetPrivateProfileStringW(L"setup", KEYS[i], L"", v, MAX_PATH, ini); SetWindowTextW(h_edit[i], v); }
	CheckDlgButton(hwnd, ID_KEEP, GetPrivateProfileIntW(L"setup", L"keep", 0, ini) ? BST_CHECKED : BST_UNCHECKED);
	GetPrivateProfileStringW(L"setup", L"lang", L"en", v, 8, ini);
	for (int i = 0; i < LANGS; i++) { SendMessageW(lang, CB_ADDSTRING, 0, (LPARAM)languages[i].name); if (!_wcsicmp(v, languages[i].code)) T = &languages[i]; }
	SendMessageW(lang, CB_SETCURSEL, T - languages, 0);
	full(L"recompiled\\00040000000D9000.dll", t);
	if (exists(t) && !GetWindowTextLengthW(h_edit[F_DEST])) {
		SetWindowTextW(h_edit[F_DEST], here);
		full(L"game\\update.cia", t);
		if (exists(t)) SetWindowTextW(h_edit[F_UPD], t);
	}
	if (!GetWindowTextLengthW(h_edit[F_ROM])) {
		const wchar_t *pats[] = { L"game\\*.3ds", L"game\\*.cci", L"game\\*.cxi", L"..\\*Dream Team*.cci", L"..\\*Dream Team*.3ds", L"*Dream Team*.cci", L"*Dream Team*.3ds", 0 };
		for (int i = 0; pats[i]; i++) {
			wchar_t pat[MAX_PATH]; full(pats[i], pat); WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
			if (h != INVALID_HANDLE_VALUE) { wchar_t *s = wcsrchr(pat, L'\\'); *s = 0; swprintf(t, MAX_PATH, L"%ls\\%ls", pat, fd.cFileName); FindClose(h); SetWindowTextW(h_edit[F_ROM], t); break; }
		}
	}
	if (!GetWindowTextLengthW(h_edit[F_DEST])) { full(L"..\\MarioLuigiDreamTeam2", t); SetWindowTextW(h_edit[F_DEST], t); }
}
static void save_fields(void) {
	wchar_t v[MAX_PATH];
	for (int i = 0; i < NF; i++) { get_text(i, v, MAX_PATH); WritePrivateProfileStringW(L"setup", KEYS[i], v, ini); }
	WritePrivateProfileStringW(L"setup", L"keep", IsDlgButtonChecked(hwnd, ID_KEEP) ? L"1" : L"0", ini);
	WritePrivateProfileStringW(L"setup", L"lang", T->code, ini);
}
static void enable_inputs(BOOL on) { for (int i = 0; i < NF; i++) { EnableWindow(h_edit[i], on); EnableWindow(h_browse[i], on); } EnableWindow(h_keep, on); EnableWindow(h_start, on); EnableWindow(lang, on); }

static void start(void) {
	get_text(F_UPD, a_upd, MAX_PATH); get_text(F_ROM, a_rom, MAX_PATH); get_text(F_CC, a_cc, MAX_PATH); get_text(F_DEST, a_dest, MAX_PATH); a_keep = IsDlgButtonChecked(hwnd, ID_KEEP) == BST_CHECKED;
	if (!*a_rom || !exists(a_rom)) { MessageBoxW(hwnd, T->need[F_ROM], T->title, MB_ICONWARNING); SetFocus(h_edit[F_ROM]); return; }
	if (*a_upd) {
		wchar_t u[MAX_PATH]; if (GetFullPathNameW(a_upd, MAX_PATH, u, NULL)) wcscpy(a_upd, u);
		if (!read_update(a_upd)) { MessageBoxW(hwnd, T->need[F_UPD], T->title, MB_ICONWARNING); SetFocus(h_edit[F_UPD]); return; }
	}
	if (!*a_dest) { MessageBoxW(hwnd, T->need[F_DEST], T->title, MB_ICONWARNING); SetFocus(h_edit[F_DEST]); return; }
	wchar_t d[MAX_PATH]; if (GetFullPathNameW(a_dest, MAX_PATH, d, NULL)) wcscpy(a_dest, d);
	size_t len = wcslen(a_dest);
	while (len > 3 && a_dest[len - 1] == L'\\') a_dest[--len] = 0;
	wchar_t original[MAX_PATH]; full(L"..\\MarioLuigiDreamTeam", original);
    if (_wcsicmp(a_dest, here) && (!_wcsicmp(a_dest, original) || (!_wcsnicmp(a_dest, original, wcslen(original)) && a_dest[wcslen(original)] == L'\\'))) {
        MessageBoxW(hwnd, L"Choose a separate folder for Zakuro Plus.", T->title, MB_ICONWARNING); return;
    }
    if (wcslen(a_dest) > MAX_PATH - 80) { MessageBoxW(hwnd, T->longpath, T->title, MB_ICONWARNING); return; }
	a_zig = 0;
	if (!*a_cc && !find_cc(d)) {   /* (no compiler here: Zig, downloaded for this install, when the player says yes) */
		if (MessageBoxW(hwnd, T->zig_q, T->title, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
		a_zig = 1;
	}
	save_fields();
	if (!job) {
		job = CreateJobObjectW(NULL, NULL);
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = { 0 }; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
	}
	running = 1; cancel = 0; finished_ok = 0; failed = 0; stage = 0;
	SetWindowTextW(h_log, L""); ShowWindow(h_open, SW_HIDE); enable_inputs(FALSE); refresh_status();
	HANDLE t = CreateThread(NULL, 0, worker, NULL, 0, NULL); if (t) CloseHandle(t);
}
static void open_dest(int play) {
	wchar_t v[MAX_PATH], p[MAX_PATH]; get_text(F_DEST, v, MAX_PATH);
	if (play) { swprintf(p, MAX_PATH, L"%ls\\MarioLuigiDreamTeam.exe", v); ShellExecuteW(hwnd, L"open", p, NULL, v, SW_SHOWNORMAL); }
	else ShellExecuteW(hwnd, L"open", v, NULL, NULL, SW_SHOWNORMAL);
}
static HWND mk(const wchar_t *cls, DWORD style, DWORD ex, int id) { return CreateWindowExW(ex, cls, L"", WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)id, hinst, NULL); }

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
	switch (msg) {
	case WM_CREATE:
		hwnd = h;
		surface = CreateSolidBrush(BG); consoleBg = CreateSolidBrush(PANEL);
		lang = mk(L"COMBOBOX", CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_TABSTOP | WS_VSCROLL, 0, ID_LANG);
		for (int i = 0; i < NF; i++) {
			h_label[i] = mk(L"STATIC", SS_LEFT | SS_NOPREFIX, 0, 0);
			h_edit[i] = mk(L"EDIT", ES_AUTOHSCROLL | WS_TABSTOP, 0, ID_EDIT + i);
			SendMessageW(h_edit[i], EM_SETLIMITTEXT, MAX_PATH - 1, 0);
			h_browse[i] = mk(L"BUTTON", BS_OWNERDRAW | WS_TABSTOP, 0, ID_BROWSE + i);
		}
		h_keep = mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, 0, ID_KEEP);
		copyBtn = mk(L"BUTTON", BS_OWNERDRAW | WS_TABSTOP, 0, ID_COPY);
		h_log = mk(L"EDIT", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, 0, ID_LOG);
		SendMessageW(h_log, EM_SETLIMITTEXT, 0, 0);
		h_status = mk(L"STATIC", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, 0);
		h_open = mk(L"BUTTON", BS_OWNERDRAW | WS_TABSTOP, 0, ID_OPEN); ShowWindow(h_open, SW_HIDE);
		h_start = mk(L"BUTTON", BS_OWNERDRAW | WS_TABSTOP, 0, ID_START);
		set_fonts(); load_fields(); apply_texts(); layout();
		return 0;
	case WM_DPICHANGED: {
		RECT *r = (RECT *)lp;
		dpi = fit_dpi(HIWORD(wp), MonitorFromRect(r, MONITOR_DEFAULTTONEAREST));
		RECT size = { 0, 0, S(WIDE), S(HIGH) };
		AdjustWindowRectExForDpi(&size, (DWORD)GetWindowLongW(h, GWL_STYLE), FALSE, 0, HIWORD(wp));
		SetWindowPos(h, NULL, r->left, r->top, size.right - size.left, size.bottom - size.top, SWP_NOZORDER | SWP_NOACTIVATE);
		set_fonts(); layout(); return 0;
	}
	case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); paint(dc); EndPaint(h, &ps); return 0; }
	case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(25); return TRUE;
	case WM_DRAWITEM: if (wp == ID_LANG) { draw_language((DRAWITEMSTRUCT *)lp); return TRUE; } draw_button((DRAWITEMSTRUCT *)lp); return TRUE;
	case WM_TIMER: if (wp == BUILD_TIMER) { show_progress(); return 0; } if (wp == 42) { KillTimer(h, 42); SetWindowTextW(copyBtn, T->copy); } return 0;
	case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT: case WM_CTLCOLORBTN: {
		HWND ctrl = (HWND)lp; HDC dc = (HDC)wp;
		if (ctrl == h_log) { SetBkColor(dc, PANEL); SetTextColor(dc, RGB(216, 231, 244)); return (LRESULT)consoleBg; }
		for (int i = 0; i < NF; i++) if (ctrl == h_edit[i]) { SetBkColor(dc, WHITE); SetTextColor(dc, INK); return (LRESULT)GetStockObject(WHITE_BRUSH); }
		if (ctrl == lang) break;
		SetBkColor(dc, BG); SetTextColor(dc, ctrl == h_status ? (failed ? RGB(175, 40, 63) : ACCENT) : INK);
		return (LRESULT)surface;
	}
	case WM_COMMAND: {
		int id = LOWORD(wp);
		if (id == ID_LANG && HIWORD(wp) == CBN_SELCHANGE) {
			int n = (int)SendMessageW(lang, CB_GETCURSEL, 0, 0);
			if (n >= 0 && n < LANGS) { T = &languages[n]; apply_texts(); WritePrivateProfileStringW(L"setup", L"lang", T->code, ini); }
			return 0;
		}
		if (id == ID_COPY) { copy_log(); return 0; }
		if (id >= ID_EDIT && id < ID_EDIT + NF && (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS)) InvalidateRect(h, NULL, FALSE);
		if (finished_ok && (id == ID_KEEP || (id >= ID_EDIT && id < ID_EDIT + NF && HIWORD(wp) == EN_CHANGE))) {
			finished_ok = 0; stage = 0; ShowWindow(h_open, SW_HIDE); refresh_status(); SetWindowTextW(h_start, T->start);
		}
		if (id >= ID_BROWSE && id < ID_BROWSE + NF) {
			int i = id - ID_BROWSE; wchar_t v[MAX_PATH]; get_text(i, v, MAX_PATH);
			if (i == F_DEST ? pick_folder(T->label[i], v) : pick_file(i, v)) {
				if (i == F_DEST) {   /* (a parent chosen: the game gets a folder of its own in it, unless it is one already) */
					wchar_t exe[MAX_PATH]; swprintf(exe, MAX_PATH, L"%ls\\MarioLuigiDreamTeam.exe", v); size_t n = wcslen(v);
					if (n + 21 >= MAX_PATH) { MessageBoxW(hwnd, T->longpath, T->title, MB_ICONWARNING); return 0; }
					if (!exists(exe) && (n < 21 || _wcsicmp(v + n - 21, L"\\MarioLuigiDreamTeam2"))) wcscat(v, v[n - 1] == L'\\' ? L"MarioLuigiDreamTeam2" : L"\\MarioLuigiDreamTeam2");
				}
				SetWindowTextW(h_edit[i], v);
			}
		} else if (id == ID_START) { if (finished_ok) open_dest(1); else if (!running) start(); }
		else if (id == ID_OPEN) open_dest(0);
		return 0;
	}
	case WM_BUILD_BEGIN:
        memset(&progress, 0, sizeof progress);
        progress.first = -1;
        progress.start = GetTickCount64();
        progress.running = 1;
        SetTimer(h, BUILD_TIMER, 1000, NULL);
        return 0;
    case WM_BUILD_END:
        build_output(L"", 1);
        KillTimer(h, BUILD_TIMER);
        progress.running = 0;
        return 0;
    case WM_APP_OUT: {
        wchar_t *w = (wchar_t *)lp;
        if (w) {
            if (wp) build_output(w, 0);
            else append(w);
            free(w);
        }
        return 0;
    }
	case WM_APP_STEP: stage = (int)wp + 1; refresh_status(); return 0;
	case WM_APP_DONE:
		running = 0; enable_inputs(TRUE);
		finished_ok = (int)wp; failed = !finished_ok;
		if (failed) MessageBeep(MB_ICONWARNING);
		ShowWindow(h_open, finished_ok ? SW_SHOW : SW_HIDE);
		SetWindowTextW(h_start, finished_ok ? T->play : T->start);
		refresh_status();
		return 0;
	case WM_CLOSE:
		if (running && MessageBoxW(h, T->quit_q, T->title, MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
		cancel = 1; if (job) CloseHandle(job);   /* (closing the job stops 3dsrecomp, curl and the compilers) */
		save_fields(); DestroyWindow(h); return 0;
	case WM_DESTROY: DeleteObject(surface); DeleteObject(consoleBg); PostQuitMessage(0); return 0;
	}
	return DefWindowProcW(h, msg, wp, lp);
}

int dream_team_setup(void) {
	HINSTANCE hi = GetModuleHandleW(NULL);
	hinst = hi;
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_STANDARD_CLASSES }; InitCommonControlsEx(&icc);
	GetModuleFileNameW(NULL, here, MAX_PATH); wchar_t *sl = wcsrchr(here, L'\\'); if (sl) *sl = 0;
	swprintf(ini, MAX_PATH, L"%ls\\MarioLuigiDreamTeam-Setup.ini", here);
	WNDCLASSW wc = { .lpfnWndProc = wndproc, .hInstance = hi, .hCursor = LoadCursor(NULL, IDC_ARROW), .hbrBackground = NULL,
	                 .lpszClassName = L"ZakuroGameSetup", .hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)) };
	RegisterClassW(&wc);
	dpi = fit_dpi(GetDpiForSystem(), MonitorFromPoint((POINT){ 0, 0 }, MONITOR_DEFAULTTOPRIMARY));
	RECT r = { 0, 0, S(WIDE), S(HIGH) }; DWORD st = WS_CLIPCHILDREN | WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	AdjustWindowRectExForDpi(&r, st, FALSE, 0, GetDpiForSystem());
	HWND w = CreateWindowExW(0, L"ZakuroGameSetup", T->title, st, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, hi, NULL);
	if (!w) { CoUninitialize(); return 1; }
	UINT wd = fit_dpi(GetDpiForWindow(w), MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST));
	if (wd != dpi) { dpi = wd; r = (RECT){ 0, 0, S(WIDE), S(HIGH) }; AdjustWindowRectExForDpi(&r, st, FALSE, 0, GetDpiForSystem()); SetWindowPos(w, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER); set_fonts(); layout(); }
	RECT wa, wr;
	if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0) && GetWindowRect(w, &wr))
		SetWindowPos(w, NULL, wa.left + (wa.right - wa.left - wr.right + wr.left) / 2, wa.top + (wa.bottom - wa.top - wr.bottom + wr.top) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
	ShowWindow(w, SW_SHOWNORMAL); UpdateWindow(w);
	MSG m;
	while (GetMessageW(&m, NULL, 0, 0)) { if (!IsDialogMessageW(w, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } }
	CoUninitialize();
	return 0;
}

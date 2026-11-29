/*
 * Windows-only unit test: no real keyboard input, sleep or message boxes.
 * Build from the repository root; see docs/wchar-regression.md.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#ifdef NDEBUG
#error This test requires active assertions.
#endif

typedef struct {
    UINT count;
    INPUT events[2];
} INPUT_CALL;

static INPUT_CALL calls[64];
static DWORD waits[64];
static int call_count, wait_count, dialog_count;
static int fail_at, fail_again_at;
static UINT fail_result;
static enum { REAL_CALENDAR, UNAVAILABLE_CALENDAR, UNKNOWN_ERA } calendar_mode;

static void reset_mock(void) {
    memset(calls, 0, sizeof(calls));
    memset(waits, 0, sizeof(waits));
    call_count = wait_count = dialog_count = 0;
    fail_at = fail_again_at = -1;
    fail_result = 0;
    calendar_mode = REAL_CALENDAR;
}

static UINT WINAPI mock_send_input(UINT count, LPINPUT events, int size) {
    assert(call_count < 64);
    assert(count == 1 || count == 2);
    assert(size == (int)sizeof(INPUT));
    int index = call_count++;
    calls[index].count = count;
    memcpy(calls[index].events, events, count * sizeof(INPUT));
    if (index == fail_at) return fail_result;
    if (index == fail_again_at) return 0;
    return count;
}

static VOID WINAPI mock_sleep(DWORD ms) {
    assert(wait_count < 64);
    waits[wait_count++] = ms;
}

static DWORD WINAPI mock_last_error(void) {
    return fail_at >= 0 ? ERROR_ACCESS_DENIED : GetLastError();
}

static int WINAPI mock_message_box(HWND hwnd, LPCSTR text, LPCSTR title, UINT type) {
    (void)hwnd;
    (void)title;
    (void)type;
    assert(text && *text);
    ++dialog_count;
    return IDOK;
}

static int WINAPI mock_gui_message_box(HWND hwnd, LPCWSTR text, LPCWSTR title, UINT type) {
    assert(hwnd && text && *text && title && *title);
    assert(type == (MB_OK | MB_ICONERROR));
    ++dialog_count;
    return IDOK;
}

static int WINAPI mock_date_format(LPCWSTR locale, DWORD flags, const SYSTEMTIME *date,
                                    LPCWSTR format, LPWSTR text, int capacity, LPCWSTR calendar) {
    if (calendar_mode == UNAVAILABLE_CALENDAR) return 0;
    if (calendar_mode == UNKNOWN_ERA && wcscmp(format,L"gg") == 0) {
        assert(capacity >= 3);
        memcpy(text,L"未来",sizeof(L"未来"));
        return 3;
    }
    return GetDateFormatEx(locale,flags,date,format,text,capacity,calendar);
}

#define SendInput mock_send_input
#define Sleep mock_sleep
#define GetLastError mock_last_error
#define MessageBoxA mock_message_box
#define MessageBoxW mock_gui_message_box
#define GetDateFormatEx mock_date_format
#define WinMain timestamp_win_main
#include "../get_time_sendinput_win_wchar.c"
#undef WinMain
#undef Sleep
#undef GetLastError

static void check_key(int index, WORD vk, DWORD flags) {
    assert(calls[index].count == 1);
    assert(calls[index].events[0].type == INPUT_KEYBOARD);
    assert(calls[index].events[0].ki.wVk == vk);
    assert(calls[index].events[0].ki.dwFlags == flags);
}

static void check_unicode(int index, wchar_t ch) {
    assert(calls[index].count == 2);
    assert(calls[index].events[0].type == INPUT_KEYBOARD);
    assert(calls[index].events[1].type == INPUT_KEYBOARD);
    assert(calls[index].events[0].ki.wVk == 0);
    assert(calls[index].events[1].ki.wVk == 0);
    assert(calls[index].events[0].ki.wScan == ch);
    assert(calls[index].events[1].ki.wScan == ch);
    assert(calls[index].events[0].ki.dwFlags == KEYEVENTF_UNICODE);
    assert(calls[index].events[1].ki.dwFlags == (KEYEVENTF_UNICODE | KEYEVENTF_KEYUP));
}

static void test_alt_tab(void) {
    reset_mock();
    assert(send_alt_tab());
    assert(call_count == 4 && wait_count == 3 && dialog_count == 0);
    check_key(0, VK_MENU, 0);
    check_key(1, VK_TAB, 0);
    check_key(2, VK_TAB, KEYEVENTF_KEYUP);
    check_key(3, VK_MENU, KEYEVENTF_KEYUP);
    for (int i = 0; i < 3; ++i) assert(waits[i] == 50);

    for (int i = 0; i < 4; ++i) {
        reset_mock();
        fail_at = i;
        assert(!send_alt_tab());
        assert(wait_count == i && dialog_count == 1);
        assert(call_count == i + 1 + (i > 0) + (i == 2));
        if (i == 2) check_key(i + 1, VK_TAB, KEYEVENTF_KEYUP);
        if (i > 0) check_key(call_count - 1, VK_MENU, KEYEVENTF_KEYUP);
    }

    reset_mock();
    fail_at = 2;
    fail_again_at = 3;
    assert(!send_alt_tab());
    assert(call_count == 5 && dialog_count == 1);
    check_key(4, VK_MENU, KEYEVENTF_KEYUP);
}

static void test_unicode(void) {
    const wchar_t *stamp = L"2026/11/29(日) 12:34:56";
    reset_mock();
    assert(send_wide_string_as_unicode_input(stamp));
    assert(call_count == 22 && wait_count == 22 && dialog_count == 0);
    for (int i = 0; i < 22; ++i) {
        check_unicode(i, stamp[i]);
        assert(waits[i] == 1);
    }

    reset_mock();
    fail_at = 1;
    assert(!send_wide_string_as_unicode_input(stamp));
    assert(call_count == 2 && wait_count == 1 && dialog_count == 1);

    for (int cleanup_failure = 0; cleanup_failure <= 1; ++cleanup_failure) {
        reset_mock();
        fail_at = 1;
        fail_result = 1;
        if (cleanup_failure) fail_again_at = 2;
        assert(!send_wide_string_as_unicode_input(stamp));
        assert(call_count == 3 && wait_count == 1 && dialog_count == 1);
        assert(calls[2].count == 1);
        assert(calls[2].events[0].ki.wScan == stamp[1]);
        assert(calls[2].events[0].ki.dwFlags == (KEYEVENTF_UNICODE | KEYEVENTF_KEYUP));
    }
}

static void test_entry_point(void) {
    reset_mock();
    assert(run_timestamp(&default_settings) == 0);
    assert(call_count == 26 && wait_count == 27 && dialog_count == 0);
    assert(waits[0] == 100 && waits[4] == 500);
    for (int i = 1; i <= 3; ++i) assert(waits[i] == 50);
    for (int i = 5; i < 27; ++i) assert(waits[i] == 1);
    for (int i = 4; i < 26; ++i) assert(calls[i].count == 2);

    reset_mock();
    fail_at = 0;
    assert(run_timestamp(&default_settings) == 1);
    assert(call_count == 1 && wait_count == 1 && dialog_count == 1);

    reset_mock();
    fail_at = 4;
    assert(run_timestamp(&default_settings) == 1);
    assert(call_count == 5 && wait_count == 5 && dialog_count == 1);

    SETTINGS s = default_settings;
    s.v[CALENDAR] = 3;
    for (int mode = UNAVAILABLE_CALENDAR; mode <= UNKNOWN_ERA; ++mode) {
        reset_mock();
        calendar_mode = mode;
        assert(run_timestamp(&s) == 1);
        assert(call_count == 0 && wait_count == 0 && dialog_count == 1);
    }
    reset_mock();
}


static void test_settings_codec(void) {
    unsigned char data[CONFIG_SIZE], bad[CONFIG_SIZE+1];
    SETTINGS out = {{0}};
    assert(encode_settings(&default_settings,data));
    assert(memcmp(data,"1:001000100\n",CONFIG_SIZE) == 0);
    assert(decode_settings(data,CONFIG_SIZE,&out));
    assert(memcmp(&out,&default_settings,sizeof(out)) == 0);
    for (size_t n = 0; n < CONFIG_SIZE; ++n) assert(!decode_settings(data,n,&out));
    memcpy(bad,data,CONFIG_SIZE); bad[CONFIG_SIZE] = '0';
    assert(!decode_settings(bad,sizeof(bad),&out));
    for (size_t i = 0; i < CONFIG_SIZE; ++i) {
        for (unsigned c = 0; c <= 255; ++c) {
            memcpy(bad,data,CONFIG_SIZE); bad[i] = (unsigned char)c;
            BOOL expected = i == 0 ? c == '1' : i == 1 ? c == ':' :
                i == CONFIG_SIZE-1 ? c == '\n' : c >= '0' && c <= (unsigned)('0'+max_choice[i-2]);
            assert(decode_settings(bad,CONFIG_SIZE,&out) == expected);
        }
    }
    SETTINGS invalid = default_settings;
    invalid.v[DATE_STYLE] = DATE_NONE; invalid.v[CLOCK_STYLE] = CLOCK_NONE;
    assert(!encode_settings(&invalid,data));
    reset_mock();
    assert(run_timestamp(&invalid) == 1 && call_count == 0 && wait_count == 0 && dialog_count == 1);
    reset_mock();
    assert(timestamp_win_main(NULL,NULL,"--unexpected",0) == 1);
    assert(call_count == 0 && wait_count == 0 && dialog_count == 1);
    /* Exercise arbitrary buffers as well as mutations deep inside valid records. */
    unsigned long seed = 1;
    unsigned char fuzz[257];
    for (int trial = 0; trial < 10000; ++trial) {
        seed = (seed * 1664525UL + 1013904223UL) & 0xffffffffUL;
        size_t n = trial % 2 ? CONFIG_SIZE : seed % (sizeof(fuzz) + 1);
        for (size_t i = 0; i < n; ++i) {
            seed = (seed * 1664525UL + 1013904223UL) & 0xffffffffUL;
            fuzz[i] = (unsigned char)(seed >> 24);
        }
        if (decode_settings(fuzz,n,&out)) {
            assert(valid_settings(&out) && encode_settings(&out,data));
            assert(n == CONFIG_SIZE && memcmp(data,fuzz,n) == 0);
        }
        memcpy(fuzz,"1:001000100\n",CONFIG_SIZE);
        size_t index = (seed >> 16) % CONFIG_SIZE;
        fuzz[index] = (unsigned char)(seed >> 24);
        BOOL valid = index == 0 ? fuzz[index] == '1' : index == 1 ? fuzz[index] == ':' :
            index == CONFIG_SIZE-1 ? fuzz[index] == '\n' :
            fuzz[index] >= '0' && fuzz[index] <= '0' + max_choice[index-2];
        SETTINGS before = out;
        assert(decode_settings(fuzz,CONFIG_SIZE,&out) == valid);
        if (valid) {
            assert(encode_settings(&out,data) && memcmp(data,fuzz,CONFIG_SIZE) == 0);
        } else {
            assert(memcmp(&before,&out,sizeof(out)) == 0);
        }
    }
}
static void test_settings_file(void) {
    wchar_t dir[MAX_PATH], file[MAX_PATH];
    unsigned char data[CONFIG_SIZE+1];
    SETTINGS out;
    DWORD n = GetTempPathW(MAX_PATH,dir), written;
    assert(n && n < MAX_PATH);
    assert(GetTempFileNameW(dir,L"tst",0,file));
    reset_mock();
    assert(read_settings(file,&out) == -1); /* empty */
    assert(run_from_settings(NULL,FALSE,file) == 1);
    assert(call_count == 0 && wait_count == 0 && dialog_count == 1);
    assert(encode_settings(&default_settings,data));
    for (int pass = 0; pass < 2; ++pass) {
        HANDLE h = CreateFileW(file,GENERIC_WRITE,0,NULL,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
        assert(h != INVALID_HANDLE_VALUE);
        data[CONFIG_SIZE] = 'X';
        assert(WriteFile(h,data,CONFIG_SIZE+pass,&written,NULL) && written == CONFIG_SIZE+(DWORD)pass);
        assert(CloseHandle(h));
        assert(read_settings(file,&out) == (pass ? -1 : 1));
    }
    reset_mock();
    assert(run_from_settings(NULL,FALSE,file) == 1);
    assert(call_count == 0 && wait_count == 0 && dialog_count == 1);
    HANDLE locked = CreateFileW(file,GENERIC_READ,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(locked != INVALID_HANDLE_VALUE);
    assert(read_settings(file,&out) == -1);
    reset_mock();
    assert(run_from_settings(NULL,FALSE,file) == 1);
    assert(call_count == 0 && wait_count == 0 && dialog_count == 1);
    assert(CloseHandle(locked));
    assert(DeleteFileW(file));
    assert(read_settings(file,&out) == 0);
    assert(memcmp(&out,&default_settings,sizeof(out)) == 0);

    /* Verify a file symlink is rejected on hosts allowing unprivileged creation. */
    wchar_t target[MAX_PATH];
    assert(GetTempFileNameW(dir,L"tst",0,target));
    HANDLE h = CreateFileW(target,GENERIC_WRITE,0,NULL,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(h != INVALID_HANDLE_VALUE);
    assert(WriteFile(h,data,CONFIG_SIZE,&written,NULL) && written == CONFIG_SIZE && CloseHandle(h));
    assert(read_settings(target,&out) == 1);
    if (CreateSymbolicLinkW(file,target,0x2 /* SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE */)) {
        reset_mock();
        assert(run_from_settings(NULL,FALSE,file) == 1);
        assert(call_count == 0 && wait_count == 0 && dialog_count == 1);
        assert(!save_settings(file,&default_settings));
        assert(DeleteFileW(file));
        puts("PASS: configuration symlink rejected for read and save");
    } else {
        DWORD error = GetLastError();
        assert(error == ERROR_PRIVILEGE_NOT_HELD || error == ERROR_INVALID_PARAMETER ||
            error == ERROR_ACCESS_DENIED || error == ERROR_NOT_SUPPORTED);
        printf("SKIP: unprivileged configuration symlink creation unavailable (%lu)\n",(unsigned long)error);
    }
    assert(DeleteFileW(target));
}
static void expect_stamp(const SETTINGS *s,const SYSTEMTIME *t,const wchar_t *expected) {
    wchar_t buf[WIDE_BUFFER_SIZE];
    assert(format_stamp(s,t,buf,WIDE_BUFFER_SIZE));
    if (wcscmp(buf,expected) != 0) {
        fwprintf(stderr,L"Expected: %ls, got: %ls\n",expected,buf);
        assert(0);
    }
    size_t n = wcslen(expected);
    buf[n] = L'!';
    assert(!format_stamp(s,t,buf,n));
    assert(buf[n] == L'!');
    assert(format_stamp(s,t,buf,n+1));
}
static void test_formats(void) {
    const SYSTEMTIME sample = {2026,1,1,5,9,4,7,0};
    SETTINGS s = default_settings;
    expect_stamp(&s,&sample,L"2026/01/05(月) 09:04:07");
    s.v[DATE_PAD]=0; s.v[CLOCK_PAD]=0;
    expect_stamp(&s,&sample,L"2026/1/5(月) 9:4:7");
    s = default_settings; s.v[CALENDAR]=1; s.v[WEEKDAY]=1;
    expect_stamp(&s,&sample,L"26/01/05(Mon) 09:04:07");
    s = default_settings; s.v[DATE_STYLE]=4; s.v[WEEKDAY]=3;
    s.v[CLOCK_STYLE]=2; s.v[DATE_TIME_JOIN]=1;
    expect_stamp(&s,&sample,L"20260105_090407");
    s = default_settings; s.v[CALENDAR]=2; s.v[DATE_STYLE]=3;
    s.v[DATE_PAD]=0; s.v[WEEKDAY]=3; s.v[CLOCK_STYLE]=CLOCK_NONE;
    expect_stamp(&s,&sample,L"令和8年1月5日");
    const SYSTEMTIME heisei = {2019,4,2,30,0,0,0,0};
    const SYSTEMTIME reiwa = {2019,5,3,1,0,0,0,0};
    s.v[FIRST_YEAR]=1;
    expect_stamp(&s,&heisei,L"平成31年4月30日");
    expect_stamp(&s,&reiwa,L"令和元年5月1日");
    s.v[FIRST_YEAR]=0; s.v[ERA_PAD]=1;
    expect_stamp(&s,&reiwa,L"令和01年5月1日");
    s.v[CALENDAR]=3; s.v[DATE_STYLE]=2; s.v[DATE_PAD]=1;
    expect_stamp(&s,&sample,L"R08.01.05");
    s = default_settings; s.v[DATE_STYLE]=DATE_NONE;
    expect_stamp(&s,&sample,L"09:04:07");
    const SYSTEMTIME leap = {2024,2,4,29,23,59,59,0};
    const SYSTEMTIME year_end = {2026,12,4,31,23,59,59,0};
    const SYSTEMTIME year_start = {2027,1,5,1,0,0,0,0};
    expect_stamp(&default_settings,&leap,L"2024/02/29(木) 23:59:59");
    expect_stamp(&default_settings,&year_end,L"2026/12/31(木) 23:59:59");
    expect_stamp(&default_settings,&year_start,L"2027/01/01(金) 00:00:00");
    SYSTEMTIME bad = sample; bad.wMonth=13;
    wchar_t buf[WIDE_BUFFER_SIZE];
    assert(!format_stamp(&default_settings,&bad,buf,WIDE_BUFFER_SIZE));
    assert(!format_stamp(&default_settings,&sample,buf,0));
    /* Enumerate the complete setting space and verify codec/output bounds. */
    memset(&s,0,sizeof(s));
    unsigned count = 0;
    for (;;) {
        if (valid_settings(&s)) {
            unsigned char bytes[CONFIG_SIZE];
            SETTINGS out;
            assert(encode_settings(&s,bytes));
            assert(decode_settings(bytes,sizeof(bytes),&out));
            assert(memcmp(&s,&out,sizeof(s)) == 0);
            assert(format_stamp(&s,&sample,buf,WIDE_BUFFER_SIZE));
            size_t n = wcslen(buf);
            assert(n > 0 && n < WIDE_BUFFER_SIZE);
            for (size_t i = 0; i < n; ++i) {
                wchar_t c=buf[i];
                assert((c >= L'0' && c <= L'9') || (c >= L'A' && c <= L'Z') ||
                    (c >= L'a' && c <= L'z') || (c >= 0x3400 && c <= 0x9fff) ||
                    wcschr(L"/-.:()_ ",c) != NULL);
            }
            ++count;
        }
        int i=0;
        while (i < FIELD_COUNT && s.v[i] == max_choice[i]) s.v[i++]=0;
        if (i == FIELD_COUNT) break;
        ++s.v[i];
    }
    assert(count == 29696);
}

static unsigned gui_stage;
static int gui_exit_key;
static BOOL gui_finished;
static wchar_t settings_file[MAX_PATH], temp_file[MAX_PATH];
static wchar_t initial_preview[WIDE_BUFFER_SIZE];

static void choose(HWND window, int field, int value) {
    HWND combo = GetDlgItem(window,ID_CHOICE+field);
    assert(SendMessageW(combo,CB_SETCURSEL,value,0) == value);
    SendMessageW(window,WM_COMMAND,MAKEWPARAM(ID_CHOICE+field,CBN_SELCHANGE),(LPARAM)combo);
}

static VOID CALLBACK drive_gui(HWND unused, UINT msg, UINT_PTR timer, DWORD now) {
    (void)unused; (void)msg; (void)timer; (void)now;
    HWND window = GetActiveWindow();
    DWORD pid = 0;
    assert(window && GetWindowThreadProcessId(window,&pid) && pid == GetCurrentProcessId());
    GUI *g = (GUI *)GetWindowLongPtrW(window,GWLP_USERDATA);
    HWND combo = GetDlgItem(window,ID_CHOICE+CALENDAR);
    HWND save = GetDlgItem(window,ID_SAVE);
    assert(g && combo && save);
    if (gui_stage == 0) {
        wchar_t sample[WIDE_BUFFER_SIZE];
        assert(GetWindowTextW(g->preview,initial_preview,WIDE_BUFFER_SIZE));
        assert(GetWindowTextW(g->sample,sample,WIDE_BUFFER_SIZE));
        const wchar_t *expected = gui_exit_key == VK_RETURN ?
            L"2026/01/05(月) 09:04:07" : L"R8/01/05(月) 09:04:07";
        assert(wcscmp(sample,expected) == 0);
        if (gui_exit_key == VK_RETURN) {
            assert(GetFocus() == combo);
            assert(PostMessageW(combo,WM_KEYDOWN,VK_TAB,0));
        } else {
            SendMessageW(GetDlgItem(window,ID_RESET),BM_CLICK,0,0);
            assert(GetWindowTextW(g->sample,sample,WIDE_BUFFER_SIZE));
            assert(wcscmp(sample,L"2026/01/05(月) 09:04:07") == 0);
            gui_finished = TRUE;
            assert(PostMessageW(combo,WM_KEYDOWN,VK_ESCAPE,0));
        }
    } else if (gui_stage == 1) {
        assert(GetFocus() == GetDlgItem(window,ID_CHOICE+DATE_STYLE));
        choose(window,DATE_STYLE,DATE_NONE);
        choose(window,CLOCK_STYLE,CLOCK_NONE);
        assert(!IsWindowEnabled(save));
        choose(window,DATE_STYLE,0);
        choose(window,CLOCK_STYLE,0);
        choose(window,CALENDAR,3);
        wchar_t sample[WIDE_BUFFER_SIZE];
        assert(GetWindowTextW(g->sample,sample,WIDE_BUFFER_SIZE));
        assert(wcscmp(sample,L"R8/01/05(月) 09:04:07") == 0);
        assert(IsWindowEnabled(save));
        assert(GetWindowTextW(g->preview,initial_preview,WIDE_BUFFER_SIZE));
    } else if (gui_stage < 40) {
        wchar_t preview[WIDE_BUFFER_SIZE];
        assert(GetWindowTextW(g->preview,preview,WIDE_BUFFER_SIZE));
        if (wcscmp(initial_preview,preview) != 0) {
            /* A failed replacement leaves the existing file and window intact. */
            SendMessageW(save,BM_CLICK,0,0);
            assert(IsWindow(window) && dialog_count == 1);
            SETTINGS actual;
            assert(read_settings(settings_file,&actual) == 1);
            assert(memcmp(&actual,&default_settings,sizeof(actual)) == 0);
            assert(SetFileAttributesW(settings_file,FILE_ATTRIBUTE_NORMAL));
            /* A reader denying delete must block replacement without losing data. */
            HANDLE old_settings = CreateFileW(settings_file,GENERIC_READ,FILE_SHARE_READ,
                NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
            assert(old_settings != INVALID_HANDLE_VALUE);
            SETTINGS desired = default_settings;
            desired.v[CALENDAR] = 3;
            assert(!save_settings(settings_file,&desired));
            unsigned char bytes[CONFIG_SIZE];
            DWORD read;
            assert(ReadFile(old_settings,bytes,sizeof(bytes),&read,NULL) && read == sizeof(bytes));
            assert(memcmp(bytes,"1:001000100\n",sizeof(bytes)) == 0 && CloseHandle(old_settings));
            SetFocus(combo);
            gui_finished = TRUE;
            assert(PostMessageW(combo,WM_KEYDOWN,VK_RETURN,0));
            gui_stage = 39;
        }
    } else {
        fputs("FAIL: GUI timer or keyboard command did not complete\n",stderr);
        assert(0);
    }
    ++gui_stage;
}

static void test_gui(void) {
    /* Use a new, dedicated test executable directory to protect real preferences. */
    assert(settings_path(settings_file,L"timestamp.cfg"));
    assert(settings_path(temp_file,L"timestamp.cfg.tmp"));
    assert(GetFileAttributesW(settings_file) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND);
    assert(GetFileAttributesW(temp_file) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND);
    assert(save_settings(settings_file,&default_settings));
    assert(SetFileAttributesW(settings_file,FILE_ATTRIBUTE_READONLY));
    HANDLE marker = CreateFileW(temp_file,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(marker != INVALID_HANDLE_VALUE && CloseHandle(marker));
    HINSTANCE instance = GetModuleHandleW(NULL);
    for (int i = 0; i < 2; ++i) {
        reset_mock();
        gui_stage = 0;
        gui_finished = FALSE;
        gui_exit_key = i == 0 ? VK_RETURN : VK_ESCAPE;
        UINT_PTR timer = SetTimer(NULL,0,100,drive_gui);
        assert(timer);
        assert(timestamp_win_main(instance,NULL,"--settings",SW_SHOW) == 0);
        assert(KillTimer(NULL,timer));
        assert(UnregisterClassW(L"TimestampSettings",instance));
        assert(gui_finished && call_count == 0 && wait_count == 0);
        assert(dialog_count == (i == 0 ? 1 : 0));
        SETTINGS actual, expected = default_settings;
        expected.v[CALENDAR] = 3;
        assert(read_settings(settings_file,&actual) == 1 && memcmp(&actual,&expected,sizeof(actual)) == 0);
    }
    marker = CreateFileW(temp_file,GENERIC_READ,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    BY_HANDLE_FILE_INFORMATION info;
    assert(marker != INVALID_HANDLE_VALUE && GetFileInformationByHandle(marker,&info));
    assert(info.nFileSizeLow == 0 && CloseHandle(marker) && DeleteFileW(temp_file));
    WIN32_FIND_DATAW entry;
    wchar_t glob[MAX_PATH];
    assert(swprintf_s(glob,MAX_PATH,L"%ls.*.tmp",settings_file) > 0);
    assert(FindFirstFileW(glob,&entry) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
    reset_mock();
    assert(timestamp_win_main(instance,NULL,"",SW_HIDE) == 0);
    assert(call_count > 5 && dialog_count == 0 && GetActiveWindow() == NULL);
    check_key(0,VK_MENU,0);
    check_unicode(4,L'R'); /* Calendar selection persisted by the GUI above. */
    assert(DeleteFileW(settings_file));
    puts("PASS: native GUI, timer, keyboard, failed save, atomic replacement, reload, cancel and configured input");
}

int main(int argc, char **argv) {
    test_alt_tab();
    test_unicode();
    test_entry_point();
    test_settings_codec();
    test_settings_file();
    test_formats();
    puts("PASS: settings codec, file bounds, 20000 fuzz cases, 29696 valid combinations and date boundaries");
    puts("PASS: input sequence, waits, failure and cleanup paths");
    if (argc == 2 && strcmp(argv[1],"--gui") == 0) test_gui();
    return 0;
}

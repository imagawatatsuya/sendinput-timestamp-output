/*
 * Windows-only unit test: no real keyboard input, sleep or message boxes.
 * Build from the repository root; see docs/wchar-regression.md.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

typedef struct {
    UINT count;
    INPUT events[2];
} INPUT_CALL;

static INPUT_CALL calls[64];
static DWORD waits[64];
static int call_count, wait_count, dialog_count;
static int fail_at, fail_again_at;
static UINT fail_result;

static void reset_mock(void) {
    memset(calls, 0, sizeof(calls));
    memset(waits, 0, sizeof(waits));
    call_count = wait_count = dialog_count = 0;
    fail_at = fail_again_at = -1;
    fail_result = 0;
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

#define SendInput mock_send_input
#define Sleep mock_sleep
#define GetLastError mock_last_error
#define MessageBoxA mock_message_box
#define WinMain timestamp_win_main
#include "../get_time_sendinput_win_wchar.c"
#undef WinMain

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
    /* Deterministic malformed-data fuzzing, with lengths up to 257. */
    unsigned long seed = 1;
    unsigned char fuzz[257];
    for (int trial = 0; trial < 10000; ++trial) {
        seed = (seed * 1664525UL + 1013904223UL) & 0xffffffffUL;
        size_t n = seed % sizeof(fuzz) + 1;
        for (size_t i = 0; i < n; ++i) {
            seed = (seed * 1664525UL + 1013904223UL) & 0xffffffffUL;
            fuzz[i] = (unsigned char)(seed >> 24);
        }
        if (decode_settings(fuzz,n,&out)) {
            assert(valid_settings(&out) && encode_settings(&out,data));
            assert(n == CONFIG_SIZE && memcmp(data,fuzz,n) == 0);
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
    assert(DeleteFileW(file));
    assert(read_settings(file,&out) == 0);
    assert(memcmp(&out,&default_settings,sizeof(out)) == 0);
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

int main(void) {
    test_alt_tab();
    test_unicode();
    test_entry_point();
    test_settings_codec();
    test_settings_file();
    test_formats();
    puts("PASS: settings codec, file bounds, 10000 fuzz cases, 29696 valid combinations and date boundaries");
    puts("PASS: input sequence, waits, failure and cleanup paths");
    return 0;
}

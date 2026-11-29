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
    return ERROR_ACCESS_DENIED;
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
    assert(timestamp_win_main(NULL, NULL, NULL, 0) == 0);
    assert(call_count == 26 && wait_count == 27 && dialog_count == 0);
    assert(waits[0] == 100 && waits[4] == 500);
    for (int i = 1; i <= 3; ++i) assert(waits[i] == 50);
    for (int i = 5; i < 27; ++i) assert(waits[i] == 1);
    for (int i = 4; i < 26; ++i) assert(calls[i].count == 2);

    reset_mock();
    fail_at = 0;
    assert(timestamp_win_main(NULL, NULL, NULL, 0) == 1);
    assert(call_count == 1 && wait_count == 1 && dialog_count == 1);

    reset_mock();
    fail_at = 4;
    assert(timestamp_win_main(NULL, NULL, NULL, 0) == 1);
    assert(call_count == 5 && wait_count == 5 && dialog_count == 1);
}

int main(void) {
    test_alt_tab();
    test_unicode();
    test_entry_point();
    puts("PASS: input sequence, waits, failure and cleanup paths");
    return 0;
}

// get_time_sendinput_win_wchar.c (ワイド文字曜日・フォーマット版, 先にAlt+Tab)
// ソースファイルは UTF-8 で保存する。

#include <stdio.h>  // snprintf (エラーメッセージ用), swprintf_s (時刻フォーマット用)
#include <string.h> // memset
#include <time.h>
#include <windows.h>
#include <wchar.h>  // wchar_t, swprintf_s など

// --- 定数 ---
#define WIDE_BUFFER_SIZE 256 // ワイド文字バッファサイズ
// 実運用での入力の確実性を優先した待機値。実機での回帰検証なしに短縮しない。
#define INPUT_WAIT_MS 1
#define STARTUP_WAIT_MS 100
#define ALT_TAB_WAIT_MS 50
#define POST_ALT_TAB_WAIT_MS 500

// --- グローバル変数 ---
// ★ ワイド文字列で曜日を定義 ★
const wchar_t* wday_jp_w[] = {L"日", L"月", L"火", L"水", L"木", L"金", L"土"};

// --- プロトタイプ宣言 ---
BOOL send_wide_string_as_unicode_input(const wchar_t* wstr); // ワイド文字列を受け取る関数
void show_error_message(const char* message); // エラーメッセージは char* のまま
BOOL send_alt_tab(void);

/* Settings are a versioned ASCII record, never executable format strings.
 * The file has exactly 12 bytes: "1:" + 9 choice digits + LF.
 */
enum { CALENDAR, DATE_STYLE, DATE_PAD, ERA_PAD, WEEKDAY, CLOCK_STYLE,
       CLOCK_PAD, DATE_TIME_JOIN, FIRST_YEAR, FIELD_COUNT };
enum { DATE_NONE = 5, CLOCK_NONE = 4, CONFIG_SIZE = FIELD_COUNT + 3 };
typedef struct { unsigned char v[FIELD_COUNT]; } SETTINGS;
static const SETTINGS default_settings = {{0,0,1,0,0,0,1,0,0}};
static const unsigned char max_choice[FIELD_COUNT] = {3,5,1,1,3,4,1,3,1};

static BOOL valid_settings(const SETTINGS *s) {
    if (!s) return FALSE;
    for (int i = 0; i < FIELD_COUNT; ++i)
        if (s->v[i] > max_choice[i]) return FALSE;
    return s->v[DATE_STYLE] != DATE_NONE || s->v[CLOCK_STYLE] != CLOCK_NONE;
}

static BOOL decode_settings(const unsigned char *data, size_t size, SETTINGS *out) {
    SETTINGS s;
    if (!data || !out || size != CONFIG_SIZE || data[0] != '1' ||
        data[1] != ':' || data[CONFIG_SIZE-1] != '\n') return FALSE;
    for (int i = 0; i < FIELD_COUNT; ++i) {
        if (data[i+2] < '0' || data[i+2] > '0' + max_choice[i]) return FALSE;
        s.v[i] = (unsigned char)(data[i+2] - '0');
    }
    if (!valid_settings(&s)) return FALSE;
    *out = s;
    return TRUE;
}

static BOOL encode_settings(const SETTINGS *s, unsigned char data[CONFIG_SIZE]) {
    if (!valid_settings(s)) return FALSE;
    data[0] = '1'; data[1] = ':';
    for (int i = 0; i < FIELD_COUNT; ++i) data[i+2] = (unsigned char)('0' + s->v[i]);
    data[CONFIG_SIZE-1] = '\n';
    return TRUE;
}

/* Portable settings beside the executable, never relative to the working directory. */
static BOOL settings_path(wchar_t path[MAX_PATH], const wchar_t *name) {
    DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!n || n >= MAX_PATH || n < 3 || path[1] != L':' || path[2] != L'\\') return FALSE;
    wchar_t root[4] = {path[0],L':',L'\\',L'\0'};
    UINT drive = GetDriveTypeW(root);
    if (drive != DRIVE_FIXED && drive != DRIVE_REMOVABLE && drive != DRIVE_RAMDISK) return FALSE;
    wchar_t *slash = wcsrchr(path, L'\\');
    if (!slash) return FALSE;
    size_t prefix = (size_t)(slash - path) + 1, len = wcslen(name);
    if (prefix + len >= MAX_PATH) return FALSE;
    memcpy(path + prefix, name, (len + 1) * sizeof(wchar_t));
    return TRUE;
}

static BOOL regular_file(HANDLE h) {
    BY_HANDLE_FILE_INFORMATION info;
    return GetFileType(h) == FILE_TYPE_DISK &&
        GetFileInformationByHandle(h, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE));
}

/* 0 = absent (defaults), 1 = valid, -1 = malformed or unreadable. */
static int read_settings(const wchar_t *path, SETTINGS *out) {
    unsigned char bytes[CONFIG_SIZE+1];
    DWORD n = 0;
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
        NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND) return -1;
        *out = default_settings;
        return 0;
    }
    BOOL ok = regular_file(h) && ReadFile(h, bytes, sizeof(bytes), &n, NULL);
    if (!CloseHandle(h)) ok = FALSE;
    return ok && decode_settings(bytes, n, out) ? 1 : -1;
}

static BOOL save_settings(const wchar_t *path, const SETTINGS *s) {
    unsigned char bytes[CONFIG_SIZE];
    wchar_t temp[MAX_PATH];
    DWORD n = 0, attr;
    if (!encode_settings(s, bytes) ||
        wcslen(path) + ARRAYSIZE(L".00000000.00000000.00.tmp") > ARRAYSIZE(temp)) return FALSE;
    attr = GetFileAttributesW(path);
    if (attr == INVALID_FILE_ATTRIBUTES) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND) return FALSE;
    } else if (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)) {
        return FALSE;
    }
    /* Each writer gets a sibling file. A stale file or another writer cannot
       block saves at a single fixed name. CREATE_NEW protects existing files. */
    unsigned long pid = GetCurrentProcessId(), tick = GetTickCount();
    HANDLE h = INVALID_HANDLE_VALUE;
    for (unsigned attempt = 0; attempt < 16; ++attempt) {
        if (swprintf_s(temp, MAX_PATH, L"%ls.%08lX.%08lX.%02X.tmp", path, pid, tick, attempt) < 0)
            return FALSE;
        h = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
        if (h != INVALID_HANDLE_VALUE || GetLastError() != ERROR_FILE_EXISTS) break;
    }
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    BOOL ok = WriteFile(h, bytes, sizeof(bytes), &n, NULL) &&
        n == sizeof(bytes) && FlushFileBuffers(h);
    if (!CloseHandle(h)) ok = FALSE;
    if (ok && MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return TRUE;
    DeleteFileW(temp);
    return FALSE;
}

typedef struct { wchar_t *p; size_t left; } OUTPUT;
static BOOL append_text(OUTPUT *o, const wchar_t *text) {
    size_t n = wcslen(text);
    if (n >= o->left) return FALSE;
    memcpy(o->p, text, (n+1)*sizeof(wchar_t));
    o->p += n; o->left -= n;
    return TRUE;
}
static BOOL append_number(OUTPUT *o, unsigned value, unsigned width) {
    wchar_t digits[11], *p = digits + 10;
    *p = L'\0';
    do {
        if (p == digits) return FALSE;
        *--p = (wchar_t)(L'0' + value % 10);
        value /= 10;
        if (width) --width;
    } while (value || width);
    return append_text(o, p);
}

/* Get the era from Windows, not from a hard-coded era start date. */
static BOOL era_year(OUTPUT *o, const SETTINGS *s, const SYSTEMTIME *t) {
    wchar_t era[32], year[16];
    unsigned y = 0;
    if (!GetDateFormatEx(L"ja-JP", DATE_USE_ALT_CALENDAR, t, L"gg", era, 32, NULL) ||
        !GetDateFormatEx(L"ja-JP", DATE_USE_ALT_CALENDAR, t, L"yyyy", year, 16, NULL)) return FALSE;
    if (!era[0]) return FALSE;
    for (const wchar_t *p = era; *p; ++p)
        if (*p < 0x3400 || *p > 0x9fff) return FALSE;
    if (wcscmp(year, L"元") == 0 || wcscmp(year, L"元年") == 0) y = 1;
    else {
        for (const wchar_t *p = year; *p; ++p) {
            if (*p < L'0' || *p > L'9' || y > 999) return FALSE;
            y = y*10 + (unsigned)(*p - L'0');
        }
    }
    if (!y || y >= t->wYear) return FALSE;
    if (s->v[CALENDAR] == 3) {
        static const wchar_t *const names[] = {L"令和",L"平成",L"昭和",L"大正",L"明治"};
        static const wchar_t *const letters[] = {L"R",L"H",L"S",L"T",L"M"};
        int i;
        for (i = 0; i < 5; ++i) if (wcscmp(era,names[i]) == 0) break;
        /* Unknown future abbreviation: reject, do not invent it. */
        if (i == 5 || !append_text(o,letters[i])) return FALSE;
    } else if (!append_text(o,era)) return FALSE;
    if (s->v[CALENDAR] == 2 && s->v[FIRST_YEAR] && y == 1) return append_text(o,L"元");
    return append_number(o,y,s->v[ERA_PAD] ? 2 : 1);
}

static BOOL format_stamp(const SETTINGS *s, const SYSTEMTIME *t, wchar_t *buf, size_t cap) {
    static const wchar_t *const separators[] = {L"/",L"-",L".",L"",L""};
    static const wchar_t *const en[] = {L"Sun",L"Mon",L"Tue",L"Wed",L"Thu",L"Fri",L"Sat"};
    static const wchar_t *const lower[] = {L"sun",L"mon",L"tue",L"wed",L"thu",L"fri",L"sat"};
    static const wchar_t *const joins[] = {L" ",L"_",L"T",L""};
    FILETIME ft;
    OUTPUT o = {buf,cap};
    if (!buf || !cap || !t || !valid_settings(s) ||
        t->wYear > 9999 || t->wDayOfWeek > 6 || !SystemTimeToFileTime(t,&ft)) return FALSE;
    *buf = L'\0';
    unsigned date = s->v[DATE_STYLE], clock = s->v[CLOCK_STYLE];
    unsigned dp = s->v[DATE_PAD] ? 2 : 1, cp = s->v[CLOCK_PAD] ? 2 : 1;
    if (date != DATE_NONE) {
        if (s->v[CALENDAR] >= 2) {
            if (!era_year(&o,s,t)) return FALSE;
        } else if (!append_number(&o,s->v[CALENDAR] ? t->wYear%100 : t->wYear,
                                 s->v[CALENDAR] ? 2 : 4)) return FALSE;
        if (!append_text(&o,date == 3 ? L"年" : separators[date]) ||
            !append_number(&o,t->wMonth,dp) ||
            !append_text(&o,date == 3 ? L"月" : separators[date]) ||
            !append_number(&o,t->wDay,dp) ||
            (date == 3 && !append_text(&o,L"日"))) return FALSE;
        if (s->v[WEEKDAY] != 3) {
            const wchar_t *day = s->v[WEEKDAY] == 0 ? wday_jp_w[t->wDayOfWeek] :
                s->v[WEEKDAY] == 1 ? en[t->wDayOfWeek] : lower[t->wDayOfWeek];
            if (!append_text(&o,L"(") || !append_text(&o,day) || !append_text(&o,L")")) return FALSE;
        }
    }
    if (clock != CLOCK_NONE) {
        const wchar_t *sep = clock < 2 ? L":" : L"";
        if ((date != DATE_NONE && !append_text(&o,joins[s->v[DATE_TIME_JOIN]])) ||
            !append_number(&o,t->wHour,cp) || !append_text(&o,sep) ||
            !append_number(&o,t->wMinute,cp)) return FALSE;
        if ((clock == 0 || clock == 2) &&
            (!append_text(&o,sep) || !append_number(&o,t->wSecond,cp))) return FALSE;
    }
    return TRUE;
}

/* Keep the original C local-time source; formatting is shared with the GUI. */
static BOOL current_stamp(const SETTINGS *s, wchar_t *buf, size_t cap) {
    time_t now;
    struct tm local;
    if (time(&now) == (time_t)-1 || localtime_s(&local,&now) != 0 ||
        local.tm_year < -299 || local.tm_year > 8099) return FALSE;
    SYSTEMTIME t = {0};
    t.wYear = (WORD)(local.tm_year+1900);
    t.wMonth = (WORD)(local.tm_mon+1);
    t.wDay = (WORD)local.tm_mday;
    t.wDayOfWeek = (WORD)local.tm_wday;
    t.wHour = (WORD)local.tm_hour;
    t.wMinute = (WORD)local.tm_min;
    t.wSecond = (WORD)local.tm_sec;
    return format_stamp(s,&t,buf,cap);
}

enum { ID_CHOICE = 100, ID_SAVE = 200, ID_RESET, ID_CANCEL, ID_TICK = 1 };
typedef struct {
    SETTINGS initial;
    const wchar_t *path;
    HWND choice[FIELD_COUNT], preview, sample, save;
} GUI;

static const struct {
    const wchar_t *label;
    const wchar_t *options[6];
} fields[FIELD_COUNT] = {
    {L"暦・年号", {L"西暦4桁",L"西暦2桁",L"和暦",L"元号略称"}},
    {L"日付形式", {L"/",L"-",L".",L"年月日",L"区切りなし",L"日付なし"}},
    {L"月・日のゼロ埋め", {L"なし",L"あり"}},
    {L"元号年のゼロ埋め", {L"なし",L"あり"}},
    {L"曜日", {L"日本語",L"英語 (Sun)",L"英語 (sun)",L"なし"}},
    {L"時刻形式", {L"時:分:秒",L"時:分",L"時分秒",L"時分",L"時刻なし"}},
    {L"時・分・秒のゼロ埋め", {L"なし",L"あり"}},
    {L"日付と時刻の区切り", {L"空白",L"_",L"T",L"なし"}},
    {L"和暦の初年", {L"1年",L"元年"}}
};

static BOOL gui_choices(GUI *g, SETTINGS *s) {
    for (int i = 0; i < FIELD_COUNT; ++i) {
        LRESULT n = SendMessageW(g->choice[i],CB_GETCURSEL,0,0);
        if (n < 0 || n > max_choice[i]) return FALSE;
        s->v[i] = (unsigned char)n;
    }
    return valid_settings(s);
}
static BOOL refresh_preview(GUI *g, SETTINGS *s) {
    wchar_t now[WIDE_BUFFER_SIZE], sample[WIDE_BUFFER_SIZE];
    const SYSTEMTIME example = {2026,1,1,5,9,4,7,0}; /* Monday, Jan 5 */
    BOOL ok = gui_choices(g,s) && current_stamp(s,now,WIDE_BUFFER_SIZE) &&
        format_stamp(s,&example,sample,WIDE_BUFFER_SIZE);
    SetWindowTextW(g->preview,ok ? now : L"出力できない設定です");
    SetWindowTextW(g->sample,ok ? sample : L"");
    EnableWindow(g->save,ok);
    return ok;
}
static HWND control(HWND parent, const wchar_t *cls, const wchar_t *label,
                    DWORD style, int x, int y, int w, int h, int id) {
    HWND child = CreateWindowExW(0,cls,label,WS_CHILD|WS_VISIBLE|style,x,y,w,h,
        parent,(HMENU)(INT_PTR)id,(HINSTANCE)GetWindowLongPtrW(parent,GWLP_HINSTANCE),NULL);
    if (child) SendMessageW(child,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);
    return child;
}
static void set_choices(GUI *g, const SETTINGS *s) {
    for (int i = 0; i < FIELD_COUNT; ++i)
        SendMessageW(g->choice[i],CB_SETCURSEL,s->v[i],0);
}

static LRESULT CALLBACK settings_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    GUI *g = (GUI *)GetWindowLongPtrW(hwnd,GWLP_USERDATA);
    if (msg == WM_CREATE) {
        g = (GUI *)((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,(LONG_PTR)g);
        for (int i = 0; i < FIELD_COUNT; ++i) {
            int y = 12+i*28;
            if (!control(hwnd,L"STATIC",fields[i].label,0,12,y+4,200,22,0)) return -1;
            g->choice[i] = control(hwnd,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,
                220,y,276,180,ID_CHOICE+i);
            if (!g->choice[i]) return -1;
            for (int j = 0; j <= max_choice[i]; ++j)
                if (SendMessageW(g->choice[i],CB_ADDSTRING,0,(LPARAM)fields[i].options[j]) < 0) return -1;
        }
        if (!control(hwnd,L"STATIC",L"現在日時（自動更新）",0,12,268,480,20,0)) return -1;
        g->preview = control(hwnd,L"STATIC",L"",SS_SUNKEN|SS_NOPREFIX,12,290,484,28,0);
        if (!control(hwnd,L"STATIC",L"1桁の日時例（2026/1/5）",0,12,324,480,20,0)) return -1;
        g->sample = control(hwnd,L"STATIC",L"",SS_SUNKEN|SS_NOPREFIX,12,346,484,28,0);
        g->save = control(hwnd,L"BUTTON",L"保存して閉じる",WS_TABSTOP|BS_DEFPUSHBUTTON,220,388,138,30,ID_SAVE);
        if (!g->preview || !g->sample || !g->save ||
            !control(hwnd,L"BUTTON",L"初期値に戻す",WS_TABSTOP,12,388,132,30,ID_RESET) ||
            !control(hwnd,L"BUTTON",L"キャンセル",WS_TABSTOP,366,388,130,30,ID_CANCEL)) return -1;
        set_choices(g,&g->initial);
        SETTINGS s;
        refresh_preview(g,&s);
        if (!SetTimer(hwnd,ID_TICK,1000,NULL)) return -1;
        return 0;
    }
    if (g) {
        SETTINGS s;
        switch (msg) {
        case WM_TIMER:
            if (wp == ID_TICK) { refresh_preview(g,&s); return 0; }
            break;
        case WM_COMMAND:
            if (LOWORD(wp) >= ID_CHOICE && LOWORD(wp) < ID_CHOICE+FIELD_COUNT && HIWORD(wp) == CBN_SELCHANGE)
                refresh_preview(g,&s);
            else if (LOWORD(wp) == ID_RESET) { set_choices(g,&default_settings); refresh_preview(g,&s); }
            else if (LOWORD(wp) == ID_CANCEL || LOWORD(wp) == IDCANCEL) DestroyWindow(hwnd);
            else if (LOWORD(wp) == ID_SAVE || LOWORD(wp) == IDOK) {
                if (!refresh_preview(g,&s)) return 0;
                if (save_settings(g->path,&s)) DestroyWindow(hwnd);
                else MessageBoxW(hwnd,L"設定を保存できません。フォルダの権限と一時ファイルを確認してください。",
                                 L"設定エラー",MB_OK|MB_ICONERROR);
            }
            return 0;
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY: KillTimer(hwnd,ID_TICK); PostQuitMessage(0); return 0;
        }
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

static int show_settings(HINSTANCE instance, const wchar_t *path, const SETTINGS *s) {
    GUI g = {0};
    g.initial = *s; g.path = path;
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = settings_proc; wc.hInstance = instance;
    wc.hCursor = LoadCursorW(NULL,MAKEINTRESOURCEW(32512));
    wc.hbrBackground = (HBRUSH)(INT_PTR)(COLOR_BTNFACE+1);
    wc.lpszClassName = L"TimestampSettings";
    if (!RegisterClassW(&wc)) { show_error_message("Cannot register settings window."); return 1; }
    DWORD style = WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT rect = {0,0,508,430};
    if (!AdjustWindowRectEx(&rect,style,FALSE,WS_EX_CONTROLPARENT)) return 1;
    HWND hwnd = CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"タイムスタンプ出力設定",
        style,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,
        NULL,NULL,instance,&g);
    if (!hwnd) { show_error_message("Cannot create settings window."); return 1; }
    ShowWindow(hwnd,SW_SHOWNORMAL);
    SetFocus(g.choice[0]);
    MSG message;
    BOOL status;
    while ((status = GetMessageW(&message,NULL,0,0)) > 0) {
        if (!IsDialogMessageW(hwnd,&message)) { TranslateMessage(&message); DispatchMessageW(&message); }
    }
    return status < 0 ? 1 : (int)message.wParam;
}

static int run_timestamp(const SETTINGS *s) {
    wchar_t stamp[WIDE_BUFFER_SIZE];
    /* Reject invalid choices or an unavailable calendar before switching focus. */
    if (!valid_settings(s) ||
        (s->v[DATE_STYLE] != DATE_NONE && s->v[CALENDAR] >= 2 &&
         !current_stamp(s,stamp,WIDE_BUFFER_SIZE))) {
        show_error_message("Invalid timestamp settings or calendar unavailable.");
        return 1;
    }
#if STARTUP_WAIT_MS > 0
    Sleep(STARTUP_WAIT_MS);
#endif
    if (!send_alt_tab()) return 1;
#if POST_ALT_TAB_WAIT_MS > 0
    Sleep(POST_ALT_TAB_WAIT_MS);
#endif
    if (!current_stamp(s,stamp,WIDE_BUFFER_SIZE)) {
        show_error_message("Failed to format timestamp after Alt+Tab.");
        return 1;
    }
    return send_wide_string_as_unicode_input(stamp) ? 0 : 1;
}

static int run_from_settings(HINSTANCE instance, BOOL gui, const wchar_t *path) {
    SETTINGS s = default_settings;
    int state = read_settings(path,&s);
    if (state < 0) {
        show_error_message("Invalid or unreadable timestamp.cfg. Input cancelled. Open --settings to repair.");
        if (!gui) return 1;
        s = default_settings;
    }
    return gui ? show_settings(instance,path,&s) : run_timestamp(&s);
}
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command, int show) {
    UNREFERENCED_PARAMETER(previous);
    UNREFERENCED_PARAMETER(show);
    BOOL gui = command && strcmp(command,"--settings") == 0;
    if (command && *command && !gui) {
        show_error_message("Unknown argument. Use --settings or no arguments.");
        return 1;
    }
    wchar_t path[MAX_PATH];
    if (!settings_path(path,L"timestamp.cfg")) {
        show_error_message("Cannot resolve local settings path.");
        return 1;
    }
    return run_from_settings(instance,gui,path);
}

// --- ワイド文字列を Unicode キー入力として送信する関数 ---
BOOL send_wide_string_as_unicode_input(const wchar_t* wstr) {
    // ★ MultiByteToWideChar は不要になった ★
    INPUT input[2];
    memset(input, 0, sizeof(input));

    input[0].type = INPUT_KEYBOARD;
    input[0].ki.dwFlags = KEYEVENTF_UNICODE;

    input[1].type = INPUT_KEYBOARD;
    input[1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;

    for (int i = 0; wstr[i] != L'\0'; ++i) {
        // サロゲートペアは考慮しないシンプルな実装 (タイムスタンプでは通常不要)
        input[0].ki.wScan = wstr[i];
        input[1].ki.wScan = wstr[i];

        // KeyDownとKeyUpを送信
        UINT sent = SendInput(2, input, sizeof(INPUT));
        if (sent != 2) {
            DWORD error = GetLastError();
            // KeyDown だけが登録された場合は KeyUp のみを補う。
            // 文字の再送は重複の恐れがあるため行わない。
            BOOL cleanup_ok = TRUE;
            if (sent == 1) {
                cleanup_ok = SendInput(1, &input[1], sizeof(INPUT)) == 1;
            }
            char error_buf[256];
            snprintf(error_buf, sizeof(error_buf),
                     "SendInput failed for char U+%04X (%u/2 events, Error: %lu)."
                     " Output may be incomplete.%s",
                     (unsigned int)wstr[i], sent, (unsigned long)error,
                     cleanup_ok ? "" : " Key release failed.");
            show_error_message(error_buf);
            return FALSE;
        }

    #if INPUT_WAIT_MS > 0
        Sleep(INPUT_WAIT_MS);
    #endif
    }
    return TRUE;
}

// --- エラーメッセージをメッセージボックスで表示する関数 ---
// エラーメッセージは ASCII に限定する。
void show_error_message(const char* message) {
    MessageBoxA(NULL, message, "Get Time SendInput Error", MB_OK | MB_ICONERROR | MB_SYSTEMMODAL);
}

// --- Alt+Tab を送信する関数 ---
// 正常時は従来と同じ4回の送信・3回の待機を維持する。
BOOL send_alt_tab(void) {
    INPUT inputs[4] = {0};
    inputs[0].type = INPUT_KEYBOARD; inputs[0].ki.wVk = VK_MENU;
    inputs[1].type = INPUT_KEYBOARD; inputs[1].ki.wVk = VK_TAB;
    inputs[2].type = INPUT_KEYBOARD; inputs[2].ki.wVk = VK_TAB; inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[3].type = INPUT_KEYBOARD; inputs[3].ki.wVk = VK_MENU; inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;

    for (int i = 0; i < 4; ++i) {
        if (SendInput(1, &inputs[i], sizeof(INPUT)) != 1) {
            DWORD error = GetLastError();
            BOOL cleanup_ok = TRUE;
            // 送信済みの押下に対してのみ、解放を試みる。
            // Tab の解放前に失敗した場合は Tab を先に解放する。
            if (i == 2 && SendInput(1, &inputs[2], sizeof(INPUT)) != 1) {
                cleanup_ok = FALSE;
            }
            if (i > 0 && SendInput(1, &inputs[3], sizeof(INPUT)) != 1) {
                cleanup_ok = FALSE;
            }

            char error_buf[256];
            snprintf(error_buf, sizeof(error_buf),
                     "Alt+Tab failed at event %d/4 (Error: %lu)."
                     " Timestamp input cancelled.%s",
                     i + 1, (unsigned long)error,
                     cleanup_ok ? "" : " Key release failed.");
            show_error_message(error_buf);
            return FALSE;
        }

        if (i < 3) {
            Sleep(ALT_TAB_WAIT_MS);
        }
    }
    return TRUE;
}

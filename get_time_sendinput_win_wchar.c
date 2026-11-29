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

// --- エントリーポイント ---
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    UNREFERENCED_PARAMETER(hInstance);
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);
    UNREFERENCED_PARAMETER(nCmdShow);

#if STARTUP_WAIT_MS > 0
    Sleep(STARTUP_WAIT_MS);
#endif

    // --- 先に Alt+Tab を送信 ---
    if (!send_alt_tab()) {
        return 1;
    }

    // --- Alt+Tab によるウィンドウ切り替えとフォーカス安定を待つ ---
#if POST_ALT_TAB_WAIT_MS > 0
    Sleep(POST_ALT_TAB_WAIT_MS);
#endif

    // --- Alt+Tab後のアクティブウィンドウに対して処理を開始 ---
    time_t now;
    struct tm local_time;
    wchar_t time_string_w[WIDE_BUFFER_SIZE]; // ★ ワイド文字列バッファ
    int written;

    // --- 現在時刻取得 ---
    if (time(&now) == (time_t)-1) {
        show_error_message("Failed to get current time after Alt+Tab.");
        return 1;
    }
    if (localtime_s(&local_time, &now) != 0) {
        show_error_message("Failed to get local time after Alt+Tab.");
        return 1;
    }

    // --- ★ ワイド文字列として時刻文字列をフォーマット ---
    // swprintf_s (セキュリティ強化版) を使用
    written = swprintf_s(time_string_w, WIDE_BUFFER_SIZE,
                         L"%04d/%02d/%02d(%ls) %02d:%02d:%02d", // %s を %ls に変更
                         local_time.tm_year + 1900, local_time.tm_mon + 1, local_time.tm_mday,
                         wday_jp_w[local_time.tm_wday], // ワイド文字の曜日配列を使用
                         local_time.tm_hour, local_time.tm_min, local_time.tm_sec);

    // Microsoft 系以外のコンパイラで swprintf_s がない場合は swprintf を使用
    // written = swprintf(time_string_w, WIDE_BUFFER_SIZE,
    //                    L"%04d/%02d/%02d(%ls) %02d:%02d:%02d",
    //                    local_time.tm_year + 1900, local_time.tm_mon + 1, local_time.tm_mday,
    //                    wday_jp_w[local_time.tm_wday],
    //                    local_time.tm_hour, local_time.tm_min, local_time.tm_sec);

    if (written < 0) {
        show_error_message("Failed to format wide time string after Alt+Tab.");
        return 1;
    }

    // --- ★ SendInput でワイド文字列を直接送信 ---
    return send_wide_string_as_unicode_input(time_string_w) ? 0 : 1;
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

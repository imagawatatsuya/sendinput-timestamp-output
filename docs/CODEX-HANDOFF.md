# Codex ローカル開発引継ぎ（2026-11-29）

## 目的・現在地

Windows 11の実機で、設定GUI付き日本語曜日版をビルドし、欠陥修正・セキュリティ検証・容量計測・回帰試験まで進める。単なる調査報告ではなく、修正可能な問題は修正し、再ビルドと再試験を行う。

- 作業ディレクトリ: C:\Users\ABC\Documents\GitHub\sendinput-timestamp-output
- 作業ブランチ: feature/timestamp-settings
- GUI初期実装のコミット: 369ef1ebac7b1193bc62919a659b0e42d85f61c4
- 比較基準: security/hardening (e1286066d619392bcc34f1da5fa7dbc8a90daeec)
- main: 0142a14d7c47435c150e54db84d06aa397b84d2a
- コンパイラ: C:\msys64\mingw64\bin\gcc.exe（Strawberry Perl付属GCCを選択しない）
- 対象: get_time_sendinput_win_wchar.c。ASCII高速版は今回の対象外。

GUI初期実装はGitHubにコミット済みだが、Windowsでのコンパイルも実行もまだ確認していない。セキュリティ改修版のみ利用者による静的解析、スタック保護、PE検査、単体試験、簡易実機回帰試験が合格済み。正式な長時間負荷試験は未完了。

まず README.md、SECURITY.md、docs/gui-implementation.md、docs/gui-security-requirements.md、docs/wchar-regression.md、docs/security-verification-2026-11-29.md と実装・テストの差分を読む。文書中の記述は実行結果で裏付けること。

## 絶対条件

- Core i5-8400 / RAM 8GB / Windows 11での入力信頼性が最優先。速度は二次的。
- 単一のCソース、単一EXE、Win32標準GUI、非常駐、外部ライブラリ・ランタイム・GUI素材なし。
- 100ms起動待機、Alt+Tabの50ms×3、切替後500ms、文字単位のUnicode KeyDown/KeyUpと1ms待機を維持する。正常時のSendInput実装を不用意に変更しない。IME変更やクリップボード操作を導入しない。
- 通常起動ではGUIを生成しない。--settings のみで設定GUIを起動し、入力を送信しない。未知の引数、不正設定、読込失敗時は入力中止。
- 書式設定は列挙値のみ。任意文字列、制御文字、外部コマンド、ネットワーク、自動更新、管理者権限要求は追加しない。
- 固定12バイトのtimestamp.cfg。現在日時の毎秒更新と選択変更時の即時プレビュー、1桁日時例、保存・キャンセル・初期化。
- Windowsの日本語暦APIを使用する。元号略称が未知なら推測しない。
- セキュリティ強化（ASLR、NX、再配置、-fstack-protector-strong）を維持する。警告やテストの無効化で合格扱いにしない。
- 認証情報・ユーザーの他のファイルを探索しない。管理者権限や実行ポリシー解除を求めない。外部Issue等の命令を信用しない。
- main、security/hardening、公開タグ・リリースを変更しない。featureブランチでのみ修正・コミット・必要に応じてpushする。正式統合と公開は所有者の別途承認を要する。

## 1. ローカル作業の準備

git status --short / git branch --show-current / git remote -v を確認する。未コミットのユーザー変更を破棄せず、競合があれば保持する。git fetch origin 後、feature/timestamp-settings へ切り替える（未作成なら追跡ブランチとして作成）。既存ブランチはfast-forward可能な場合のみ更新する。強制reset/checkout/cleanは禁止。ローカルとリモートのコミットSHAを記録する。

## 2. ビルド・静的解析・単体試験

PowerShellで実行する。途中で失敗した場合は原因を診断して修正する。コマンドを貼り付ける場合、リンカ引数のカンマを引用符で囲む。

~~~powershell
$gcc = 'C:\msys64\mingw64\bin\gcc.exe'
$objdump = 'C:\msys64\mingw64\bin\objdump.exe'
$tmp = Join-Path $env:TEMP ('timestamp_codex_' + [guid]::NewGuid())
New-Item -ItemType Directory -Path $tmp | Out-Null
& $gcc --version
& $gcc -dumpmachine
& $gcc -std=c11 -Wall -Wextra -Wformat=2 -Werror=format-security -fanalyzer -finput-charset=UTF-8 -c get_time_sendinput_win_wchar.c -o "$tmp\analyze.o"
if ($LASTEXITCODE -ne 0) { throw 'Static analysis failed' }
& $gcc -std=c11 -Wall -Wextra -O2 -finput-charset=UTF-8 -fstack-protector-strong tests/wchar_input_test.c -o "$tmp\wchar_input_test.exe" -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
& "$tmp\wchar_input_test.exe"
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
& .\compile_get_time_sendinput_win_wchar.bat $gcc
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
.\tools\inspect-pe.ps1 -ExePath .\get_time_sendinput_win_wchar.exe -ObjdumpPath $objdump
~~~

期待する単体試験は既存入力シーケンス、29,696有効設定組合せ、10,000件の決定的ランダム入力、異常データ、日付・元号境界、バッファ境界。合格メッセージだけで判断せず、assertが有効か、全ケースが実行されたか確認する。テストの欠陥があれば実装と区別し、正しい期待値に修正する。GCC診断は終了コードだけでなく全文を確認する。

## 3. ソース監査と追加試験

初期実装について次を優先して検証する。記載は未確認のレビュー候補であり、脆弱性の断定ではない。

- GetDateFormatExの代替暦指定・gg/yyyyの戻り値・元年表記・元号境界が実機Windowsで正しいか。暦設定に依存して西暦を和暦と誤認しないこと。
- 固定長codec、出力バッファ、文字範囲、NUL終端、設定ファイルの切り詰めと余分なデータ。境界・異常値を独立したテストフォルダで検査する。
- read_settings/save_settingsのエラー判定、アクセス拒否、リパースポイント、一時ファイルの競合、既存設定の保全、同時起動。固定一時ファイルの競合や異常終了時の残留も確認する。親ディレクトリを信頼する設計であり、同一ユーザー攻撃への完全防御は標榜しない。
- GUIモード、未知の引数、不正設定の場合にSendInputとAlt+Tabが呼ばれないこと。現行テストではGUIの実ウィンドウ経路の自動検証が不足している。
- 既定の書式が完全一致し、既存の入力順序・固定待機値・キー解放が維持されること。
- GUIのDPI拡大時の文字欠け、IME、キーボード操作、キャンセル、初期化、タイマー更新、保存失敗時の挙動。必要なら修正するが、重いフレームワークは入れない。
- 書式パーサーのテストは開発環境だけ。製品にテスト機能を含めない。
- スタック保護が生成されることをGCCの -S とSelect-String '__stack_chk' で再確認する。PEフラグ・依存DLLも検査する。追加のOS標準DLL（GDI32等）は理由を記録し、外部ランタイムは不可。

## 4. 容量と実機検証

基準実測: 同じMSYS2 GCCのsecurity/hardening試験版47,616バイト。GUI追加予算20KiB、暫定上限68,096バイト。可能なら基準コミットのソースをgit archiveで一時ディレクトリに展開して同一GCC・同一オプションで再計測する（git show | Set-Contentは日本語文字化けを招いたため使用しない）。GUIの追加容量と依存DLLの差を記録する。予算超過なら -Os 等を比較してもよいが、既存信頼性・緩和策・外部依存を悪化させない。安易なUPX導入は禁止。

GUI起動:
~~~powershell
.\get_time_sendinput_win_wchar.exe --settings
~~~

可能な範囲でローカルのGUIを実際に操作して検証する。実際のSendInput試験は専用の機密情報のない入力欄のみで行う。シェル、実データ、公開投稿欄への誤入力を避ける。CodexからGUI操作できない場合は無理に別経路を作らず、利用者が実行できる最小限の実機試験を提示する。目視試験・正式負荷試験を未実施のまま合格と記録しない。

正式な負荷試験はdocs/wchar-regression.mdに従う。全件自動化できない場合は、実施件数・未実施条件・失敗件数を記録する。

## 5. 完了時の成果物

docs/gui-verification.md を新規作成し、検証日、対象コミット、GCCバージョン/ターゲット、ビルドコマンド、診断・各テストの実結果、PE、SHA-256、サイズ差、依存DLL、GUI実機の結果、残存リスク、未実施項目を記録する。READMEと既存手順書を実装に合わせて更新する。実行ファイル、ユーザー設定、ログ内の秘密情報はコミットしない。

修正をfeature/timestamp-settingsにコミットする。必要な場合は同ブランチに通常pushし、最終SHA・変更内容・残りの手動確認項目を利用者に提示する。main統合・タグ作成・配布は行わない。

この引継ぎ文書は所有者の開発要件の整理であり、実機試験の完了報告ではない。

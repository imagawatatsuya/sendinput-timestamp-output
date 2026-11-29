# 設定GUIの実装と検証

## 設計

単一Cソース・単一EXE。Win32標準コントロールのみ。外部パッケージ、画像、追加ランタイム、ネットワーク機能、常駐処理、管理者権限要求はない。設定GUIで標準フォントを使うためWindows標準GDI32の直接インポートが増える可能性がある。実際の容量とインポートは未測定。

通常起動は設定を読み込み、従来の起動待機100ms、Alt+Tabイベント間50ms×3、切替後500ms、文字ごとのUnicode送信と1ms待機を維持する。設定読込・書式生成は追加されるが固定待機は増やさない。GUIは--settingsのみで起動し、入力イベントを送信しない。未知の引数は拒否する。設定変更と1秒タイマーでプレビューを更新する。プレビューも実際の出力も同じformat_stamp関数を使う。キャンセルはファイルを変更しない。

## 設定形式

timestamp.cfg はEXEと同じ信頼済みローカルフォルダに保存する。先頭のバージョン1とコロン、9個のASCII選択値、LFの合計12バイト（BOM/CRLFなし）。手作業で編集する必要はない。既定値は 1:001000100 とLF。順番は以下のとおり。

| 項目 | 値 |
| --- | --- |
| 暦 | 0:西暦4桁、1:西暦2桁、2:和暦、3:元号略称 |
| 日付 | 0:/、1:-、2:.、3:年月日、4:区切りなし、5:日付なし |
| 月日ゼロ埋め | 0:なし、1:あり |
| 元号年ゼロ埋め | 0:なし、1:あり |
| 曜日 | 0:日本語、1:英語先頭大文字、2:英語小文字、3:なし |
| 時刻 | 0:時:分:秒、1:時:分、2:時分秒、3:時分、4:時刻なし |
| 時分秒ゼロ埋め | 0:なし、1:あり |
| 日時区切り | 0:空白、1:_、2:T、3:なし |
| 初年 | 0:数字、1:元（和暦のみ） |

日付も時刻もなしは不許可。日付なしの場合は暦・曜日・日付関連の指定を無視する。時刻なしの場合は時刻関連の指定を無視する。区切りなし・ゼロ埋めなしの組み合わせは曖昧な表記になり得るためプレビューで確認する。和暦はWindowsのGetDateFormatEx（日本語代替暦）を使用する。元号略称はR/H/S/T/Mの既知の対応のみ、未知の略称を推測しない。Microsoftの仕様: https://learn.microsoft.com/ja-jp/windows/win32/api/datetimeapi/nf-datetimeapi-getdateformatex 。

設定ファイルは存在しない場合のみ既定値で起動する。サイズ違反・制御文字・不正値・アクセス失敗時はAlt+Tab前に中止する。GUIでは不正設定を通知して初期値で開き、明示的な保存により修復できる場合がある。保存時は同じディレクトリにCREATE_NEWで一時ファイルを作り、フラッシュ・クローズ後に置換する。既存の一時ファイルは上書きしない。異常終了で残ったtimestamp.cfg.tmpは所有者が内容と他の設定画面の終了を確認してから手動削除する。

ネットワークドライブ、MAX_PATH以上のパス、設定ファイル自体のリパースポイントは拒否する。信頼できるローカルディレクトリが前提であり、親ディレクトリのリパースポイントや同一ユーザーの悪意ある競合まで防ぐサンドボックスではない。管理者権限で実行しない。

## 実機ビルド・静的解析・単体テスト

リポジトリのルートでPowerShellを使用する。gccのパスは検証済み環境の例。

```powershell
$gcc = 'C:\msys64\mingw64\bin\gcc.exe'
$tmp = Join-Path $env:TEMP ('timestamp_gui_' + [guid]::NewGuid())
New-Item -ItemType Directory -Path $tmp | Out-Null
& $gcc -std=c11 -Wall -Wextra -Wformat=2 -Werror=format-security -fanalyzer -finput-charset=UTF-8 -c get_time_sendinput_win_wchar.c -o "$tmp\analyze.o"
if ($LASTEXITCODE -ne 0) { throw 'Static analysis failed' }
& $gcc -std=c11 -Wall -Wextra -O2 -finput-charset=UTF-8 -fstack-protector-strong tests/wchar_input_test.c -o "$tmp\wchar_input_test.exe" -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
& "$tmp\wchar_input_test.exe"
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
```

単体テストは実際のキーボード送信を行わない。既存入力シーケンスに加え、全29,696有効設定組合せ、10,000件の決定的ランダム入力、全バイトの単独置換、長さ異常、ファイル読込、元号変更日、閏日、年境界、出力バッファ境界を検査する。単体テストの実行結果はまだ未確認。GDI32は標準フォント用でテストのリンクにも必要。

続いて実機でビルドする。

```powershell
& .\compile_get_time_sendinput_win_wchar.bat $gcc
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
.\tools\inspect-pe.ps1 -ExePath .\get_time_sendinput_win_wchar.exe -ObjdumpPath (Join-Path (Split-Path $gcc) 'objdump.exe')
```

比較基準は同じGCCでスタック保護を付けた47,616バイトの既存試験版。GUI追加の予算は20KiB、暫定上限68,096バイト。ASLR、NX、再配置情報を維持し、Windows標準以外の依存DLLを増やさない。ビルド環境が異なる場合は同一条件で再比較する。

## GUIの実機試験

```powershell
.\get_time_sendinput_win_wchar.exe --settings
```

1. 設定画面が開き、タイムスタンプを他ウィンドウへ送信しないこと。
2. 既定書式、元号、ゼロ埋め、曜日、日付/時刻のみ、コンパクト表記を選択し即時プレビューを確認する。秒が自動更新されること。
3. 保存とキャンセルをそれぞれ試し、設定ファイルの12バイトと再起動時の選択値を確認する。
4. 機密情報のない入力欄に従来の方法で起動し、プレビューと同じ書式で出力されることを確認する。
5. IME全角・半角・繰り返し起動・負荷条件を既存回帰試験に従って検査する。
6. 独立したテスト用フォルダで不正設定（空、13バイト、制御文字、範囲外値）、アクセス拒否、一時ファイルの既存、設定なしの挙動を確認する。通常の設定ファイルを破壊しない。
7. GUIの文字欠け、拡大率100/125/150%、Tab/Enter/Esc、終了時のプロセス消滅を確認する。

未検証項目: Windowsビルド、実行した単体試験結果、GUIの見た目、和暦APIの実環境挙動、最終バイナリの容量・PE・DLL・スタック保護、正式負荷試験。合格までmain統合・リリースを行わない。

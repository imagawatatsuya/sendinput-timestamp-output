# sendinput-timestamp-output
タイムスタンプを取得してテキスト入力領域に直接出力するWindows用アプリケーション

## ビルド用バッチファイル or 実行ファイル（.exe） 置き場
https://github.com/imagawatatsuya/sendinput-timestamp-output/releases

## 収録バージョン
### 日本語曜日版（従来版）
- ソース: `get_time_sendinput_win_wchar.c`
- ビルド: `compile_get_time_sendinput_win_wchar.bat`
- 出力例: `2026/03/22(日) 14:35:41`
- 特徴: 日本語曜日あり。従来仕様を維持。

### ASCII高速版（IME対策を優先）
- ソース: `get_time_sendinput_ascii_fast.c`
- ビルド: `compile_get_time_sendinput_ascii_fast.bat`
- 出力例: `2026/03/22(sun) 14:35:41`
- 特徴: 英数字と記号だけに限定し、標準 `Edit` / `RichEdit` 系コントロールには `EM_REPLACESEL` で直接挿入し、それ以外ではIME状態を半角英数寄りにしつつASCII文字そのものをUnicode入力で送る高速版。

## 日本語曜日版の設計方針

最優先事項は Windows 11 / Core i5-8400 / メモリ8GB の実運用環境で、ブラウザ等の入力欄に日本語曜日付きタイムスタンプを欠落・全角化なく出力すること。速度は二次的な要件とする。ローカルのテキストエディタは主要な対応対象外。

- 起動後100ms、Alt+Tabのキーイベント間50ms（3回）、切り替え後500msの待機を維持する。
- UnicodeのKeyDown/KeyUpを1文字ずつ登録し、各文字の後に1ms待機する。通常22文字で指定待機時間の合計は772ms。実際の所要時間はOSのスケジューリングなどに依存する。
- IMEの設定変更、クリップボード操作、文字列の一括送信は行わない。
- Alt+Tabのイベント登録失敗時は文字入力を中止し、登録済みのキーの解放を可能な範囲で試みる。
- 文字入力イベントの登録数が不足した場合は中止する。部分登録時はKeyUpのみ補い、文字の再送は行わない。エラーダイアログを表示し、終了コード1を返す。
- SendInputの成功は入力イベントの登録成功を意味する。目的のウィンドウへの切り替えや文字列の受理を保証するものではない。管理者権限で動く入力先などではUIPIにより入力が拒否されることがある。
- ソースはUTF-8で保存する。

正常時の入力方式と待機時間は、実機回帰検証なしに変更しない。高速化は別の実験ブランチで扱う。

回帰検証手順: [日本語曜日版のテスト計画](docs/wchar-regression.md)

## 出力書式の設定（日本語曜日版）

通常のダブルクリックは従来の入力処理。設定画面を開くには次を実行する。

```powershell
.\get_time_sendinput_win_wchar.exe --settings
```

ショートカットのリンク先に EXE のパスと `--settings` を指定してもよい。設定画面ではキー入力を送信しない。選択肢を変更するたびに現在日時と1桁日時の例が更新される。現在日時は毎秒更新する。「保存して閉じる」で確定、キャンセル・×で破棄。「初期値に戻す」は保存するまで確定しない。

西暦4桁・2桁、和暦・元号略称、月日・時分秒・元号年のゼロ埋め、日付形式、曜日、時刻形式、日時区切り、元年表示を選択できる。日付のみ・時刻のみも選べる。出力例: `2026/01/05(月) 09:04:07`、`令和8年1月5日`、`20260105_090407`。

設定はEXEと同じ信頼できるローカルフォルダの `timestamp.cfg`（固定12バイト）に保存される。設定ファイルがなければ従来の書式。破損・アクセス拒否時は入力を中止する。ネットワークドライブ・長いパス・書き込み権限のないフォルダはサポート外（管理者権限で実行しない）。任意文字列・マクロ機能は提供しない。

Windowsでのビルド、単体テスト、GUIの基本操作、容量・依存DLLを確認済み。配布前のChrome／EdgeとIMEの回帰試験は未完了。[GUI実装・テスト手順](docs/gui-implementation.md)と[検証記録](docs/gui-verification.md)を参照。

## 使い方
### 日本語曜日版
`get_time_sendinput_win_wchar.exe`をダブルクリックすると、テキスト入力領域にタイムスタンプ（半角英数字・記号と日本語曜日）が自動的に出力される。
特に、Core i5-8400・メモリ8GBのWindows 11環境での入力の確実性を優先する。

### ASCII高速版
`get_time_sendinput_ascii_fast.exe`をダブルクリックすると、テキスト入力領域にASCII形式のタイムスタンプが自動的に出力される。
ブラウザのURL欄、日本語テキストエディタなど、IMEの影響を受けやすい入力先を意識した派生版。標準 `Edit` / `RichEdit` 系では直接挿入を優先し、従来の1文字ずつの送信はフォールバックとして残している。

### 実行ファイルの安全確認

SmartScreenなどの警告が表示された場合、安易に回避せず、配布元・バージョン・SHA-256を確認する。安全性を確認できないEXEは実行しない。旧リリース0.1の公開バイナリはこの改修の検証対象外であり、現行ソースとの一致は未確認。

### ソースからのビルド

信頼できるMinGW-w64 GCCを用い、バッチにgcc.exeの絶対パスを渡す。通常ユーザー権限で実行する。

```powershell
Get-Command gcc.exe -All | Select-Object Source
$gcc = 'C:\msys64\ucrt64\bin\gcc.exe' # 実際の信頼済みパスに置換
& .\compile_get_time_sendinput_win_wchar.bat $gcc
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
```

ASCII版も同様。ビルドの詳細、PE検査、配布前の確認事項は [セキュリティ改修・検証手順](docs/security-hardening.md) を参照する。

セキュリティ方針: [SECURITY.md](SECURITY.md)

## 前提
テキストエディタやMicrosoft Word等における利用は想定していない。マクロによるタイムスタンプ生成を推奨する。
ただしASCII高速版は、日本語曜日版よりもIME設定の影響を受けにくく、対応できる入力先では半角英数寄りのIME状態へ一時的に切り替えたうえでASCII文字そのものを送信する。
また、標準 `Edit` / `RichEdit` 系コントロールではIME制御や `SendInput` を使わずに一括挿入する。

## 動作確認済み
- Windwos標準のメモ帳
- Google Chrome
- Micorosoft Edge

### 非推奨 - マクロが順当
- 主要テキストエディタ（秀丸エディタ、Meryなど）
- Microsoft Word
- Micorosoft Excel
- Mozila Firefox
- etc……

## タイムスタンプをクリップボードにコピーするだけのアプリ
https://github.com/imagawatatsuya/get-timestamp-clipboard-exe
- 実行後にペーストするためIME設定は関係なし。
- 「貼り付け」というひと手間が必要だが、汎用性は高い。

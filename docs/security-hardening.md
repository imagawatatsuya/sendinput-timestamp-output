# セキュリティ改修・検証手順

## 目的

Core i5-8400 / RAM 8GB / Windows 11での既存入力品質を維持したまま、ビルド・配布の信頼性を改善する。日本語曜日版の入力エンジンを変更しない。開発用のスクリプトや文書は配布EXEに組み込まない。

## 1. ビルド

従来のgcc自動探索を廃止し、両バッチで信頼済みのgcc.exeの絶対パスを必須とした。環境変数、GCCの補助ツール（as/ld等）、DLL、ツールチェーンの導入元も信頼できることが前提であり、パス指定だけで完全性を保証するものではない。管理者権限でビルドしない。リポジトリの作業ツリーは信頼できるローカルディレクトリに置く。複数のビルドを同時に実行しない。

PowerShellで、既に導入済みのGCCの場所を確認する。

```powershell
Get-Command gcc.exe -All | Select-Object Source
```

候補のパス・導入元を人間が確認し、次の例のパスを実環境のものに置き換える。

```powershell
$gcc = 'C:\msys64\mingw64\bin\gcc.exe'
& .\compile_get_time_sendinput_win_wchar.bat $gcc
if ($LASTEXITCODE -ne 0) { throw 'Build failed; do not release.' }
```

ASCII版も同じ方法。バッチはUTF-8入力、フォーマット文字列の警告、ASLR/NXフラグを明示し、一時EXEへのコンパイルに成功した場合のみ最終EXEを置換する。既存のEXEは失敗時に残る場合があるので終了コードを必ず確認する。

ビルドオプション: `-Wall -Wextra -Wformat=2 -Werror=format-security -O2 -s -finput-charset=UTF-8`、`-mwindows -Wl,--dynamicbase,--nxcompat`、従来の各リンクライブラリ。日本語曜日版はさらに `-fstack-protector-strong` を指定する。ASCII版は未検証のため今回のスタック保護適用対象外。

## 2. PE検査・ハッシュ

GCCと同じ信頼済みツールチェーンのobjdump.exeを指定する。

```powershell
$objdump = Join-Path (Split-Path $gcc) 'objdump.exe'
.\tools\inspect-pe.ps1 -ExePath .\get_time_sendinput_win_wchar.exe -ObjdumpPath $objdump
```

スクリプトはPEの情報を読み取るだけで、対象EXEを実行しない。DYNAMIC_BASE、NX_COMPAT、再配置ディレクトリ、DLL名、ファイルサイズ、SHA-256を表示する。フラグ不備は異常終了する。PEフラグは緩和策の一部であり、スタック保護や全DLLの安全性を保証しない。DLL一覧に想定外のランタイム、外部ライブラリが追加されていないことを人間が確認する。

PowerShellのスクリプト実行ポリシーで拒否された場合はポリシーを無効化せず、次のコマンドを手動で実行する。

```powershell
& $objdump -p .\get_time_sendinput_win_wchar.exe
Get-FileHash .\get_time_sendinput_win_wchar.exe -Algorithm SHA256
(Get-Item .\get_time_sendinput_win_wchar.exe).Length
```

旧リリース0.1にも同じ検査を行える。旧EXEを起動せず検査する。現行ソースから作られたと仮定しない。

## 3. 静的解析・回帰テスト

GCCのバージョンが対応する場合のみ、開発時に -fanalyzer を用いる。分析用オブジェクトを製品に同梱しない。

```powershell
& $gcc -std=c11 -Wall -Wextra -Wformat=2 -Werror=format-security -fanalyzer -finput-charset=UTF-8 -c get_time_sendinput_win_wchar.c -o wchar_analyze.o
if ($LASTEXITCODE -ne 0) { throw 'Static analysis build failed' }
& $gcc -std=c11 -Wall -Wextra -O2 -finput-charset=UTF-8 -fstack-protector-strong tests/wchar_input_test.c -o wchar_input_test.exe -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
.\wchar_input_test.exe
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
```

コンパイラの診断は目視で確認する。従来版と同一条件でEXE容量・依存DLL・主要入力先の動作を比較する。[実機試験](wchar-regression.md)を参照。秀丸・WordのIMEによる変換は既知の制約。改修前より悪化してはならない。

日本語曜日版のスタック保護（-fstack-protector-strong）は、2026-11-29の利用者による試験結果を受けてビルドバッチに採用した。結果は [検証記録](security-verification-2026-11-29.md) を参照。正式配布前には最新コミットから再ビルドし、PE検査と回帰試験を再実施する。ASCII版のIME復元、SendMessageWの同期停止、部分送信エラーは別途保守課題とする。

## 4. 配布ゲート

公開前に次を記録する。空欄の状態で公開しない。

- ソースコミット: `git rev-parse HEAD`
- 作業ツリー: `git status --short`（追跡済みソースに未コミット変更がないこと）
- GCCの絶対パス、バージョン、ターゲット: `gcc --version`、`gcc -dumpmachine`（選択した絶対パスで実行）
- ビルドコマンド、テスト・静的解析結果
- EXE名、サイズ、SHA-256、PE保護、依存DLL一覧
- 基準版との容量差と動作比較結果
- 人間の最終承認

ハッシュとコミットSHAをリリースノートに掲載する。署名がなければ未署名であることを明記する。SmartScreenやウイルス対策を無効にしない。配布EXEは改修後に検証済みのソースからビルドする。

## 5. GitHubの管理

所有者が Settings > Rules > Rulesets（または Settings > Branches）でmainへの直接push/force push・削除を制限し、PR経由の統合を要求する。可能な範囲でAIアプリのトークンを最小権限に分離する。単独所有の場合、自己承認できない必須レビューを無条件に有効にせず、PRの手動確認・統合を運用上の必須条件とする。管理者やアプリのバイパス権限を確認する。アカウントに2FAを設定する。Private vulnerability reportingを有効化できる場合は設定する。

これらはリポジトリ内の文書だけでは強制できない。現時点で設定変更は未実施。GitHubの契約と権限によって利用できる設定が異なる。

## 6. 現在の検証状態

| 項目 | 状態 |
| --- | --- |
| ビルドスクリプト改修 | 実装済み。日本語曜日版のスタック保護付き試験ビルド成功報告あり。最終バッチ再実行待ち |
| PE検査スクリプト | 日本語曜日版の試験EXEで合格 |
| 配布・AI開発方針 | 文書化済み |
| 旧EXEのPE・SHA-256検査 | 未実施 |
| 新EXEのビルド・PE検査 | 試験版で合格。正式配布用EXEは未生成 |
| 既存単体テスト | スタック保護付きで合格報告あり |
| 静的解析・スタック保護生成・簡易実機試験 | 日本語曜日版で合格報告あり |
| 正式負荷・回帰試験、ASCII版の検証 | 未完了 |
| GUIの実装 | feature/timestamp-settings でWindowsビルド・基本動作を確認。詳細は [GUI検証記録](gui-verification.md) |
| main統合・リリース | 未実施 |

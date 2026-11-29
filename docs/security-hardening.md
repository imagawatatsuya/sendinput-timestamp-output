# セキュリティ改修・検証手順

日本語曜日版の基準は `main`。設定GUI付きのRelease 0.2は公開済み。Windows実機・静的解析・配布EXEの結果は[検証記録](gui-verification.md)を参照。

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

ASCII高速版も同じ方法でビルドできる。バッチはUTF-8入力、フォーマット文字列の警告、ASLR/NXフラグを明示し、一時EXEへのコンパイルに成功した場合のみ最終EXEを置換する。失敗時は既存のEXEが残る場合があるため、終了コードを必ず確認する。

共通のビルドオプションは `-Wall -Wextra -Wformat=2 -Werror=format-security -O2 -s -finput-charset=UTF-8` と `-mwindows -Wl,--dynamicbase,--nxcompat`。日本語曜日版はさらに `-fstack-protector-strong` を指定する。ASCII高速版はRelease 0.2の配布対象外。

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

公開EXEの照合には、Releaseから取得したファイルを指定する。旧リリース0.1の比較値は[初期の検証記録](security-verification-2026-11-29.md)を参照。

## 3. 静的解析・回帰テスト

日本語曜日版の公開前検証では、`-fanalyzer` に対応するGCCを使用する。分析用オブジェクトは作業用に限る。

```powershell
& $gcc -std=c11 -Wall -Wextra -Wformat=2 -Werror=format-security -fanalyzer -finput-charset=UTF-8 -c get_time_sendinput_win_wchar.c -o wchar_analyze.o
if ($LASTEXITCODE -ne 0) { throw 'Static analysis build failed' }
& $gcc -std=c11 -Wall -Wextra -O2 -finput-charset=UTF-8 -fstack-protector-strong tests/wchar_input_test.c -o wchar_input_test.exe -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
.\wchar_input_test.exe
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
```

コンパイラ診断とテスト結果を確認する。比較用のEXEは同じツールチェーンと設定でビルドし、容量・依存DLL・主要入力先での動作を比べる。[入力回帰手順](wchar-regression.md)

スタック保護の確認には、検査対象と同じソースとコンパイラオプション（`-O2 -fstack-protector-strong` を含む）で `-S` を指定し、出力したアセンブリで `__stack_chk_guard` の参照と `__stack_chk_fail` の呼び出しを確認する。

## 4. 配布ゲート

1. 検証対象の `main` のコミットと作業ツリーを確認し、GCCの絶対パス、バージョン、ターゲット、ビルドコマンドを記録する。
2. 単体テストとファジングに合格し、GCC `-fanalyzer` が診断なしで終了することと、スタック保護が生成されることを確認する。
3. 最終配布EXEをビルドし、そのファイルでGUI基本操作と、Chrome／EdgeでIME半角・全角の実入力回帰を確認する。[GUI確認手順](gui-implementation.md#次回リリースのgui確認手順) · [入力回帰手順](wchar-regression.md)
4. 最終配布EXEそのものをPE検査し、ASLR・NX・再配置、依存DLL一覧、容量、SHA-256を記録する。[PE検査・ハッシュ](#2-pe検査ハッシュ)
5. 所有者の公開承認を受け、検査とハッシュ取得を済ませた同じEXEをGitHub Releaseへアップロードする。ZIPにも同じEXEを入れる。再ビルドした場合は新しいEXEで手順3〜4をやり直す。
6. 公開後のEXEのSHA-256を照合する。リリースノートにハッシュとソースコミットを掲載し、署名がなければ未署名であることを記載する。

## 5. GitHubの管理

通常は作業ブランチとPRを使い、`main` への反映と公開は[セキュリティ方針](../SECURITY.md)に従う。Rulesetによる直接push・force push・削除の制限、アプリの最小権限、二要素認証、Private vulnerability reportingは所有者が管理する。

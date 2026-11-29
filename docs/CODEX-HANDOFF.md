# 日本語曜日版の保守引継ぎ

## 基準

- 開発と保守の基準は `main`。公開済みバイナリの基準は [Release 0.2](https://github.com/imagawatatsuya/sendinput-timestamp-output/releases/tag/0.2)。
- 設定GUIは `main` に統合済み。`feature/timestamp-settings` は開発履歴を保持するブランチ。
- 所有者はWindows実機のChrome／Edgeで、IME半角・全角の入力回帰試験に合格したと確認している。試験の記録とバイナリのハッシュは[検証記録](gui-verification.md)を参照。

## 保守作業

1. 作業ツリーと取得元を確認し、最新の `main` を元に作業ブランチを作る。ローカルの変更を保全する。
2. 日本語曜日版は `get_time_sendinput_win_wchar.c` 1本で製品EXEをビルドする。Windows標準API・通常権限を使い、起動時の固定待機、Unicode送信、中断時のキー解放を保つ。
3. 設定はEXEと同じ信頼済みフォルダに保存する固定12バイトの `timestamp.cfg`。通常起動、`--settings`、未知の引数の経路を分け、GUIからAlt+TabやSendInputを呼ばない。
4. [GUI実装・テスト手順](gui-implementation.md)と[入力回帰手順](wchar-regression.md)に従い、対象変更を検証する。EXE、ユーザー設定、テスト成果物、認証情報をコミットしない。
5. 次の版を公開するときは[配布ゲート](security-hardening.md#4-配布ゲート)に従う。統合・タグ作成・公開の承認は[セキュリティ方針](../SECURITY.md)に従う。

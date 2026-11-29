# タイムスタンプ入力

## 初心者向けの使い方

Windows 11（64ビット）で、入力欄に現在の日付と時刻を入れるツールです。インストールは不要です。

### 1. ZIPをダウンロードして展開する

1. [Windows用ZIPをダウンロード](https://github.com/imagawatatsuya/sendinput-timestamp-output/releases/latest/download/sendinput-timestamp-output-windows-x64.zip)します。
2. ダウンロードしたZIPを右クリックし、**すべて展開** を選びます。「ドキュメント」など、書き込みできる場所に展開してください。
3. 展開したフォルダーを開きます。次の2つのファイルを同じフォルダーに置いて使います。

   | やりたいこと | 開くファイル |
   | --- | --- |
   | 日付と時刻を入力する | `get_time_sendinput_win_wchar.exe` |
   | 設定画面を開く | `タイムスタンプ設定.cmd` |

### 2. 日付と時刻を入力する

1. エクスプローラーで展開したフォルダーを開いておきます。
2. ChromeやEdgeなどで、入力したい欄をクリックします。最初は、送信や保存を伴わない入力欄で試してください。
3. エクスプローラーに切り替え、`get_time_sendinput_win_wchar.exe` をダブルクリックします。アプリが直前のウィンドウに戻り、初期設定では `2026/11/29(日) 18:00:00` のように入力します。

別の場所に入力された場合は、入力欄をクリックしてからEXEを開くまでの間、ほかのウィンドウを挟んでいないか確認してください。日本語入力の変換中は、変換を確定してから起動してください。

### 3. 設定画面で出力の書式を変える

展開したフォルダーで **`タイムスタンプ設定.cmd`** をダブルクリックします。Windowsの表示設定によっては「タイムスタンプ設定」と表示されます。

設定画面では、西暦・和暦、曜日、日付と時刻の形式、ゼロ埋めを選べます。和暦の初年を「令和元年」のように表示したい場合は、**暦・年号** で **和暦**、**和暦の初年** で **元年** を選びます。現在日時と1桁日時の例をプレビューで確認し、**保存して閉じる** を押してください。

設定はEXEの隣の `timestamp.cfg` に保存されます。保存エラーが出る場合は、自分でファイルを書き込めるフォルダーにEXEを置いてください。

## 新しい版に更新する

設定画面を閉じてから、同じフォルダーに置いたEXEを新しい版で上書きします。`timestamp.cfg` を残すと設定を引き継げます。同じフォルダーにある `タイムスタンプ設定.cmd` もそのまま使えます。[更新用のEXEをダウンロード](https://github.com/imagawatatsuya/sendinput-timestamp-output/releases/latest/download/get_time_sendinput_win_wchar.exe)

## 関連リンク

- [リリース情報](https://github.com/imagawatatsuya/sendinput-timestamp-output/releases/latest)
- ソースからビルドする方へ。[ビルド手順](docs/security-hardening.md#1-ビルド)にはASCII高速版の手順もあります。
- 貼り付け先を自分で選びたい場合。[クリップボードに日時をコピーする姉妹ツール](https://github.com/imagawatatsuya/get-timestamp-clipboard-exe)

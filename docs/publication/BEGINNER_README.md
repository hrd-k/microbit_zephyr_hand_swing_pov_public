# micro:bit 手振り POV はじめてガイド

この作品は、micro:bit v2 を左右に振ると、16×13 ドットの絵が残像で見える
POV（Persistence of Vision）作品です。付属の確認済み HEX とブラウザーの
Web アプリだけで使えます。Zephyr や NCS を用意してビルドする必要はありません。

## 用意するもの

- micro:bit v2
- データ通信できる USB ケーブル
- USB 電源、またはモバイルバッテリー
- Web Serial に対応したブラウザー（Chrome / Edge などの対応状況は使用する
  ブラウザーの説明を確認してください）

この ZIP の [`firmware/zephyr.hex`](firmware/zephyr.hex) は、この案内に対応する
確認済み HEX です。ファイルの SHA-256 は
[`firmware/zephyr.hex.sha256`](firmware/zephyr.hex.sha256) と照合できます。
2026年12月5日、配布HEXの書き込み、Web Serial接続、文字「A」の送信、
ACK,SAVED、手振り表示、完全電源断後の復元を実機で確認したとの報告を受けています。
これは個々のPC・ブラウザーやすべての文字の表示を保証するものではありません。

## 使い方

1. micro:bit v2 に確認済み HEX を書き込みます。USB ケーブルで接続し、表示された
   micro:bit ドライブへ HEX をコピーする方法が一般的です。配布HEXの
   実機書き込みは確認済みですが、個別の書き込み操作方式までは限定していません。
2. [`webapp/index.html`](webapp/index.html) を含む `webapp/` フォルダーをローカル HTTP サーバーで配信し、表示されたページを
   開きます。`file://` で直接開かないでください。Python がある場合は、ZIPを
   展開した場所で次を実行します。

   Windows PowerShell の例:

   ```powershell
   cd webapp
   py -m http.server 8000
   ```

   `py` が使えない場合は、Python がインストールされていれば
   `python -m http.server 8000` を試してください。Python がない場合は、先に
   Python を用意するか、別のローカル HTTP サーバーを使ってください。macOS/Linux
   では `python3 -m http.server 8000` が一般的です。

   ブラウザーで `http://localhost:8000/` を開きます。Web Serial には対応ブラウザーと
   HTTPS または localhost の安全なコンテキストが必要です。
3. USB で micro:bit v2 を接続し、Web アプリの接続ボタンを押します。
4. Bitmap のグリッドを描くか、glyph（文字）やギャラリーから絵を選びます。
   glyph とギャラリーの内容は Web アプリに含まれています。フォントの帰属と
   ライセンスは [`webapp/FONT_ATTRIBUTION.md`](webapp/FONT_ATTRIBUTION.md) と
   [`licenses/MPLUS_LICENSE_E`](licenses/MPLUS_LICENSE_E) を確認できます。
5. 「この絵を送る」を押します。
6. デバイスから `ACK,SAVED`（画面では `SAVED`）が届くまで待ちます。`SAVED` を
   確認する前に電源を抜かないでください。
7. 人や物にぶつからない、周囲に十分な空間のある安全な場所で、micro:bit を振ります。
   強く振りすぎず、ストラップなどで落下しないようにしてください。

## 電源を切った後

保存内容を復元するときは、次の順番です。

**POWER ON → RESET → SWING**

電源を入れ、micro:bit の RESET を一度押し、その後に振ります。再書き込みや
mass erase で保存内容が消える場合があります。JSON を PC に保存しただけでは、
micro:bit の Flash 保存にはなりません。

## ライセンス

作者所有ソフトウェアのライセンスは、同梱の [`LICENSE`](LICENSE)（MIT）です。
配布価格は FREE です。第三者のフォント由来データには別の条件があるため、
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) も確認してください。

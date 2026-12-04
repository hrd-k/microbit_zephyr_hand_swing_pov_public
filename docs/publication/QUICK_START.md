# クイックスタート

この作品は micro:bit v2 を手で振り、16×13 ドットの絵を残像で表示します。基本操作に Zephyr のビルド環境は必要ありません。

## 手順

1. 確認済みの `firmware/zephyr.hex` をダウンロードし、SHA-256 を確認します。
2. micro:bit v2 をデータ通信できる USB ケーブルで接続します。
3. micro:bit v2 を USB で接続し、通常の micro:bit の HEX 書き込み手順（表示された
   micro:bit ドライブへ `firmware/zephyr.hex` をコピーする方法など）を使います。
   2026年12月5日に、配布HEXでの実機書き込みから保存・復元までPASSしたと
   報告されています。特定の書き込み操作方式までは個別に検証していません。
4. `webapp/` をローカル HTTP サーバーで配信し、表示された URL を開きます。`file://` で直接開かないでください。
5. Web Serial の接続ボタンを押し、ブラウザーから micro:bit を選びます。
6. グリッド、glyph、またはギャラリーから絵を選びます。
7. 「この絵を送る」を押します。
8. デバイスから `SAVED`（`ACK,SAVED`）が届くまで待ちます。保存前に電源を抜かないでください。
9. 人や机にぶつからない安全な場所で振ります。

保存した内容の復元は **POWER ON → RESET → SWING** です。RESET なしの復元は保証していません。

Web Serial には対応ブラウザーと HTTPS または `localhost` の安全なコンテキストが必要です。USB の充電専用ケーブルは使わないでください。ローカル HTTP サーバーの例を使うには Python がインストールされている必要があります。Windows では PowerShell で `webapp` フォルダーへ移動して実行できます。

```powershell
cd webapp
py -m http.server 8000
# py がない環境では python -m http.server 8000
```

`py` も `python` も使えない場合は、Python を用意するか、別のローカル HTTP
サーバーを使ってください。macOS/Linux では `python3 -m http.server 8000` が一般的です。

JSON エクスポートは PC の編集データです。micro:bit の Flash に保存するには Web Serial で送信し、`SAVED` を確認します。JSON を保存しただけでは電源断後の復元データになりません。再書き込みで保存内容が消える場合もあります。

### 何が確認済みか

- 一般的なボード操作、USB 接続、対応ブラウザーの利用は、micro:bit の一般的な案内に基づく説明です。
- この firmware については、`ACK,SAVED`、glyph、ギャラリー、電源断後の
  **POWER ON → RESET → SWING** が確認対象の動作です。既存の独立 Target Build
  結果は再利用しますが、この作業で新しい Target Build や書き込みは実行しません。
- 2026年12月5日、配布HEX書き込み、Web Serial接続、文字「A」の送信、
  `ACK,SAVED`、手振り表示、完全電源断後の **POWER ON → RESET → SWING**
  は実機PASSと報告されています。全297項目の実機表示は確認していません。

この実機PASSは確認済みの1台・1環境での結果です。ほかの環境での結果を
一律に保証するものではありません。

glyph の再生成は初心者向け手順ではありません。確認済みの glyph は配布 ZIP に含まれており、再生成には別途承認済み PixelMplus checkout が必要です。

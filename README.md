# microbit_zephyr_hand_swing_pov

これは、micro:bit v2 を手で左右に振ると、LED に描いた絵や文字が空間に
見える hand-swing POV（残像表示）プロジェクトです。加速度センサーから
振りの周期と位相を推定し、振りに同期して 5×5 LED マトリクスの表示を
更新します。

## できること

- micro:bit v2 の 16 列 × 13 行 Bitmap を編集する。
- Web app の Bitmap Editor で点を描き、ギャラリーや文字（Latin、数字、
  記号、日本語）を選ぶ。
- 1 枚のフレームを送信する。
- 1〜4 枚のフレームを選び、HOLD 値付きのアニメーションとして送信する。
- 受信、公開、Flash 保存完了（`ACK SAVED`）を確認する。
- STOP で物理表示を暗くし、RESUME で認証済み RAM 内容を再利用する。
- 電源断後に保存済み内容を復元する（保存完了を確認してから電源を切る）。

文字の表示は、1 文字を 16×13 の Bitmap にラスタライズして行います。
WEB4 の文字スクロールは **DEFERRED（未実装）** です。任意の Bitmap が
すべての振り方で同じように見えること、各中間イベントが肉眼で見えること、
および一般的な光学品質は保証しません。

## 必要なもの

- micro:bit v2 と USB ケーブルまたはモバイルバッテリー
- 加速度センサーを内蔵した micro:bit v2
- 対応する Zephyr RTOS / nRF Connect SDK ビルド環境
- Web Serial 対応ブラウザー（Web app を使う場合）

ファームウェアの対象ボードは `bbc_microbit_v2` です。Zephyr がセンサー、
GPIO、表示、Flash を管理し、実行時の振り同期には micro:bit の加速度
センサーを使います。

## まず試す

1. [docs/publication/BUILD_AND_FLASH.md](docs/publication/BUILD_AND_FLASH.md) を
   読み、対応ファームウェアを用意する。
2. [webapp/README.md](webapp/README.md) に従って `webapp/` を HTTP で配信し、
   Web Serial 対応ブラウザーで開く。
3. Bitmap を描くか、ギャラリーまたは文字を選び、micro:bit に接続する。
4. 1 枚または 1〜4 枚のアニメーションを送信する。
5. `ACK SAVED` を確認する。電源断後の標準手順は
   **POWER ON → RESET → SWING** です。

## 開発・ビルド

実際の環境に合う Zephyr/NCS セットアップを確認してから、公開用の再現
手順は [docs/publication/BUILD_AND_FLASH.md](docs/publication/BUILD_AND_FLASH.md)
を参照してください。ビルド設定、対象ボード、保存用 overlay の選択を
混同しないでください。未確認の環境向けコマンドはここでは保証しません。

## ライセンスと第三者資料

このリポジトリの作者所有ソフトウェアは [MIT License](LICENSE) です。
配布価格は **FREE** で、教育目的の自由な配布を想定しています。MIT は
商用利用と再配布を許可します。

PixelMplus/M+ のフォント由来 Bitmap は第三者資料であり、作者が所有する
ものとして扱いません。著作権表示と M+ FONT LICENSE は
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) と
[webapp/FONT_ATTRIBUTION.md](webapp/FONT_ATTRIBUTION.md) を参照してください。
Zephyr、nRF Connect SDK、その依存コンポーネントはこの MIT 表示とは別の
ライセンスと配布条件に従います。

## 公開版の実機スモークテストとWebアプリ

2026年12月5日、配布HEXを使った文字「A」の送信・保存・手振り表示・電源断後復元が
実機でPASSしました（[確認範囲](PUBLIC_STARTER_SMOKE.md)）。

Webアプリはリポジトリ内の [`webapp/`](webapp/) が正本です。
GitHub Pages用に同一内容を [`docs/`](docs/) に配置しています。
Pagesを有効化する場合は **main /docs** を公開元に選択してください。
GitHub PagesでのWeb Serial利用には対応ブラウザーとHTTPSが必要です。

初回公開でWEB4の文字スクロールは未実装です。

# Build and Flash

初心者は確認済み HEX を使うため、Zephyr/NCS は不要です。Dev Container をクイックスタートの書き込み手段として扱わず、既存の開発設定も変更しません。

## v0.42 Target Build の設定（開発者向け）

- Board: `bbc_microbit_v2`
- NCS: `v2.6.1` (`west.yml`)
- Zephyr: `v3.5.99-ncs1-1`（既存の確認記録）
- Zephyr SDK: `0.17.4` (installed in the approved local build environment)
- overlay: `overlays/web5_persistence.overlay`
- configuration: `conf/web5_persistence.conf` と `tests/target/prod_b3/resource_stack.conf`

必須設定:

```text
M6_PRODUCT_RUNTIME=VRES13_PROD_B3
M6_VRES13_WEB3=ON
M6_VRES13_WEB2=OFF
M6_VRES13_WEB5_PERSISTENCE=ON
```

既に Zephyr/NCS をローカルに用意した環境での例です。まず repo と build を明示し、
必要な環境変数とローカルモジュールのパスを設定してください。

```sh
export repo="$PWD"
export build="$repo/build/web5_persistence"
export ZEPHYR_BASE="/workspaces/zephyr"
export ZEPHYR_SDK_INSTALL_DIR="/opt/toolchains/zephyr-sdk-0.17.4"
export ZEPHYR_MODULES="/workspaces/modules/hal/cmsis;/workspaces/modules/hal/nordic;/workspaces/modules/hal/st"
mkdir -p "$build"
```

`repo` はこのソースツリー、`build` は空でもよい専用のビルドディレクトリに置き換えます。
`ZEPHYR_BASE`、`ZEPHYR_SDK_INSTALL_DIR`、`ZEPHYR_MODULES` は実際に存在する承認済み
ローカルパスへ置き換えてください。これはクロス PC の環境構築を検証した手順ではありません。
公開 ZIP には、west import を直接 CMake が試みる環境向けの最小 `no_west` import guard が含まれます。

```sh
PYTHONPATH="$repo/tests/target/prod_b3/no_west" ZEPHYR_BASE="$ZEPHYR_BASE" \
cmake -S "$repo" -B "$build" -GNinja -DBOARD=bbc_microbit_v2 \
  -DM6_PRODUCT_RUNTIME=VRES13_PROD_B3 -DM6_VRES13_WEB3=ON -DM6_VRES13_WEB2=OFF \
  -DM6_VRES13_WEB5_PERSISTENCE=ON \
  -DDTC_OVERLAY_FILE="$repo/overlays/web5_persistence.overlay" \
  -DZEPHYR_MODULES="$ZEPHYR_MODULES" \
  -DUSER_CACHE_DIR="$build/.cache" -DEXTRA_CONF_FILE="$repo/tests/target/prod_b3/resource_stack.conf" \
  -DCMAKE_C_FLAGS=-Werror
cmake --build "$build"
```

`ZEPHYR_MODULES` は CMake のセミコロン区切りで CMSIS、Nordic、ST HAL の実在するローカルパスを指定します。上記の設定は、この作業で確認済みの構成値と既存 runner の構成を明示したものです。クロス PC の環境構築、書き込み方法、復旧手順は人間の検証が必要です。この作業ではハードウェアへ書き込みません。

確認済み HEX の SHA-256:

`924800fbe8ffde1c82abe41489adc1a69aba1e2848e7ea4b95a63f0db27d0d07`

ビルド後の `zephyr/zephyr.hex` と比較し、違えば配布候補にしません。通常の復元は **POWER ON → RESET → SWING** です。Flash は再書き込みや mass erase で消える場合があります。

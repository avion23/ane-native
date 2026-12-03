# SDK をビルドしてテストする

`ane_native` ターゲットは、[`src/ane.cpp`](../../src/ane.cpp) から C ABI をビルドします。C++17 ラッパは[ヘッダオンリー](../../include/ane/ane.hpp)で、同じ ABI を使用します。ビルドは、ツリー内とインストール先の両方で `ane::ane_native` をエクスポートします。

## ビルドオプション

| CMake 設定 | スタンドアロン時のデフォルト | 効果 |
|---|---|---|
| `BUILD_SHARED_LIBS` | Off | 静的アーカイブではなく dylib をビルドします。 |
| `ANE_BUILD_EXAMPLES` | On | C と C++ のすべての[演算子の例](README.md#個別の演算子を実行する)をビルドします。`add_subdirectory` で取り込まれた場合のデフォルトは off です。 |
| `BUILD_TESTING` | On | 有効化されている例も含め、トップレベルの SDK テストを登録します。 |
| `ANE_BUILD_DIAGNOSTICS` | Off | コンパイラとランタイムの診断ツールをビルドし、トップレベルのテストビルドに回帰ケースを登録します。 |
| `ANE_BUILD_BENCHMARKS` | Off | ネイティブの[推論ベンチマーク](#画像分類のベンチマーク)をビルドします。モデルを取得したり、CTest を登録したりはしません。 |

ライブラリだけをビルドするには、`BUILD_TESTING` と `ANE_BUILD_EXAMPLES` を off にします。インストールにはテストや例の実行ファイルは含まれません。

## テストを実行する

対象の Mac で、ソースディレクトリから次のコマンドを実行します。

```sh
CC=/usr/bin/clang CXX=/usr/bin/clang++ cmake -S . -B build/check -DCMAKE_BUILD_TYPE=Release
cmake --build build/check
ctest --test-dir build/check --output-on-failure
```

1つのグループだけを実行するには、対応する `-L` フィルタを追加します。

| フィルタ | 確認内容 |
|---|---|
| `-L unit` | [プリフライトとグラフ構築](../../tests/unit/preflight.c)が、ANE にアクセスせずに MIL テキスト、重みレコード、形状エラー、ビルダのライフタイムを確認します。 |
| `-L integration` | デバイス上で [C セッションのライフサイクル](../../tests/integration/session.c)、[テンソルレイアウトと転送](../../tests/integration/tensors.cpp)、[プロシージャリンク](../../tests/integration/procedures.cpp)、[matmul と合成グラフ](../../tests/integration/matmul.cpp)を確認します。`integration.graph` は、重み付きグラフ、行分割グラフ、名前付き中間出力、転置、ブロードキャストを CPU の結果と照合します。 |
| `-L smoke` | 各[演算子の例](README.md#個別の演算子を実行する)がスタンドアロンの C または C++ アプリケーションとして実行され、出力を確認します。`ANE_BUILD_EXAMPLES=ON` が必要です。 |

各統合テストの実行ファイルは、`./build/check/tests/ane_test_procedures` のように直接実行もできます。CTest は1回のテスト実行内でデバイス上のケースを直列化します。あるビルドツリーのテストを終えてから、別のビルドツリーのテストを開始してください。

## リリース候補を確認する

レビュー済みのチェックアウトがある物理 Apple silicon Mac 上で実行します。

```sh
./release.sh --check
```

このスクリプトはクリーンな Release ビルドを行い、unit、integration、example の各テストを実行します。その後、静的 SDK をインストールし、そのインストールに対して各言語の独立したアプリケーションをビルドして実行します。ベンチマークハーネスはコンパイルしますが、モデルの取得やレイテンシ計測は行いません。失敗するとチェックは停止します。成功してもタグ作成やリリース公開は行われません。

[パッケージング CI](../../.github/workflows/ci.yml) は、プルリクエストと `main` への push に対して、GitHub ホストの arm64 macOS ランナーで `./release.sh --check-package` を実行します。同じターゲットをビルドし、オフラインのプリフライトとグラフテストを実行して、両方のインストール済み利用側プログラムをリンクします。CI が緑なのはパッケージングの確認であり、推論の確認ではありません。公開リポジトリのランナー一覧には物理 Mac を入れないでください。[GitHub のセルフホストランナーガイダンス](https://docs.github.com/en/actions/reference/security/secure-use#hardening-for-self-hosted-runners)では、信頼できないプルリクエストがそこで処理をスケジュールできてはいけない理由を説明しています。

## ソースリリースを公開する

物理 Mac で、レビュー済みの変更を先に `main` にコミットして push します。リポジトリオーナーの Git 認証情報を使い、`origin` が `paoloanzn/ane-native` を指すようにします。`origin/main` の先頭にあるクリーンなチェックアウトで実行します。

```sh
./release.sh v0.1.0-alpha
```

数値部分は [`CMakeLists.txt`](../../CMakeLists.txt) の `project(VERSION)` と一致している必要があります。GitHub のプレリリースではサフィックスを付け、通常リリースでは省略します。スクリプトは、その正確なコミットのアーカイブに対して[ハードウェアチェック](#リリース候補を確認する)を実行します。それらに合格した場合だけ、チップと macOS ビルドを記録した注釈付きタグを作成し、**そのタグだけ**を push します。Mac には GitHub ランナーはインストールされていないため、push 後はオフラインにできます。

[Release ワークフロー](../../.github/workflows/release.yml)は、リポジトリオーナーが push した新しいバージョンタグを受け付けます。GitHub ホストの Mac がバージョンとパッケージを再確認し、別の公開ジョブが注釈付きタグを検証してソースアーカイブをアップロードします。リリースノートには、SHA-256、`FetchContent` の例、メンテナが記録したハードウェア、そのタグでのベンチマークレポートが含まれます。リポジトリがプライベートの間は、アセットのダウンロードにリポジトリアクセス権が必要です。

ハードウェアテストが失敗した場合、タグは作成されません。push に失敗した場合は、タグの push を再試行する前に `git show v0.1.0-alpha` で残っているローカルタグを確認してください。ホスト側 CI が失敗した場合、タグは存在しますがリリースは公開されません。一時的な失敗なら Actions で再実行し、コードの修正が必要ならタグを動かさず、新しいバージョンまたはプレリリースサフィックスを使ってください。

## 画像分類のベンチマーク

macOS 15 以降、Apple Command Line Tools、CMake、[uv](https://docs.astral.sh/uv/) を備えた Apple silicon Mac で実行します。

```sh
./benchmarks/run.sh --setup  # Once: fetch and verify the trained weights and three photos, then export the model.
./benchmarks/run.sh          # Offline: print median latency for the same crops on each implementation.
```

実行が成功するたびに、[ベンチマーク結果](../../benchmarks/README.md)がターミナル出力と同じ入力を再実行するコマンドで置き換えられます。セットアップ時や失敗した実行では、以前のレポートがそのまま残ります。

[ワークロード](../../benchmarks/workload.py)は、異なる 224×224 のクロップを作成し、元の FP32 PyTorch モデルで1,000個すべての参照ロジットを計算します。Python はタイミングループの外で入力と参照回答を準備します。

3つの経路はすべて同じ FP16 MobileNetV2 エクスポートを使います。**Core ML CPU** は Core ML を CPU に限定します。**Core ML CPU + ANE** は CPU と Neural Engine を許可し、GPU を除外します（`MLComputeUnitsCPUAndNeuralEngine`）。Core ML が各演算をどこで実行するかを選択し、ベンチマークはその配置を計測しません。**ane-native** はグラフを Neural Engine へ直接投入します。

[ネイティブハーネス](../../benchmarks/mobilenet_v2.mm)は各モデルを1回だけロードし、3回のウォームアップ予測を捨て、どの実装を最初に実行するかをローテーションします。クロックは正規化済みホストテンソルで開始し、スコアが呼び出し側バッファへコピーされた時点で停止します。各スコアは有限で参照値から 0.25 以内、二乗平均平方根誤差は最大 0.05、予測クラスは参照の最良ロジットから 0.1 以内でなければなりません。失敗した実装は時間ではなく `INVALID` を出力し、コマンドは非ゼロで終了します。これは推論レイテンシであり、ImageNet の精度、カメラから画面までのレイテンシ、エネルギー消費ではありません。

## ハードウェアとコンパイラの診断を実行する

ベースモデルの Apple M4 と macOS ビルド `25G241` に固有の観察結果を確認するには、別の診断ビルドを使います。異なるチップや OS ビルドは、SDK の回帰ではなく **skipped**（終了コード `77`）として報告されます。

```sh
cmake -S . -B build/diagnostics -DCMAKE_BUILD_TYPE=Release -DANE_BUILD_DIAGNOSTICS=ON
cmake --build build/diagnostics --target ane_compiler_plans ane_runtime_characterization
ctest --test-dir build/diagnostics -L diagnostic --output-on-failure
```

[`ane_compiler_plans`](../../diagnostics/compiler_plans.cpp) は、オフラインコンパイラの出力を比較し、選択したライブプログラムを確認します。ライブケースでは、コンパイル済みバイナリではなく元の MIL を送信します。[`ane_runtime_characterization`](../../diagnostics/runtime_characterization.cpp) は、量子化や累積などの数値挙動を確認します。タイミングやシステム全体のエネルギー・トラフィック測定は手動モードであり、SDK の合格基準ではありません。利用できる実験は、どちらのツールでも `--help` で確認できます。たとえば `./build/diagnostics/ane_runtime_characterization accumulation` は累積チェックだけを実行します。

`./build/diagnostics/ane_compiler_plans matmul-plans` は、同じ 768×768 FP16 matmul を2つの L2 バジェットでコンパイルします。検証済みビルドでは、直接のオフラインコンパイラは異なるタスクストリームを出力します。インメモリ記述子経路は両方のバジェットで同じ DRAM 推定値を報告し、両方のセッションが正しい結果を生成します。どちらの観察結果からも、物理的なタイル高は確認できません。この診断は、SDK の[グラフレベルの行分割](api-guide.md#出力行を分割する)とは別です。

## インストール済みパッケージを確認する

[利用側プロジェクト](../../tests/consumer/CMakeLists.txt)は、アプリケーションと同じように `find_package` を呼びます。C だけを使うアプリケーションで C++ ランタイムが必要になる場合も含め、欠けている推移的依存関係を検出できるよう、言語ごとに1回構成します。

```sh
prefix="$PWD/build/check-prefix"
cmake --install build/check --prefix "$prefix"
CC=/usr/bin/clang cmake -S tests/consumer -B build/check-c -DANE_CLIENT_LANGUAGE=C -DCMAKE_PREFIX_PATH="$prefix"
cmake --build build/check-c
ctest --test-dir build/check-c -L consumer --output-on-failure
CXX=/usr/bin/clang++ cmake -S tests/consumer -B build/check-cpp -DANE_CLIENT_LANGUAGE=CXX -DCMAKE_PREFIX_PATH="$prefix"
cmake --build build/check-cpp
ctest --test-dir build/check-cpp -L consumer --output-on-failure
```

静的ライブラリと共有ライブラリについて、それぞれ別のビルドディレクトリとインストールディレクトリで繰り返します。サニタイザを有効にしたビルドでは `-DCMAKE_BUILD_TYPE=Debug` を使い、`CMAKE_C_FLAGS` と `CMAKE_CXX_FLAGS` の両方に `-fsanitize=address,undefined -fno-omit-frame-pointer` を設定します。そのビルドで `ctest` を実行してください。別のアプリケーションを静的アーカイブにリンクする場合は、アプリケーション側でも同じサニタイザフラグを有効にします。

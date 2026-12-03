# ane-native をインストールしてリンクする

このガイドでは、インストール済み SDK に対してスタンドアロンアプリケーションをビルドします。Apple silicon Mac、Apple Command Line Tools、CMake 3.21 以降が必要です。C インターフェースは C だけで書かれたアプリケーションでも利用できます。C++ ラッパには C++17 が必要です。プロジェクトに Objective-C のソースやプライベートフレームワークのヘッダは必要ありません。

## 1. ローカルプレフィックスへインストールする

SDK のソースディレクトリから実行します。次の手順のため、このシェルでは `sdk_prefix` を設定したままにしてください。

```sh
sdk_prefix="$PWD/build/sdk-prefix"
CC=/usr/bin/clang CXX=/usr/bin/clang++ cmake -S . -B build/sdk -DCMAKE_BUILD_TYPE=Release
cmake --build build/sdk
cmake --install build/sdk --prefix "$sdk_prefix"
```

これにより、ライブラリ、ヘッダ、CMake パッケージが `sdk_prefix` の下にインストールされます。デフォルトでは静的ライブラリがビルドされます。代わりに dylib をインストールするには、別のビルドディレクトリを `-DBUILD_SHARED_LIBS=ON` で構成し、別のプレフィックスへインストールしてください。

## 2. C アプリケーションを作成する

アプリケーションのディレクトリで、[`examples/graph/matmul.c`](../../examples/graph/matmul.c) を `main.c` としてコピーします。同じディレクトリに次の `CMakeLists.txt` を置いてください。

```cmake
cmake_minimum_required(VERSION 3.21)
project(matrix_app LANGUAGES C)
find_package(ane-native 0.1 CONFIG REQUIRED)
add_executable(matrix_app main.c)
target_link_libraries(matrix_app PRIVATE ane::ane_native)
```

アプリケーションのディレクトリから実行します。

```sh
CC=/usr/bin/clang cmake -S . -B build -DCMAKE_PREFIX_PATH="$sdk_prefix"
cmake --build build
./build/matrix_app
```

```text
A x B = [19 22; 43 50]
```

C++ アプリケーションの場合は、[`examples/graph/matmul.cpp`](../../examples/graph/matmul.cpp) を `main.cpp` として使い、`LANGUAGES C` を `LANGUAGES CXX` に、`main.c` を `main.cpp` に変更します。新しいビルドディレクトリを `CXX=/usr/bin/clang++` で構成してください。リンク先のターゲットが C++17 の要件とリンク依存関係を提供します。

CMake が `ane-native` を見つけられない場合は、`CMAKE_PREFIX_PATH` が SDK のソースやビルドディレクトリではなく**インストールプレフィックス**を指しているか確認してください。あるいは、C/C++ プロジェクトのサブディレクトリとしてソースを使うこともできます。`add_subdirectory(path/to/ane-native)` は、`find_package` を使わずに同じ `ane::ane_native` ターゲットを定義します。

## 3. 計算内容を変更する

C の例では、`shape = {.m = 2, .n = 2, .k = 2}` が行優先の `[2,2]` 行列の積を要求しています。`lhs` と `rhs` は書き込み可能な入力を示し、スロット `0` が唯一の出力です。SDK は密な `float` 配列とモデルの FP16 テンソルの間で相互変換します。

C++ の例では、単位行列を `rhs` として2回目の評価を実行します。書き込むのは新しい右側オペランドだけです。2番目の出力 `A x I = [1 2; 3 4]` から、セッションが再コンパイルなしで `lhs` を保持していることが分かります。MIL を書かずに積へバイアスと活性化関数を追加するには、[グラフを構築](api-guide.md#mil-を書かずにグラフを構築する)してください。プログラムを自分で書きたい場合は、[独自の MIL テキストを開き](api-guide.md#mil-プログラムを開く)ます。入力の書き込みと結果の読み出しは同じ手順です。

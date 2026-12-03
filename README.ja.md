# ane-native
[English](README.md)

ane-native は、C または C++17 から Apple Neural Engine (ANE) 上で推論を実行します。計算の記述方法は用途に合わせて選べます。

- **MIL を書かない方法:** 行列乗算、加算、ReLU などの演算から [C または C++ でグラフを構築](examples/graph/)します。SDK が MIL (Model Intermediate Language) を生成し、必要な重みもパックします。
- **MIL を使う方法:** [独自の MIL テキスト](examples/mil/)と必要な重みを渡します。すでにプログラムがある場合や、max pooling のようにグラフビルダが公開していない演算が必要な場合はこちらを使います。

どちらの経路でも Apple のコンパイラを使用し、同じ種類のセッションが返ります。入力を書き込み、評価し、出力を読み出すという流れです。セッションを再利用すれば、再コンパイルせずに新しい入力を実行できます。

## 最初の推論を実行する

Apple Command Line Tools と CMake 3.21 以降をインストールした Apple silicon Mac で、リポジトリのルートから実行します。

```sh
CC=/usr/bin/clang CXX=/usr/bin/clang++ cmake -S . -B build/sdk -DCMAKE_BUILD_TYPE=Release
cmake --build build/sdk
./build/sdk/ane_matmul_cpp
```

```text
A x B = [19 22; 43 50]
A x I = [1 2; 3 4]
```

[C++ の例](examples/graph/matmul.cpp)では、`A` を一度だけ書き込み、2回目の評価では右側の行列だけを変更しています。[C の例](examples/graph/matmul.c)は最初の積を計算します。どちらも MIL を書く必要はありません。

## 同じ演算を2つの方法で試す

これらの例は、同じ2つのベクトルを加算します。一方は [C のグラフビルダ](examples/graph/add.c)を使い、もう一方は [C++ から手書きの MIL](examples/mil/add.cpp)を開きます。どちらの方法も、どちらの言語でも利用できます。

```sh
./build/sdk/ane_add_c
./build/sdk/ane_add_cpp
```

どちらも `A + B = [5, 0, 3, 5]` と出力します。より大きなグラフとしては、[重みを使う C++ の例](examples/graph/relu.cpp)が `relu(XW + bias)` を1回の評価で計算します。`./build/sdk/ane_relu_cpp --mil` を実行すると、推論を実行せずに生成された MIL を表示できます。全一覧は[例のインデックス](docs/ja/README.md#個別の演算子を実行する)を参照してください。

完全な学習済み分類器については、[最新の MobileNetV2 ベンチマーク結果](benchmarks/README.md)を見るか、お使いの Mac で[ベンチマークを実行](docs/ja/development.md#画像分類のベンチマーク)してください。

## プロジェクトで使用する

[Releases](https://github.com/paoloanzn/ane-native/releases) からバージョンを選び、アプリケーションターゲットを定義した後の `CMakeLists.txt` に、そのリリースの `FetchContent` スニペットをコピーします。`my_app` は自分のターゲット名に置き換えてください。CMake はソースアーカイブをリリースの SHA-256 と照合し、アプリケーションと一緒に SDK をビルドします。個別のインストールは不要です。

ローカルにインストールしたい場合は、[上記](#最初の推論を実行する)の手順で SDK をビルドしてからインストールします。

```sh
cmake --install build/sdk --prefix "$PWD/build/sdk-prefix"
```

そのディレクトリを `CMAKE_PREFIX_PATH` に指定してアプリケーションを構成し、C または C++ で同じターゲットをリンクします。

```cmake
find_package(ane-native 0.1 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE ane::ane_native)
```

[Getting started](docs/ja/getting-started.md)では、完全な利用側プロジェクトを順に作成します。[API ガイド](docs/ja/api-guide.md)では、カスタムモデル、テンソルレイアウト、プロシージャ間リンク、エラー処理を説明します。ヘッダとビルドオプションについては[ドキュメントインデックス](docs/ja/README.md)を参照してください。

ランタイムは macOS のプライベートフレームワーク `AppleNeuralEngine.framework` を使用します。検証済み構成は M4、macOS 26.7.1 (25G241)、Apple clang 21.0.0 です。

## ライセンスとコントリビューション

ane-native は [BSD 3-Clause License](LICENSE) の下で公開されています。コントリビューションを歓迎します。プルリクエストを送る前に、変更内容について issue で相談してください。詳しくは [CONTRIBUTING.ja.md](CONTRIBUTING.ja.md) を参照してください。

## コントリビューター

<a href="https://github.com/paoloanzn/ane-native/graphs/contributors">
  <img src="https://contrib.rocks/image?repo=paoloanzn/ane-native" alt="コントリビューター" />
</a>

## スター履歴

<a href="https://star-history.com/#paoloanzn/ane-native&Date">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://api.star-history.com/svg?repos=paoloanzn/ane-native&type=Date&theme=dark" />
    <source media="(prefers-color-scheme: light)" srcset="https://api.star-history.com/svg?repos=paoloanzn/ane-native&type=Date" />
    <img alt="スター履歴のグラフ" src="https://api.star-history.com/svg?repos=paoloanzn/ane-native&type=Date" />
  </picture>
</a>

# ane-native SDK ドキュメント

まず[最初の推論](../../README.ja.md#最初の推論を実行する)でローカルビルドを確認してください。その後、目的に応じたガイドを選んでください。

| 目的 | ガイド |
|---|---|
| SDK をインストールしてアプリケーションにリンクする | [Getting started](getting-started.md) |
| MIL を書かずに演算を組み合わせて重みをパックする | [グラフビルダ](api-guide.md#mil-を書かずにグラフを構築する) |
| 独自の MIL テキストと任意の重みを実行する | [MIL プログラムを開く](api-guide.md#mil-プログラムを開く) |
| どちらの方法でも入力を準備して結果を読み出す | [書き込み・評価・読み出し](api-guide.md#書き込み評価読み出し) |
| 失敗した呼び出しを診断する | [ステータスと回復](api-guide.md#ステータスと回復) |
| ライブラリをビルドし、テストを実行し、インストールを確認する | [開発](development.md) |
| 物理 Mac で候補を確認し、バージョンを公開する | [リリースチェック](development.md#リリース候補を確認する) · [ソースリリースを公開する](development.md#ソースリリースを公開する) |

## 個別の演算子を実行する

[クイックスタートのビルド](../../README.ja.md#最初の推論を実行する)の後、`./build/sdk/ane_<operator>_c` または `./build/sdk/ane_<operator>_cpp` を実行します。まず `add` から始めると、手書き MIL の有無で同じ計算を比較できます。各実行ファイルは出力を確認し、不一致なら非ゼロで終了します。

| 演算子 | MIL を書かない方法（[グラフ](../../examples/graph/)） | 手書き [MIL](../../examples/mil/) | 期待される結果 |
|---|---|---|---|
| `add` | [C](../../examples/graph/add.c) | [C++](../../examples/mil/add.cpp) | どちらも `[5, 0, 3, 5]` |
| `matmul` | [C](../../examples/graph/matmul.c) · [C++](../../examples/graph/matmul.cpp) | — | `[19 22; 43 50]`。その後 C++ では左側入力を再利用して `A × I` を計算 |
| [`binary_point`](api-guide.md#アキュムレータの小数点位置を設定する) | [C](../../examples/graph/binary_point.c) · [C++](../../examples/graph/binary_point.cpp) | — | M4 で小数部を4、6、31ビットにすると、各行の平均は順に `[0, 1]`、`[0.0625, 1]`、`[0.0625, inf]` |
| `relu` | [C++: `relu(XW + bias)`](../../examples/graph/relu.cpp) | [C: `relu(x)`](../../examples/mil/relu.c) | 重み付きグラフでは `[0 4; 3 0]`、ReLU 単体では `[0, 0, 0, 3]` |
| `reduce_sum` | — | [C](../../examples/mil/reduce_sum.c) · [C++](../../examples/mil/reduce_sum.cpp) | `sum([1, -2, 3, 4]) = 6` |
| `max_pool` | — | [C](../../examples/mil/max_pool.c) · [C++](../../examples/mil/max_pool.cpp) | `max_pool(2x2, stride 2) = [9 -2; 8 10]` |

[C ヘッダ](../../include/ane/ane.h)には、セッションハンドル、記述子、ステータスコードが定義されています。[C++17 ラッパ](../../include/ane/ane.hpp)は、セッションの自動クリーンアップと例外を追加します。

# コントリビューション

ane-native へのコントリビューションに関心を持っていただきありがとうございます。

## 問題の報告

issue を開く前に、重複を避けるため既存の issue を検索してください。バグを報告するときは、次を含めてください。

- 問題の明確な説明
- 再現手順。できれば小さなグラフまたは MIL プログラム
- 期待される動作と実際の動作
- チップ、macOS のバージョンとビルド、コンパイラバージョン
- 関連するログやエラーメッセージ

認証情報、アクセストークン、その他の機密情報は絶対に含めないでください。

## 変更を先に相談する

新しい機能、演算子、動作変更に取りかかる前に、その内容を説明する [issue を開いて](https://github.com/paoloanzn/ane-native/issues)ください。先に方針を合わせるためです。誤字やドキュメントの小さな修正は、直接プルリクエストに進んで構いません。

## 開発環境のセットアップ

ane-native には、Apple silicon Mac、Apple Command Line Tools、CMake 3.21 以降が必要です。

```sh
git clone https://github.com/paoloanzn/ane-native.git
cd ane-native
CC=/usr/bin/clang CXX=/usr/bin/clang++ cmake -S . -B build/check -DCMAKE_BUILD_TYPE=Release
cmake --build build/check
```

ビルドオプションについては、[SDK をビルドしてテストする](docs/ja/development.md)を参照してください。

## 変更を加える

1. リポジトリをフォークし、デフォルトブランチからブランチを作成します。
2. 変更は焦点を絞り、関係のないリファクタリングは避けます。
3. 周囲のコードのスタイルに従います。
4. 動作が変わる場合はテストを追加または更新します。
5. お使いの Mac でチェックを実行します。

   ```sh
   ctest --test-dir build/check --output-on-failure   # unit, integration, and example tests
   ./release.sh --check                                 # fresh build, tests, and installed consumers
   ```

   CI は GitHub ホストの Mac で `./release.sh --check-package` だけを実行します。これはパッケージングとオフラインテストを確認するもので、Neural Engine 上の推論は確認しません。そのため、お使いの Mac から得られるオンデバイスの結果が重要です。

## プルリクエスト

プルリクエストを開くときは次を守ってください。

- 明確で説明的なタイトルを付ける。
- 何を、なぜ変更したのかを説明する。
- 関連する issue にリンクする。
- チップと macOS バージョンを含め、どのように変更をテストしたかを記載する。
- 各プルリクエストは1つの論理的な変更に限定する。
- プロジェクトが警告なしでビルドでき、すべてのテストに合格することを確認する。

> [!NOTE]
> AI が生成したプルリクエスト説明や差分を、十分に確認せずに提出しないでください。提出するすべての内容を理解し、検証する責任はコントリビュータにあります。

コントリビューションを提出することで、リポジトリの [BSD 3-Clause License](LICENSE) の下でライセンスされることに同意したものとみなされます。

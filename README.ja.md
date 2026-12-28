# JPEGView-nt

[![English](https://img.shields.io/badge/lang-English-blue)](README.md)
[![日本語](https://img.shields.io/badge/lang-日本語-red)](README.ja.md)
[![Release](https://img.shields.io/github/v/release/TheMRVX/jpegview-nt)](https://github.com/TheMRVX/jpegview-nt/releases/latest)
[![License](https://img.shields.io/github/license/TheMRVX/jpegview-nt)](LICENSE)
[![Build](https://github.com/TheMRVX/jpegview-nt/actions/workflows/build-release-x64.yml/badge.svg)](https://github.com/TheMRVX/jpegview-nt/actions/workflows/build-release-x64.yml)

JPEGView-nt は、Windows 向けの軽量で高速な画像ビューアです。本リポジトリ（`TheMRVX/jpegview-nt`）は、[sylikc/jpegview](https://github.com/sylikc/jpegview) の `v1.3.46.0` / `master` から 120 コミット先行している [aviscaerulea/jpegview-nt](https://github.com/aviscaerulea/jpegview-nt) のフォークです。対応形式と表示速度を強化し、HEIC/HEIF と SVG の表示に対応しています。AVX2 命令とマルチスレッド処理によって大きな画像でも待たずに閲覧できます。

変更履歴の詳細は [CHANGELOG.txt](CHANGELOG.txt) を参照してください。

## 機能

- 対応形式：JPEG、PNG、WebP、HEIC/HEIF/HIF、AVIF、JPEG XL、SVG、ICO/WMF/EMF、カメラ RAW など 23 拡張子を内蔵対応
- 高速表示：SIMD 演算、マルチスレッド処理、先読みキャッシュの組み合わせによる表示の高速化
- 画像調整：シャープネス、色調、コントラスト、回転、遠近補正を表示したまま適用
- スライドショー：フォルダ内の画像を連続再生
- ポータブル動作：インストール不要で、展開したフォルダのまま実行可能
- 多言語 UI：29 言語に対応し、Windows のロケールを自動判定

### 対応画像形式

| 区分 | 形式 |
| --- | --- |
| 一般 | JPEG（jpg, jpeg, jfif）、PNG（APNG を含む）、GIF、BMP、TIFF |
| 新しい形式 | WebP、JPEG XL、HEIF/HEIC/HIF、AVIF、QOI |
| ベクタ | SVG、SVGZ |
| その他 | TGA、PSD/PSB、ICO、WMF、EMF |
| カメラ RAW | DNG、CR2/CR3、NEF、ARW、ORF、RW2、RAF ほか |
| WIC 経由 | WDP、HDP、JXR |

カメラ RAW の詳細な対応機種は [LibRaw supported cameras](https://www.libraw.org/supported-cameras) を参照してください。上記以外の形式も、Windows が対応していれば Windows Imaging Component 経由で表示します。

### フォーク系譜と主な変更点

`TheMRVX/jpegview-nt` → [aviscaerulea/jpegview-nt](https://github.com/aviscaerulea/jpegview-nt) からフォーク → [sylikc/jpegview](https://github.com/sylikc/jpegview)（`v1.3.46.0` / `master`、コミット `efd55a1`）からフォーク。

| 分類 | 内容 |
| --- | --- |
| 表示形式 | SVG/SVGZ の表示に対応。HEIC は読み込みに失敗すると Windows 標準の機能で再試行 |
| 高速化 | AVX2 命令の有効化、並列処理の上限を 64 スレッドへ拡大、メモリ確保の高速化 |
| 依存ライブラリ | libjpeg-turbo、libwebp、libjxl、libheif、LibRaw などを最新版へ更新 |
| 言語方針 | ドキュメント・INI テンプレート・スクリプト・ソースコメントの第一言語は英語（[README.md](README.md)）、日本語は第二言語として保持（`README.ja.md`、`CLAUDE.ja.md`、`src/JPEGView/Config/doc/JPEGView.ja.ini`） |

## インストール

### 動作要件

- Windows 10/11 の 64bit 版
- AVX2 に対応した CPU

### 手順

#### リリースの ZIP から

[リリースページ](https://github.com/TheMRVX/jpegview-nt/releases/latest) から ZIP をダウンロードします。次に任意の場所へ展開します。展開したフォルダの `JPEGView.exe` をそのまま実行できます。

初期状態では設定を実行ファイルと同じフォルダへ保存するため、書き込みできない `Program Files` 配下には置かないでください。

#### 上流フォークの Scoop バケット（aviscaerulea/jpegview-nt）

以下の Scoop バケットは `TheMRVX/jpegview-nt` ではなく、上流フォークの `aviscaerulea/jpegview-nt` ビルドを配布しています。

```shell
scoop bucket add aviscaerulea https://github.com/aviscaerulea/scoop-bucket
scoop install jpegview-nt
```

## 使い方

`JPEGView.exe` に画像ファイルをドラッグするか、エクスプローラの「プログラムから開く」で `JPEGView.exe` を選ぶと画像を表示します。表示した画像と同じフォルダ内の画像を、そのまま順に閲覧できます。

主なキー操作は次のとおりです。

| 操作 | 動作 |
| --- | --- |
| ← / → | 前後の画像へ移動 |
| マウスホイール | 前後の画像へ移動 |
| Space | 画面に合わせる表示と等倍表示の切り替え |
| Ctrl + ↑ / ↓ | 拡大、縮小 |
| F11 | 全画面表示の切り替え |
| Ctrl + N | ナビゲーションパネルの表示切り替え |
| Ctrl + C | 画像をクリップボードへコピー |
| Ctrl + S | 画像を保存 |

回転、クロップ、傾き補正などの編集パネルは、画面下部のナビゲーションパネルから開きます。

## 設定

設定は実行ファイルと同じフォルダの `JPEGView.ini` に保存します。各設定項目のコメントは英語が標準で、日本語コメント版リファレンスは `doc/JPEGView.ja.ini`（`src/JPEGView/Config/doc/JPEGView.ja.ini`）に保持しています。

| 項目 | 内容 |
| --- | --- |
| `StoreToEXEPath` | 設定の保存先。true で実行ファイルと同じフォルダ、false でユーザのアプリデータフォルダ |
| `CPUCoresUsed` | 画像処理に使う CPU コア数。0 で自動検出（論理コア数、または 1〜64） |
| `ReadAheadBuffers` | 先読みバッファ数（2〜8、デフォルト 5）。大きいほど連続閲覧が速くなり、メモリ使用量が増える |
| `Language` | UI の言語。auto で Windows のロケールに追従 |

キーの割り当ては、同じフォルダの `KeyMap.txt` で変更します。

## 制限事項

- 配布は 64bit 版のみで、32bit 版と MSI インストーラは提供しない
- AVX2 に対応しない CPU では起動できない
- 実行ファイルにコード署名がないため、初回起動時に SmartScreen の警告が出る
- SVG に埋め込んだ写真などの画像は、安全のため表示しない
- 同梱ドキュメント（`doc` フォルダ）はフォーク元のもので、本フォークの変更点は反映していない

## ドキュメントとガバナンス

本リポジトリは Spec-Driven Development（SDD）および Docs-as-Code 構成を採用しています。

- [AGENTS.md](AGENTS.md) — ガバナンス、ビルドコマンド、運用境界
- [docs/specs/PRODUCT-SPEC.md](docs/specs/PRODUCT-SPEC.md) — プロダクト仕様・Non-Goals・受け入れ基準
- [docs/specs/TECHNICAL-SPEC.md](docs/specs/TECHNICAL-SPEC.md) — 技術仕様・同梱ライブラリ一覧・性能設計
- [docs/architecture/SYSTEM-ARCHITECTURE.md](docs/architecture/SYSTEM-ARCHITECTURE.md) — Mermaid C4 図と読み込みパイプライン
- [docs/decisions/](docs/decisions/) — MADR v4.0.0 アーキテクチャ決定記録（ADR）
- [docs/plans/PLAN.md](docs/plans/PLAN.md) — 現在のタスク実行計画

## ライセンス

本体は GNU General Public License v2 以降（GPL-2.0-or-later）です。詳細は [LICENSE](LICENSE) と [COPYING.txt](COPYING.txt) を参照してください。

同梱するサードパーティライブラリとそのライセンスは [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) にまとめ、各ライセンス全文を [licenses/](licenses/) に収録しています。libheif、libde265、LibRaw は LGPL のため、静的リンクせず DLL として配布しています。利用者はこれらの DLL を差し替えられます。

## ビルド環境

- OS：Windows 11
- コンパイラ：Visual Studio 2019 以降（VC++ ツールチェーン）
- ビルドツール：[Task](https://taskfile.dev/)
- 実行環境：PowerShell 7 (pwsh)

## ビルド方法

### ビルド手順

PowerShell（pwsh）で以下を実行する。`build.ps1` が Visual Studio の開発環境を読み込むため、事前の有効化は要らない。

```powershell
# ビルド
task build

# リリースビルド（zip パッケージ付き）
task release

# ビルド成果物のクリーニング
task clean
```

### 成果物

- ビルド：`out/tally.exe`
- リリース：`out/tally-{version}-x64.zip`（version は `git describe` の値から先頭の `v` を除いたもの）

## テスト方法

### 自動テスト

`tally_test.cpp` が `spec.md` の要件を番号ごとに確かめる。

```powershell
task test
```

- 要件のテストを書くとき、名前に要件の番号を含める
- テストは `tally.cpp` を直接取り込み、HKCU を一時キーへ、WASAPI を偽物へ差し替える

### 実機での動作確認

実機のデバイスを使う検出は自動テストの対象外なので、ビルドした `out/tally.exe` を次の状態で実行して確かめる。

| カメラ | マイク | 標準出力 | 終了コード |
| --- | --- | --- | --- |
| OFF | OFF | `idle` | `1` |
| ON | OFF | `meeting` | `0` |
| OFF | ON | `meeting` | `0` |
| ON | ON | `meeting` | `0` |

`--verbose` を付けると、`Microphone in use` と `Camera in use` の `YES` と `NO` で、どちらを検出したかが分かる。

## リリース方法

1. `task test` が全件通ることを確かめる（GHA はテストを実行しない）
2. `gh-release` スキルでリリースする（main とタグの push から Scoop bucket の更新まで行う）

`task release` は手元に ZIP を作るだけで、公開はしない。

## デバッグ

レジストリの状態を直接確認する場合:

```powershell
# マイクの使用状況
reg query "HKCU\SOFTWARE\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore\microphone" /s

# カメラの使用状況
reg query "HKCU\SOFTWARE\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore\webcam" /s
```

`LastUsedTimeStop` が `0x0` のエントリがあれば、そのアプリがデバイスを使用中。

## 参考

- README.md
- constitution.md
- spec.md

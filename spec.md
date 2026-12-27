# tally 仕様

tally は、マイクかカメラが使用中かを調べて Web 会議中かどうかを判定し、結果をほかのスクリプトへ返す CLI ツールだ。
導入の手順と使い方は [README.md](README.md) に書く。

## 機能

要件は EARS 形式で書き、接頭辞と連番を振る。一度振った番号は変えず、削除した番号は欠番のまま残す。

| 接頭辞 | 機能のまとまり |
| --- | --- |
| `DET` | 使用状況の判定 |
| `OUT` | 判定結果の出力 |
| `OPT` | オプション |
| `ERR` | 調べられないときの動作 |

### 使用状況の判定

tally は 2 つの情報源を使う。

- 利用記録：Windows がアプリごとに残す、マイクとカメラの使用状況（CapabilityAccessManager レジストリ）
- 録音セッション：Windows のオーディオ機能（WASAPI）が管理する、有効な録音デバイスごとの使用状況

利用記録の場所は次のとおりで、パッケージアプリは直下に、デスクトップアプリは `NonPackaged` の下に記録を持つ。
使用終了時刻は値 `LastUsedTimeStop`（`REG_QWORD`）で、使用中は `0` になる。

```text
HKEY_CURRENT_USER\SOFTWARE\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore\microphone
HKEY_CURRENT_USER\SOFTWARE\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore\webcam
```

- DET-1：使用終了時刻が `0` のアプリが利用記録にあるとき、tally はそのデバイスを使用中と判定する
- DET-2：利用記録のどのアプリの使用終了時刻も `0` でないとき、tally は利用記録ではそのデバイスを未使用と判定する
- DET-3：利用記録でマイクが未使用のとき、tally は動作中の録音セッションがあればマイクを使用中と判定する
- DET-4：動作中の録音セッションがシステムサウンドだけのとき、tally はマイクを未使用と判定する
- DET-5：利用記録でマイクが使用中のとき、tally は録音セッションを調べずに判定する

録音セッションを調べるのは、仮想オーディオデバイスの使用が利用記録に残らない場合があるためだ。
カメラは利用記録だけで判定する。
tally は起動ごとに 1 回だけ判定し、常駐や監視をしない。

判定には次の制限がある。

- 会議以外の使用（音声の録音など）でも会議中と判定する
- 排他モードの録音は、録音セッションに現れない場合がある
- プライバシー設定でデバイスへのアクセスを禁じたアプリの使用は、正しく検出できない場合がある

### 判定結果の出力

- OUT-1：マイクかカメラが使用中のとき、tally は標準出力に `meeting` を出力し、終了コード `0` で終了する
- OUT-2：マイクもカメラも未使用のとき、tally は標準出力に `idle` を出力し、終了コード `1` で終了する

終了コード `2` はエラーのために予約した値で、現在は返さない。

### オプション

- OPT-1：`--verbose` を指定したとき、tally は利用記録で使用中のデバイスとアプリを、1 件 1 行で標準エラー出力に出力する
- OPT-2：`--verbose` を指定したとき、tally はマイクとカメラの判定結果を `YES` か `NO` で標準エラー出力に出力する
- OPT-3：`--verbose` を指定して録音セッションでマイクの使用を検出したとき、tally はプロセス ID を標準エラー出力に出力する
- OPT-4：`--verbose` を指定しないとき、tally は標準エラー出力に何も出力しない
- OPT-5：`--help` か `-h` を指定したとき、tally は判定せずにヘルプを標準出力に出力し、終了コード `0` で終了する
- OPT-6：不明な引数を指定した場合、tally はその引数を無視して判定する

`--verbose` の出力例を示す。

```text
Device in use: webcam by NonPackaged\C:#Program Files#Example#Meeting.exe
WASAPI: Active capture session detected (PID: 4321)
Microphone in use: YES
Camera in use: YES
```

録音セッションについての行は `WASAPI: ` で始まる。
この行は調査用で、`WASAPI: ` に続く文言は予告なく変わることがある。

### 調べられないときの動作

- ERR-1：デバイスの利用記録がない場合、tally は利用記録ではそのデバイスを未使用と判定する
- ERR-2：アプリの使用終了時刻を読めない場合、tally はそのアプリを飛ばしてほかのアプリを調べる
- ERR-3：録音デバイスの一覧を取得できない場合、tally は録音セッションではマイクを未使用と判定する
- ERR-4：一部の録音デバイスか録音セッションを調べられない場合、tally はそれを飛ばして残りを調べる
- ERR-5：`--verbose` を指定して録音デバイスの一覧を取得できない場合、tally はその旨を標準エラー出力に出力する

調べられないときも終了コードは `0` か `1` で、呼び出し元は失敗を終了コードでは区別できない。

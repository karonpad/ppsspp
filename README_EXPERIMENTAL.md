# PPSSPP Experimental VSH

PPSSPPをベースに、PSPファームウェア（VSH/XMB）と複数の仮想ストレージ環境の実験・検証を行う非公式派生プロジェクトです。

An unofficial experimental fork of PPSSPP for PSP firmware (VSH/XMB) testing, independent NAND and Memory Stick profiles, and extended save-state management.

- 開発ブランチ / Development branch: `experimental-vsh`
- 独自機能のバージョン / Experimental revision: **v0.7**（ビルド・実機検証中 / testing pending）
- [独自変更履歴 / Experimental changelog](CHANGELOG_EXPERIMENTAL.md)
- [本家README / Upstream README](README.md)

## 主な独自機能 / Features

| 機能 / Feature | 仕様 / Specification |
| --- | --- |
| 初期FW起動 / Early firmware boot | FW 1.00以降のVSH起動試行を許可 |
| NAND slots | 最大999、名前付け・直接選択 |
| Memory Stick slots | 最大999、名前付け・独立したデータと設定 |
| Combo profiles | NANDとメモステの組み合わせを最大999件登録 |
| Save states | 1ゲーム・1メモステあたり最大999枠、10件単位のページ、番号ジャンプ、保存済み一覧、最新・空きスロットへの移動 |
| Virtual Memory Stick | 1〜16,384 GiB（16 TiB）の仮想容量設定、XMB容量報告の拡張 |
| Android coexistence | Normal系APKは独立したアプリID `org.ppsspp.experimentalvsh` を使用 |

## 容量報告 / Capacity reporting

「PSPファームウェア（XMB）」の管理画面で容量をGiB単位で指定できます。メモステごとの設定として保存する設計です。

- **従来互換 / Legacy**: 従来の固定容量報告を維持。
- **XMBのみ拡張 / XMB only**（標準）: XMBの容量報告を拡張し、ゲームには従来互換の容量範囲を適用。
- **全ソフトで拡張 / All software**: ゲームにも拡張容量を報告する実験的モード。既存のゲーム別互換処理は維持。

設定容量の事前確保は行いません。実際の書き込みはホストの空き容量に依存します。実空き容量を取得できない場合は仮想空き容量を報告します。旧FW・ゲーム側の整数演算や表示上限により、大容量の正常認識は保証されません。セーブデータ用APIの容量報告には約2 TiBの上限があります。

## Build (Android)

一般の利用者は本リポジトリを自身のGitHubアカウントへフォークし、`experimental-vsh` ブランチを取得してください。フォーク時に既定ブランチだけをコピーする設定は解除してください。

1. 自分のフォークで GitHub Actions を有効化。
2. **Manual Generate Android APK** ワークフローの **Run workflow** を選択。
3. Branch: `experimental-vsh`
4. Build Variant: `NormalDebug`
5. ビルド成功後、実行履歴の Artifacts からAPKを取得。

手動実行には対象リポジトリへの書き込み権限が必要です。一般利用者が本リポジトリのActionsを実行する必要はありません。フォーク側のビルドは本リポジトリから独立しています。

修正後のビルドは古い実行の再実行ではなく、新規の Run workflow を使用してください。

## ゲーム別コンビグループ / Per-game combo binding

ゲーム一覧でタイトルを長押しして詳細画面を開き、「ゲーム別コンビグループ」から登録済みコンビを選択できます。「現在の環境を使用」で指定を解除できます。

通常のPSPゲームID（4英字・5数字）ごとに共通管理領域に保存し、メモステを切り替えても指定を維持します。通常のゲーム一覧・詳細画面から起動する際、指定のNAND・メモステが異なる場合は確認画面を表示し、既存の安全なコンビ切り替え処理で再起動します。再起動後はもう一度ゲームを選択してください。現在の組み合わせが一致していれば再起動しません。

コンビ定義を削除した場合は起動を止め、ゲーム詳細で再指定または解除してください。番号への参照なので、コンビの再登録や変更は紐付け先にも反映されます。アプリ起動時の直接ブート、XMB内のゲーム起動、実行中のUMD交換はこの段階では対象外です。保存ファイルのコピー・削除は行いません。

## Androidストレージ一覧の互換オプション / Optional storage listing compatibility

v0.6.6のNormalDebug APKのみ、Android 11以降で「すべてのファイルへのアクセス」をユーザーが任意で許可できます。通常は許可不要で、従来のSAFを使用します。一覧取得が0件になる端末での検証用です。

1. APKを上書きインストールし、Android設定の「特別なアプリアクセス」→「すべてのファイルへのアクセス」から PPSSPP Experimental VSH を選び、必要な場合のみ許可。
2. アプリを完全終了して再起動し、セーブデータ・FWを再検索。
3. 診断表示の `full=on treeGrant=yes` と `A3full` の件数を確認。

許可は共有ストレージ全体への広い権限を持つため、必要な場合だけ有効化してください。アプリは自動で権限を要求せず、追加の一覧経路は既存の永続読み取り許可のあるSAFツリー内に限定し、各ファイルもSAFで確認します。元の保存先やファイルは変更しません。許可はAndroid設定から撤回できます。NormalReleaseなどにはこの追加権限を宣言しません。

実機での復旧は未検証。Google Playでの配布用設定ではありません。

## 注意事項 / Disclaimer

- 本プロジェクトはPPSSPP公式版ではありません。実験的な機能はビルド・動作・互換性を保証しません。
- PSPファームウェアやゲームは同梱しません。利用者が適法に入手したファイルを使用してください。
- NAND、メモステ、ステートセーブ等の重要データは事前にバックアップしてください。
- v0.6.2では既存ステートの認識・ロードと新規保存の実機成功報告があります。XMBの実空き容量報告も実機報告あり。v0.6.3のNAND検出改善、v0.6.4のAndroid一覧取得フォールバック、および16 TiB設定の互換性は未検証です。

## License & Credits

Based on [PPSSPP](https://github.com/hrydgard/ppsspp), created by Henrik Rydgård and contributors.

PPSSPP is licensed under GPL-2.0-or-later. See [LICENSE.TXT](LICENSE.TXT) and the original copyright and third-party notices for details. The original README and license files are retained.

Thanks to the PPSSPP developers and contributors.

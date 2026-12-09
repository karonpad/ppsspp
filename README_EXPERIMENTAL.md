# PPSSPP Experimental VSH

PPSSPPをベースに、PSPファームウェア（VSH/XMB）と複数の仮想ストレージ環境の実験・検証を行う非公式派生プロジェクトです。

An unofficial experimental fork of PPSSPP for PSP firmware (VSH/XMB) testing, independent NAND and Memory Stick profiles, and extended save-state management.

- 開発ブランチ / Development branch: `experimental-vsh`
- 独自機能のバージョン / Experimental revision: **v0.7.4**（ビルド・実機検証中 / testing pending）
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

## スロット上限 / Slot limits

「設定 → システム → PSPファームウェア（XMB）」の「スロット上限設定」で、NAND・メモステ・コンビの新規作成番号上限、1ゲームあたりの起動プロファイル登録数、ステートセーブ枠数を個別に1〜999へ設定できます。初期値は999です。NAND・メモステ・コンビ・ゲーム別プロファイルの上限は基準PSPフォルダ内の共通設定（2記録ジャーナル）として保持し、ステート枠数は従来通りメモステごとのppsspp.iniで管理します。

上限縮小はデータの削除・移動・改名を行いません。NAND・メモステ・コンビの既存枠は上限外でも選択・編集・参照可能です。NANDの前後ボタンは設定範囲内を移動します。ゲーム別プロファイルは既存登録数が上限を超えても起動・編集できますが、追加はできません。ステートセーブはポーズメニューのページ・番号指定・空き検索を新しい範囲に制限し、既存ファイルを残します。上限を戻せば再表示できます。セーブ管理画面は枠数に関係なくファイルを列挙します。

上限設定はテキスト入力対応の環境で利用可能。v0.7.3のビルド・実機検証は未確認です。

## 名前付きステートとファイル指定 / Named and external save states

ポーズメニューで現在のスロットに名前を付けて保存、保存済みスロットの名前の変更・解除が可能です。保存済み一覧にも名前と日時を表示します。名前は既存のスロット付属ファイルで管理します。

Androidではファイル名と保存先を指定して通常の `.ppst` を保存し、ファイル指定で読み込めます。スロット数とは独立した保存方法で、Androidのドキュメントピッカーと保存先の権限に従います。外部ファイルにはスロットのサムネイル・名前・undoは付属しません。XMB・通信・Hardcoreなどの既存制限は維持します。読み込みは対応ゲーム起動中に行います。保存失敗時に空または不完全な外部ファイルが残ることがあります。

コンビ登録・改名では番号と名前を別々に入力し、新規枠の上限超過を事前に案内します。

## 容量報告 / Capacity reporting

「PSPファームウェア（XMB）」の管理画面で容量をGiB単位で指定できます。メモステごとの設定として保存する設計です。

- **従来互換 / Legacy**: 従来の固定容量報告を維持。
- **XMBのみ拡張 / XMB only**（標準）: XMBの容量報告を拡張し、ゲームには従来互換の容量範囲を適用。
- **全ソフトで拡張 / All software**: ゲームにも拡張容量を報告する実験的モード。既存のゲーム別互換処理は維持。

設定容量の事前確保は行いません。実際の書き込みはホストの空き容量に依存します。実空き容量を取得できない場合は仮想空き容量を報告します。旧FW・ゲーム側の整数演算や表示上限により、大容量の正常認識は保証されません。セーブデータ用APIの容量報告には約2 TiBの上限があります。

## 独自About・バージョン管理 / Build identity

メインメニューの「Experimental VSHについて」（縦画面は情報アイコン）で独自版、本家Gitバージョン、Androidバージョン名・コード、コミット、ブランチ、ビルド種別、構成日時（UTC）、Actions実行IDを確認・共有できます。本家クレジットも維持します。

Normal系APKの独自版とバージョンコードは `EXPERIMENTAL_VERSION.txt` が正本です。v0.7.4は130000074（v0.7.3の130000073より大きい値）。次の公開版ではコードを必ず増加させます。同一リビジョンの再ビルドは同一コードで、コミットとActions実行IDで区別します。従来のANDROID_VERSION_NAME/CODE指定はNormal系には適用しません。他フレーバーは従来方式です。

手動ビルドのAPK・アーティファクト名に独自版（Normal系）、種別、コミット、実行番号と再実行番号を含めます。日時はCMakeの構成時刻で、インストール日時ではありません。未埋め込み情報は不明と表示します。既存の署名・アプリID・保存形式は維持します。ビルド・実機検証は未確認です。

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

ゲーム一覧でタイトルを長押しし、ゲーム詳細の「起動プロファイルを追加」から既存コンビを選択します。1ゲーム最大999件。同じコンビを別の用途名で複数登録でき、用途名（1〜180 UTF-8バイト）、1行メモ（最大512 UTF-8バイト）、順序、既定指定を個別に編集できます。登録済み一覧の * は既定、> は前回選択です。

起動方式は「現在の環境」「毎回選択」「既定」「前回選択」の4つ。初回登録は既定方式、2件目の追加時に既定方式なら毎回選択へ切り替えます（あとから変更可能）。前回選択は指定環境でゲームの起動を開始する直前に記録し、実際の起動成功を保証する記録ではありません。前回がなければ既定を使用します。

通常のPSPゲームID（4英字・5数字）ごとに共通管理領域に保存。v0.7の単一指定を読み取り、変更時に別の2記録ジャーナルへ保存します。古い単一指定ファイルは削除しません（旧版へ戻すと古い指定が適用されます）。

通常のゲーム一覧・詳細画面から起動する際、指定環境が異なれば確認後に再起動し、ゲームを再選択します。毎回選択モードでは再起動後も同じ用途を選択してください。現在の組み合わせが一致していれば再起動しません。

登録解除ではゲーム別の紐付けだけを変更し、コンビ本体・NAND・メモステ・セーブデータは削除しません。コンビ定義がない場合は対象の起動を止めます。コンビ番号への参照なのでコンビの再登録や変更は紐付け先にも反映されます。アプリ起動時の直接ブート、XMB内起動、実行中UMD交換、自動再起動後のゲーム起動は対象外です。Androidビルド・実機動作は未検証です。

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

# PPSSPP Experimental VSH — Changelog

独自開発ブランチ `experimental-vsh` の変更履歴です。本家のバージョン番号・更新履歴とは別に管理します。以下のバージョンは独自機能の開発上の区分であり、GitタグやAPKの正式リリースを示すものではありません。

## v0.7.4 — Named and External Save States

### Added
- 現在の枠の名前付き保存、名前変更・解除、保存済み一覧の名前表示。既存の名前ファイル形式を再利用。
- Androidのファイルピッカーで保存名・保存先を指定して `.ppst` を保存し、指定ファイルを読み込む。従来のスロットとは独立。XMBなどの制限を維持。
- コンビ番号・名前の入力を分離し、新規登録上限超過を事前表示。
- 独自バージョンコード130000074。

### Status
- v0.7.3の基本動作確認報告あり。v0.7.4のビルド・実機動作は未検証。

## v0.7.3 — Adjustable Slot Limits

### Added
- NAND・メモステ・コンビの新規作成番号上限、ゲーム別プロファイル登録数、ステートセーブ枠数を1〜999で個別設定。
- 基準PSPフォルダ内の共有上限設定を2記録で保存。ステート枠数は従来のメモステ別設定を使用。
- 上限外の既存NAND・メモステ・コンビ・プロファイルは利用可能。ステートは上限を戻せばポーズメニューに再表示。既存ファイルを削除・移動しない。
- 独自バージョンコード130000073。

### Status
- v0.7.2のAndroid実機でAboutとゲーム別マルチコンビの切り替え成功報告あり。
- v0.7.3のコンパイル・実機動作・異常終了時の復旧は未検証。

## v0.7.2 — Experimental About and Build Identity

### Added
- メインメニューの独自About。縦画面は情報アイコン。本家クレジットを維持。
- 独自版、本家Git情報、Androidパッケージ情報、コミット、構成日時、Actions実行IDと共有機能。
- Normal系の独自バージョンコード130000072。以後は公開版ごとに明示的に増加。同一版の再ビルドは同一コード。
- 手動ビルドのAPK・アーティファクト名に版・種別・コミット・実行番号を追加。

### Status
- 保存形式、アプリID、署名、ストレージ処理は変更しない。Androidビルド・実機動作は未検証。

## v0.7.1 — Named Per-game Multi-combo Profiles

### Added
- 1ゲーム最大999件の起動プロファイル。同一コンビの複数登録、用途名・1行メモ・並べ替え・既定指定・登録解除。
- 現在の環境、毎回選択、既定、前回選択の4起動方式。
- v0.7の単一指定を引き継ぎ、新形式を交互の2記録で保存。旧ファイルを維持。
- 登録解除は紐付けのみ。NAND、メモステ、コンビ本体、セーブデータは変更しない。

### Status
- 異なる環境への切り替えは確認後の再起動とゲーム再選択が必要。前回選択は起動開始直前の記録であり起動成功の記録ではない。
- v0.7.1の全体ビルド・実機動作は未検証。直接ブート、XMB内起動、自動再起動後の起動は対象外。

## v0.7 — Per-game Combo Binding

### Added
- ゲーム詳細からPSPゲームIDごとに既存コンビを指定・解除。
- メモステの設定から独立した共通管理領域に指定を保存。
- ゲーム一覧・詳細から起動する際に指定環境を確認し、不一致なら確認後に再起動。再起動後はゲームを再選択。
- コンビが存在しない場合は起動を止めて再指定を案内。既存の選択ジャーナルを利用。

### Status
- 通常のPSPゲームIDが対象。直接ブート・XMB内起動・実行中UMD交換・再起動後の自動起動は未対応。
- v0.6.6ではNAND、コンビ、通常セーブ、ステート一覧の復旧を実機で確認。全ファイルアクセス権限なしでも再起動後は動作したとの報告あり。OS側の根本原因は未確定。
- v0.7のコンパイル・実機検証は未確認。

## v0.6.6 — Optional Android Storage Listing Compatibility

### Added
- NormalDebug専用の任意の全ファイルアクセス権限宣言（自動要求なし）。
- 明示的に許可され、永続読み取り権限があるSAFツリーについて、実フォルダの一覧取得とSAF個別確認を優先する互換経路。
- 選択済みツリーの境界確認、全ファイルアクセス状態とツリー権限状態の診断表示。

### Status
- v0.6.5の実機診断ではSAFの生の取得件数が0、flash0の実フォルダ検索は6件、フォントとステートは0件、JNI変換失敗は0件。Scoped Storage等の影響が疑われるが、根本原因は未確定。
- 既存ファイル・保存先・SAF権限を変更しない。ビルドと実機動作は未検証。

## v0.6.5 — SAF Listing Diagnostics

### Changed
- Androidのカーソル列を名前で取得し、列順の差による誤認識を防ぐ。
- URIのdocumentセグメントを直接判定し、対象フォルダの文書IDを明確に選択。
- SAFの各検索経路、JNI変換後の認識件数、管理画面の最終一覧件数を診断表示。
- 不完全なFW検索でフォント0件を確定値として表示しない。

### Status
- v0.6.4.1ではFW 1.00/6.61の直接検出とNAND・メモステのスロット選択が復旧したとの実機報告あり。通常のフォルダ一覧・ステート管理・コンビ一覧は未復旧。
- 本修正のビルド・実機動作は未検証。既存データの削除・移動は行わない。

## v0.6.4.1 — Build Fix

### Fixed
- スロット名フォルダの取得に Path::NavigateUp() を使用し、std::string から Path への暗黙変換によるコンパイルエラーを修正。
- Android SAF URIの親ディレクトリ取得にも対応する既存のPath APIを使用。

### Status
- ログで確認したコンパイルエラーへの修正。修正後のビルド・実機検証は未確認。

## v0.6.4 — Android Directory Listing Recovery

### Changed
- Android SAFの通常の一覧取得が空または失敗した場合、ContentResolverによる再取得、文書IDからの個別照会、アクセス可能な外部ストレージの名前一覧とSAF個別確認を順に試す。
- セーブデータ管理で一覧取得後に拡張子を照合し、再検索ボタンと保存先・検索失敗時の案内を追加。

### Status
- 通常セーブ・ステート一覧が空になる報告への対処。共通一覧処理を対象としたフォールバックであり、根本原因の確定・実機検証は未完了。
- 新しい権限要求、既存データの削除・移動、保存形式変更は行わない。

## v0.6.3 — NAND Firmware Discovery Fix

### Fixed
- NAND内の version.txt、vshmain.prx、既知のカーネル・フォントファイルを直接確認し、一覧取得だけで未インストールと判断しない。
- フォルダ検索が不完全な場合に警告を表示し、ファームウェアの自動更新・手動インストール・削除を制限。
- スロット一覧を現在の選択、選択ジャーナル、名前ファイル、コンビ定義から補完（実在確認付き）。
- ファームウェアの手動再検索ボタンを追加。

### Status
- 既存のNAND・メモステ・ステートファイルは変更しない。ビルド・実機検証は未確認。
- v0.6.2では既存ステート認識、新規保存、ロードの実機成功報告あり。XMBの実空き容量報告も確認済み。

## v0.6.2 — Save State Discovery Fix

### Fixed
- 保存済みステートの一覧取得を、ディレクトリ全体の取得とローカルのファイル名照合に変更。
- 一覧に存在しないスロットは、実際の保存先のファイルを直接確認するフォールバックを追加。
- ゲーム・メモステの切り替え時に別環境のキャッシュを再利用しないように変更。
- 保存完了時の再検索と、手動再検索ボタンを追加。

### Status
- セーブ成功通知と実ファイルが存在するにもかかわらずロードボタンが表示されない問題への対処。
- 既存の保存ファイル名・内容は変更しない。修正後のビルドと実機検証は未確認。

## v0.6.1 — Build Fix

### Fixed
- 容量報告ヘルパーで `NotifyWrite` に渡す文字列の配列型と長さを保持するよう修正。
- v0.6で発生したC++のコンパイルエラー（no matching member function for call to 'NotifyWrite'）に対処。

### Status
- 修正コミット済み。修正後のビルド・実機検証は未確認。

Commit: [15b2866](https://github.com/karonpad/ppsspp/commit/15b28662e26f39e7ed2c0956b8e82ae0d743feba)

## v0.6 — Extended Memory Stick Capacity

### Added
- 仮想メモリースティック容量を1〜16,384 GiB（16 TiB）に拡張。
- メモステごとの容量設定、XMB管理画面からの直接入力。
- 従来互換・XMBのみ拡張（標準）・全ソフトで拡張（実験的）の3モード。

### Changed
- ms0 / fatms0の容量取得処理を共通化し、従来の固定値に代わる容量報告を追加。
- メモステの使用量と取得可能な実空き容量を反映。共有NAND・別メモステの管理領域を使用量集計から除外。
- 容量集計結果を10秒間キャッシュ。容量の事前確保は行わない。

### Fixed
- セーブデータAPIの符号付き32ビットKiBフィールドを考慮し、報告値を約2 TiB以下に制限。

### Status
- v0.6のビルドでコンパイルエラーを確認。v0.6.1で修正。
- 大容量設定と旧FW・ゲームの互換性は未検証。

Commit: [f942d9a](https://github.com/karonpad/ppsspp/commit/f942d9aa684367c31071590f025d391c64cabba1)

## v0.5.1 — Extended Save States

### Added
- ステートセーブを最大999枠に拡張（新規設定は999枠）。
- 3桁表示、番号直接入力、範囲ジャンプ、保存済み一覧、最新・空きスロットへの移動。
- 既存設定から999枠に拡張する操作、日本語UI。

### Changed
- サムネイル付き一覧を1ページ最大10件に変更。
- 既存のファイル命名方式、名前変更、Undo機能を維持。

### Status
- 999枠の全機能・実機動作の検証状況は未確定。
- 起動時の固定スロット自動ロード選択肢の拡張、XMB内でのステートセーブ解禁は対象外。

Commit: [2e2f91a](https://github.com/karonpad/ppsspp/commit/2e2f91a4022542328e1881f42006a118e13ec4d3)

## v0.5 — Combo Group Management

### Added
- NANDとメモステの組み合わせを最大999件登録。
- 名前付け、選択、上書き、名前変更、削除。
- 選択した環境への再起動による一括切り替え。
- 2つの選択記録を交互に更新するジャーナル方式。

### Compatibility
- グループ削除時に参照先のNAND・メモステを削除しない。
- 通常の環境切り替えは実機報告あり。異常終了時の復元は未検証。

Commit: [a01c903](https://github.com/karonpad/ppsspp/commit/a01c90370ed43a752593a92f4e5ad1aea23a0aaa)

## v0.4 — Multi Memory Stick Support

### Added
- 最大999の独立メモステスロット。
- NAND・メモステの名前付け、番号指定、作成済み一覧。
- メモステごとのデータ・設定管理と再起動による切り替え。
- 日本語のスロット管理表示。

### Changed
- NANDを16枠から999枠に拡張。
- 既存スロットのディレクトリ名を維持。

Commits: [97369b0](https://github.com/karonpad/ppsspp/commit/97369b0cd062b53b3fc466ca4b95a31e8ac78db7), [b5bb507](https://github.com/karonpad/ppsspp/commit/b5bb50794db2ec4b1c8c42cbcdbac21700f58b0c)

## v0.3 — Multi NAND Support

### Added
- 最大16の独立NANDスロット。
- 複数FWの共存、選択・状態表示・選択状態の保存。
- 既存NANDをスロット001として維持。

Commit: [855fc4a](https://github.com/karonpad/ppsspp/commit/855fc4a187b5694d976fd627b8d25c0c6541b532)

## v0.2 — Standalone Android Application

### Added
- Normal系Android APKの独立アプリID `org.ppsspp.experimentalvsh`。
- 独自アプリ名、アプリ専用保存領域を優先。
- 本家PPSSPPとの同時インストール。

Commit: [4952558](https://github.com/karonpad/ppsspp/commit/4952558cac1bda3e19c5acbda117658bb0442cd4)

## v0.1.2 — Firmware Installation Improvements

### Fixed
- Android SAF環境のFW再インストール・上書き処理を改善。
- 検証付きコピー、既存FWバックアップ、失敗時の復元処理。
- 復元に失敗した場合にバックアップを保持。

Commit: [6e142d5](https://github.com/karonpad/ppsspp/commit/6e142d561515f28598e2bc1f51b88905bda86ae3)

## v0.1.1 — Build Improvements

### Fixed
- 廃止されたGradleバージョン取得タスクに依存しないAndroidビルド処理。
- APK成果物の収集・アップロード処理。

Commit: [2303a72](https://github.com/karonpad/ppsspp/commit/2303a72d39f9eac7ea23bc3e435ba04123dac6a7)

## v0.1 — Initial Experimental Revision

### Added
- FW 1.00以降のVSH起動試行を許可するよう制限を緩和。
- 初期PSPファームウェアの動作検証環境。

Commit: [b33c934](https://github.com/karonpad/ppsspp/commit/b33c9347dd36801dbbcd638c359c1d62152b6519)

## Planned / 未実装

- ゲーム別コンビの再起動後自動起動・直接ブート対応。
- NAND・メモステ・コンビ・ステートセーブの上限自由設定（縮小時は既存データを削除しない）。
- 任意のファイル名によるステートセーブ・ロード。
- 環境設定の分離強化。
- 一括バックアップ・復元。
- 互換性・安定性の改善。

予定は変更される場合があります。

## License

Based on PPSSPP (GPL-2.0-or-later). See [LICENSE.TXT](LICENSE.TXT).

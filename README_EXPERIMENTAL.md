# PPSSPP Extend

PPSSPPをベースに、PSPファームウェア（VSH/XMB）と複数の仮想ストレージ環境の実験・検証を行う非公式派生プロジェクトです。

An unofficial experimental fork of PPSSPP for PSP firmware (VSH/XMB) testing, independent NAND and Memory Stick profiles, and extended save-state management.

- 開発ブランチ / Development branch: `experimental-vsh-2.0`
- 独自機能のバージョン / Experimental revision: **v1.0.0-rc1**（本家v2.0.1統合・XMB ISOライブラリ / release candidate, testing pending）
- [独自変更履歴 / Experimental changelog](CHANGELOG_EXPERIMENTAL.md)
- [本家README / Upstream README](README.md)

## 本家2.0との統合 / Upstream 2.0 integration

本家正式版 v2.0.1 (267700baf996270cbc17dc8df31d6f817f6a25b2) を履歴を保持するマージで取り込んだ検証ブランチです。旧v2.0ベースのexperimental-vsh-2.0は維持します。旧版v0.8.3は experimental-vsh ブランチのまま保持します。Normal系は下記の3つの独立アプリIDで、本家・旧版および相互に共存できます。初回はアプリ専用データ（推奨初期選択）または新規の専用共有フォルダを使用し、旧版と同じ外部保存先は選ばないでください。SAF許可、データ、設定は自動移行しません。旧版のアンインストールは不要です。v0.9.4までAndroid NormalDebugの主要機能は実機成功報告あり。v0.9.5は2026-12-12（JST）にプレビュー公開済み。Full Access版の起動・復元・体感性能改善の実機報告あり。

## ゲーム別コンビ再起動診断 / Combo restart diagnostic

Androidのゲーム別コンビ自動起動では、再起動要求時とNativeInit時のユーザー・コンビ・NAND・メモステ番号、NativeShutdown完了回数とNativeInit回数を照合します。再初期化または環境が一致しない場合は予約したゲームの起動を中止します。成功時は通知を表示し、独立した「再起動診断」画面で診断結果のコピー・共有・更新ができます。横画面のメインメニュー、PSPファームウェアの環境管理ツール、About画面のリンクから開けます。Aboutのビルド情報共有から診断本文を分離しました。記録はプロセス内のみで、ファイル名・パスは含めません。ゲーム画面への起動要求の記録であり、ゲーム内の正常動作まで保証するものではありません。手動スロット切り替えは従来方式です。

コンビ新規登録上限に達した場合、番号入力の代わりに既存コンビ選択を表示します。上限外の既存コンビは保持・選択・置き換え可能で、新規作成のみ禁止します。

## 一括バックアップ・復元（初版） / Directory snapshots

Android専用。ゲームを終了し、設定 → システム → PSPファームウェア（XMB）→ 環境管理ツールから操作します。選択中のPSPユーザーにかかわらずユーザー001の保存ルートを使用し、通常のルートでは PSP、PSP-USERS、ISO-SHARED、ISO-USER、ISO をコピーします。ルート名がPSPの場合はバックアップ保管庫を除いたルートの内容をコピーします。NAND、メモステ、設定、セーブ、ステート、コンビ、管理ISOを含みます。外部パスのISO・PPST、アプリ内部のキャッシュ、SAF権限などは対象外です。

- バックアップ先: ルート/EXTEND-BACKUPS/backup-0001/DATA（ルート名がPSPの場合はPSP）。空き番号を使い、既存のバックアップを変更しません。
- 復元: 完了マーカーのあるバックアップを選び、同じ保管庫内の restore-0001/DATA または PSP へ展開します。現在使用中の環境を上書きしたり、自動的に切り替えたりしません。完了後に設定のメモステ保存先として展開先を手動選択します（既存データ移動は選ばないこと）。
- 列挙された各ファイルのコピーとサイズ確認が成功した場合だけ完了マーカーを書きます。失敗したフォルダは残り、完了バックアップとして表示されません。暗号学的ハッシュ、SAFプロバイダによる列挙漏れの完全検出、外部アプリによる同時変更への保証はありません。
- ISOを含めるため大きな空き容量が必要です。処理中はアプリを閉じず、外部アプリでファイルを変更しないでください。保管庫は同じストレージ内に作成されるため、端末故障・アンインストール対策には完成したバックアップの親フォルダを別の端末・ストレージへコピーしてください。機種変更先では保管庫に backup-NNNN フォルダを配置して復元します。設定ファイル等の機密情報を含む可能性があるため、第三者へ共有しないでください。
- v0.9.1では準備・列挙・コピー・サイズ確認・完了マーカー保存の段階、処理中の相対パス、現在のファイルの書き込み容量と割合、累計書き込み容量、確認済みファイル数、完了フォルダ数、最上位項目数、経過時間・最終進捗からの秒数を約0.5秒間隔で表示します。全体の容量を事前走査しないため全体百分率や残り時間は表示しません。長時間更新がない場合も、SAFやファイルI/O待ちの可能性がありフリーズと断定できません。
- 上書き復元、自動切替は未実装。ZIP方式は下記。v0.9.0でバックアップと新規フォルダ復元の実機成功報告あり。v0.9.1のバックアップ・復元の進捗表示も実機成功報告あり。

## ZIPバックアップ・復元 / ZIP snapshots (v0.9.4)

Androidの環境管理ツールにZIP方式を追加。既存のフォルダ形式は維持します。全管理環境を標準ZIP（libzip、ISO/CSO/CHD等は無圧縮、それ以外はDeflateレベル3）にまとめ、保管庫 EXTEND-BACKUPS/backup-NNNN.zip に保存します。アプリ専用のネイティブ保存領域に一時ZIPを作成し、構造・項目・サイズを確認してから保管庫にコピー、バイト照合後に反映します。通常時に一時ZIPは削除します。端末内でZIP約2個分の空き容量が必要です。強制終了時は一時ファイルが残ることがあります。暗号化なし。読み書きは分割し、ZIP全体をRAMに展開しません。

復元は保管庫に置いた backup-NNNN.zip のみ選択可能です。Extendのマーカー、階層、名前の重複、危険なパス、シンボリックリンク等の属性、暗号化、上限（25万項目・展開総量1TiB・深さ65）を事前確認し、新規restore-NNNN/DATAまたはPSPへ展開。各ファイルをEOFまで読みCRC・サイズを確認し、完了マーカーを作成します。現在の環境・ZIPは変更しません。途中失敗時は未完了フォルダが残る場合があります。外部ZIP一般の展開機能ではありません。保存先は手動選択し、既存データ移動は選ばないでください。進捗容量は圧縮元読込量とZIP転送量などの累計で、最終ZIPサイズや全体百分率ではありません。ZIP作成時は構造・転送バイト照合を行い、全ファイルのCRC検証は復元時に行います。ビルド・実機未検証。

## 選択バックアップ / Selective snapshots (v0.9.5)

フォルダ・ZIPの両方式で、全ユーザー・全メモステ共通の7カテゴリ（NAND、GAME、SAVEDATA、PPSSPP_STATE、共通ISO、ユーザーISO、メモステISO）を選択できます。初期状態は全選択。ISO一括除外も可能。設定・管理情報・その他の既存管理データは常に保持します。個別ファイルやユーザー単位の選択ではありません。既知の管理階層だけに除外を適用します。外部パスは従来通り対象外。除外したデータは復元されず、コンビや起動の互換性は保証されません。

全選択は従来V1、部分バックアップはV2マーカーに選択マスクを保存します。v0.9.5以降で復元でき、従来のV1も復元可能です。復元完了時に除外カテゴリを表示。既存環境への上書きなし。復元フォルダを稼働環境にした場合は親フォルダを削除しないでください。v0.9.4のZIPバックアップ・復元・環境切り替え・ゲーム内読込は実機成功報告あり。v0.9.5は2026-12-12（JST）にプレビュー公開済み。Full Access版の起動・復元・体感性能改善の実機報告あり。

## 保存先・復元元の選択 / External backup and restore (v0.9.6)

フォルダ／ZIPバックアップ開始前に、従来の EXTEND-BACKUPS または別の保存先をAndroidのフォルダ選択画面から指定できます。復元は従来の一覧のほか、別の場所にある完了済みバックアップフォルダ（EXTEND-COMPLETE.txt を含む親フォルダ）またはExtend形式ZIPを直接選択でき、展開先も独立して指定できます。ファイル名の変更は外部ZIP選択時に許容します。従来のV1/V2形式を維持し、新規 backup-NNNN / restore-NNNN の空き番号を使用します。既存データへの上書き・自動切替は行いません。

書き込み先は安全性を確認できるローカルフォルダ（内蔵ストレージ・SDカードの標準Android外部ストレージプロバイダ）に限定します。管理対象のPSPツリー内への再帰コピーや、フォルダ復元元内への展開を拒否します。旧保管庫は従来通り使用できます。クラウド等の不透明なプロバイダのフォルダは未対応です。ZIPは読み込み・seekに対応するプロバイダが必要です。権限・空き容量・ファイルの同時変更に注意してください。Android実機検証は未実施です。

Choose the legacy backup bank or another local destination folder. Restore a completed folder snapshot or an Extend ZIP from the system picker, with an independently selected extraction destination. No overwrite or automatic activation. The archive formats are unchanged. Output is limited to verifiable local folders; opaque/cloud directory providers are not supported.

## 音量・仮想リフレッシュレート / Audio and virtual refresh (v0.9.6)

ゲーム、代替速度、UI、実績通知、ゲームプレビューの音量設定上限を200%に拡張。100%までの特性と既定値、既存のリバーブ上限200%は維持します。100%超は線形増幅であり、音割れ・クリッピングの可能性があります。低い端末音量から試してください。開発者設定の仮想ディスプレイリフレッシュレートは1〜1000Hz（従来60〜1000Hz）。物理画面のHzや単純なFPSリミッターとは異なり、PSPのVBlankやゲーム動作に影響する実験機能です。ネットワーク速度制限・ハードコア時は60Hz未満を適用しません。通常は60Hzを推奨します。

Volume sliders support up to 200% amplification (clipping possible); defaults remain unchanged. Virtual display refresh rate supports 1–1000Hz, subject to network/hardcore restrictions. This affects emulated timing, not the physical display. Device testing pending.

## 設定値拡張・ZIP容量表示 / Extended ranges and ZIP size reporting (v0.9.7)

| 設定 / Setting | 従来 / Before | v0.9.7 |
| --- | --- | --- |
| 仮想CPUクロック / Virtual CPU clock | 0–1000 MHz | 0–1500 MHz |
| 代替速度1・2 / Alternative speed 1/2 | 0–1000%, 5%刻み | 0–2000%, 1%刻み |
| アナログ代替速度 / Analog alternative speed | 1–1000%, 5%刻み | 1–2000%, 1%刻み |
| 描画解像度 / Rendering resolution | Auto, 1–10x | Auto, 1–16x |
| フレームスキップ / Frame skipping | Off, 1–4 | Off, 1–10 |
| 連射間隔 / Rapid fire interval | 1–10 frames | 1–60 frames |
| タッチボタンサイズ・間隔 / Touch scale and spacing | 0.5–3.0x | 0.25–4.0x |
| タッチボタン自動非表示 / Auto-hide delay | 0–300 s | 0–3600 s |
| CWCheat更新間隔 / Refresh interval | 1–1000 ms | 1–5000 ms |

既定値は変更しません。CPUの0（Auto）、代替速度の0（Unlimited）・従来のDisabled、フレームスキップのOff、解像度のAutoは従来通り。代替速度は内部で整数FPSへ変換されるため、1%刻みは実速度の1%精度を保証しません。高い仮想CPUクロックは実機CPUのオーバークロックではありません。互換設定によるCPU制限を保持し、整数ミリ秒→サイクル変換を64bitで計算します。11–16xの通常描画はGPUの最大テクスチャサイズに応じて制限します（512px基準、情報がない場合は10x以下）。特殊なFBO・MSAA・VR・シェーダーやメモリ容量の制約は別途あり、高倍率での動作を保証しません。連射・フレームスキップ・速度の実際の挙動は内部処理や既存の安全制限によります。極端な値は発熱・音ズレ・不安定動作を起こす場合があります。v0.9.7は2026-12-12（JST）にプレビュー公開済み。

ZIP完了画面に圧縮前または展開済みのデータ容量、実際のZIPファイルサイズ、ZIP/元データ容量比、容量削減率、従来の累計処理容量を分けて表示します。容量は選択された管理データのファイルバイト数（完了マーカー除外）であり、ディスク割当容量ではありません。ZIPのヘッダ等はZIPファイルサイズに含まれます。元データが0Bの場合は比率を表示せず、ZIPサイズ取得不可の場合は不明表示。容量増加時の削減率は負値です。失敗時は完了容量・比率を表示しません。バックアップ形式は変更しません。

Defaults and existing sentinel values are retained. The new settings are experimental; high rendering scales may be capped by GPU limits and may still exhaust memory. Alternative speed is converted to integer FPS. ZIP completion reports actual archive size and selected uncompressed or verified extracted payload separately from cumulative I/O. The archive format is unchanged.

## 常時固定速度 / Persistent normal-mode speed (v0.9.8)

設定 → グラフィックス → フレームレートのコントロール → 常時固定速度を有効化。1–2000%を1%刻みで指定できます。既定は無効（100%）。ゲーム中の設定から変更すると再起動不要で通常モードに反映します。通常の全体設定・ゲーム別設定に保存し、次回起動時にも適用します。既存のゲーム別設定がある場合はその設定を優先します。

100%は現在の仮想リフレッシュレートに対する通常速度です。例：60Hz・300%は約180 VBlank/s、180Hz・100%は約180 VBlank/s、180Hz・300%は約540 VBlank/sを目標にします。内部では整数の目標FPSに丸めるため低い速度では1%単位で実速度が変わらないことがあります。カスタム速度1/2と早送りは従来の絶対的な目標速度で一時的に上書きし、通常モードに戻ると固定速度に復帰します。アナログ速度は固定速度から従来のアナログ速度目標へ補間します。代替速度用音量の既存動作は変更しません。ネット対戦制限・ハードコアでの減速制限を維持し、処理能力やゲームによって目標を達成できない場合があります。

キーマッピングで「固定速度を10%上げる」「固定速度を10%下げる」「固定速度を100%に戻す」を割り当てられます。押すたびに10パーセントポイント増減し、通常モードへ戻ります。無効状態から押すと100%を基準に有効化します。リセットは100%へ戻します（機能は有効のまま）。変更は通常の設定保存時に永続化します。デバッガーの速度モードを強制解除しません。

Persistent normal-mode speed is a saved multiplier (1–2000%, disabled by default). It is relative to the configured virtual refresh rate, not a change to VBlank timing itself. Existing alternate speed and fast-forward modes temporarily override it; analog speed interpolates from the baseline. Hotkeys adjust by ten percentage points or reset to 100%. Network and achievement restrictions are retained. v0.9.8 was published on 2026-12-13 (JST).

## 歴代バージョン再ビルド / Historical rebuilds

Actions → [Rebuild historical Extend Android APK](.github/workflows/historical_extend_build.yml) → Run workflow で、公開タグ（例: extend-v0.8.3、extend-v0.9.5、extend-v0.9.7）または7–40桁の曖昧でないコミットSHAを入力します。Allはそのソースで検出できるNormal系のエディションをビルドします。JDKは旧Workflowから17/21を推定するAutoまたは明示指定。完全ソースZIPは任意で、対象コミットと再帰サブモジュールを検証して収録します。APK・パッケージ情報・SOURCE-INFO・SHA256SUMSと任意のソースZIPをHistoricalBundleに収録します。

このWorkflowの権限はcontents: readのみ。タグ・公開リリース・ドラフトを変更しません。現行ソースへ移植せず過去のGradleプロジェクトを直接ビルドします。古い依存関係、SDK/NDK、JDK、サブモジュール、Gradle等の入手性によって再ビルドが失敗することがあります。当時存在しないエディションは生成できません。同一ソースでも当時のAPKとバイト単位で一致する保証はなく、古いAPKの上書きインストールにはAndroidのバージョン制限があります。初回の実行検証は未実施です。

Historical builds resolve an immutable commit, build the available original variants, and upload an artifact bundle without publishing or changing releases. Reproducibility and older dependencies are not guaranteed.

## Android ISO RAMキャッシュ / Android ISO RAM cache (v0.9.9)

設定 → システム → エミュレーション → ISOメモリキャッシュ。初期値は無効。Android向けの全体設定で、次回起動またはディスク挿入に適用します。既存の他OS向けRAMキャッシュ設定は維持します。

| モード | 動作 |
| --- | --- |
| 無効 | 通常の読み込み |
| バックグラウンド | 起動と並行して先頭から全体を読み込み、読み込み済み領域をRAMから提供 |
| 起動前 | ディスクイメージ全体を先に読み込んでから起動 |
| リモートのみ | HTTPのディスクだけ起動前に読み込み |

上限はAuto、512 MiB、1/2/4/8 GiB。実際には指定上限、取得した空きRAMの半分、1 GiBの余裕を残した容量の最小値で制限します。32bitプロセスでは最大512 MiB。/proc/meminfoのMemAvailableを取得できない場合は通常読み込みに戻ります。読み込み途中にも空きRAMを検査します。Androidのメモリ回収や他アプリ、GPUメモリの変動によって強制終了を完全に防ぐことはできません。

ISO/CSO/CHDなどPPSSPPがディスクとして識別したファイルを、元のFileLoaderが提供するバイト列のままキャッシュします。通常の圧縮ディスクは圧縮状態、ZIP内のディスク等は解決後のファイルサイズが対象です。ディレクトリ形式のゲームは対象外。高速化はストレージの待ち時間に依存し、CPU/GPU性能や仮想UMDのタイミング制限を解除しません。

起動前読み込みでは進捗率・読み込み容量・速度・残り時間の概算を表示し、キャッシュ中止ボタンで通常読み込みに戻せます（処理中の1回の読み込みが完了してから。通信待ち等で遅れる場合があります）。バックグラウンドではOSD進捗を表示。XMB起動時のマウントにも適用し、稼働中のUMD挿入/交換は長い起動前待ちを避けるためバックグラウンド方式にします。中止・読み込みエラー・RAM不足時は未完了キャッシュを破棄します。終了・交換時はローダーの破棄に合わせ解放します。ディスク取り出しだけではローダーが残る場合があります。

Android-only opt-in cache with sequential background fill, boot preload and remote-only preload. It conservatively checks MemAvailable and falls back to the original loader on insufficient memory, cancellation or a short read. A boot progress UI offers a skip-cache button. Live UMD mounts always use background fill. Compressed images retain their source representation; no file is modified. Build and device testing are pending.

## 本家v2.0.1統合・XMB ISOライブラリ / Upstream v2.0.1 integration (v1.0.0-rc1)

本家の描画切り替え型無制限早送りに追加された2000%上限は、グラフィックスで0（追加上限なし）〜20000%まで指定可能にしました。既定は本家と同じ2000%。固定速度・ネット対戦等の既存制限とは別です。

公式v2.0.1を統合し、Extendの独自速度設定・RAMキャッシュ・NAND/メモステ/ユーザー/コンビ・セーブステート・バックアップを維持する方針で差分を解消しました。コンパイルおよび動作確認はこれからです。

設定 → システム → PSP firmware (XMB) → XMBに表示するISOの場所 → Extendの有効なISOライブラリ。現在のPSPユーザーとメモリースティックの、各有効化された共通/ユーザー専用/メモステ専用ISOフォルダを本家の仮想PBP一覧へ統合します。元ファイルは移動・コピーしません。変更は次回XMB起動時に反映します。従来の無効/現在のゲームフォルダ/メモステISOも使用可能。ARKによるメモステISO列挙が有効な環境では本家と同様、メモステISOの二重表示を避けます。本家由来の一覧上限150件、検査上限200件（新しい更新日時を優先）、非再帰のISO/CSO/ZSO/CHD対象を維持します。

XMBから起動したゲームは現在のPSP環境を使用し、既存のRAMキャッシュ起動経路を通ります。メイン画面側のゲームコンビ選択は維持しますが、XMB起動からのコンビ自動切替は今回の対象外です。実機でのSAF、XMB、速度・高倍率、旧セーブステートの互換性検証が必要です。移行前にバックアップを取ってください。

The integration retains both Git histories. The XMB can list supported disc images from the active user's enabled Extend libraries, with upstream listing limits. XMB boot uses the current environment; combo auto-switching from XMB is not added. The original main-menu combo flow is retained. RAM cache is reused at disc boot. Build and device verification are pending.

## Android版の3種類 / Android editions

| Build variant | Android表示名 | Application ID | 全ファイルアクセス宣言 |
| --- | --- | --- | --- |
| NormalDebug | PPSSPP Extend Debug | org.ppsspp.extend | あり（任意） |
| NormalOptimized | PPSSPP Extend | org.ppsspp.extend.optimized | なし |
| NormalOptimizedFullAccess | PPSSPP Extend Full Access | org.ppsspp.extend.fullaccess | あり（任意） |

既存NormalDebugのアプリIDと署名設定を保持します。OptimizedFullAccessはOptimizedのビルド設定を継承し、About上のビルド種別とAndroid側のID・表示名・権限を区別します。JNI/Java名前空間は共通のままです。全ファイルアクセスはAndroid 11以降で手動許可する任意の権限で、他アプリの専用領域等への無制限アクセスではありません。一般配布はNormalOptimized、開発・検証はNormalDebug、必要時のみFull Accessを推奨します。3種類は別々のアプリ専用データ・SAF許可を持ちます。共有ストレージを選ぶ場合は必ず別々の保存ルートを指定してください。旧NormalOptimized（以前はDebugと同じID）から新IDへ設定は自動移行しません。v0.9.5の3種類のAPK検査・ビルドは成功し公開済みです。3種類の実機共存テストは未確認です。v0.9.6は2026-12-12（JST）にプレビュー公開済み。v0.9.7も公開済みです。v0.9.8も2026-12-13（JST）にプレビュー公開済み。v0.9.9は公開済みです。v1.0.0-rc1のビルド・実機検証は未実施です。

## 公開用ビルド / Release build

Manual Generate Android APK で任意のNormal系ビルドと fullSource=true を選ぶと、同一Actions実行・同一コミットからAPKと依存ソース込みZIP、SOURCE-INFO.txt、SHA256SUMS.txtを別々のArtifactsに生成します。ソースは再帰サブモジュールと全追跡ファイルを含め、Git履歴・ビルド環境は含めません。v0.9.6からは Actions → **Prepare Extend Android release draft** → Run workflow で3種類のAPK、完全ソースZIP、SOURCE-INFO.txt、全APKを含むSHA256SUMS.txtを同一コミットから生成・検証し、`EXPERIMENTAL_VERSION.txt` と `RELEASE_NOTES_<version>.md` に基づくPre-releaseのドラフトを作成します。既存のタグ・リリースを置き換えず、自動公開しません。ドラフトで添付物・署名・ライセンス・実機結果を確認してから手動でPublish releaseを押してください。失敗時は公開せず、ドラフトの有無を確認してから全ジョブを再実行してください（異なる実行attemptの成果物は混ぜません）。既存の手動APK Workflowも維持します。

Run **Prepare Extend Android release draft** for all three APKs and matching source, checksums and an unpublished pre-release draft. Review on GitHub Releases, then publish manually. Existing releases/tags are protected from replacement. No automatic public release.

日英ノート / Release notes: [v1.0.0-rc1](RELEASE_NOTES_1.0.0-rc1.md) / [v0.9.9](RELEASE_NOTES_0.9.9.md) / [v0.9.8](RELEASE_NOTES_0.9.8.md) / [v0.9.7](RELEASE_NOTES_0.9.7.md) / [v0.9.6](RELEASE_NOTES_0.9.6.md) / [v0.9.5](RELEASE_NOTES_0.9.5.md).

## 主な独自機能 / Features

| 機能 / Feature | 仕様 / Specification |
| --- | --- |
| 初期FW起動 / Early firmware boot | FW 1.00以降のVSH起動試行を許可 |
| NAND slots | 最大999、名前付け・直接選択 |
| Memory Stick slots | 最大999、名前付け・独立したデータと設定 |
| Combo profiles | NANDとメモステの組み合わせを最大999件登録 |
| Save states | 1ゲーム・1メモステあたり最大999枠、10件単位のページ、番号ジャンプ、保存済み一覧、最新・空きスロットへの移動 |
| Virtual Memory Stick | 1〜16,384 GiB（16 TiB）の仮想容量設定、XMB容量報告の拡張 |
| Android coexistence | NormalDebug / NormalOptimized / NormalOptimizedFullAccess の独立アプリID |

## PSP環境ユーザー管理 / PSP environment users

Androidの「設定 → システム → PSPファームウェア（XMB）」でPSP環境ユーザーを最大999件管理できます。001は既存の保存先をそのまま使用します。002〜999は選択済みの保存先直下の `PSP-USERS/PSP-002/PSP` などに独立した環境を作成します。AndroidのSAF権限の範囲を維持するため、既存保存先の兄弟フォルダへの移動はしません。

新規作成は空の環境です。既存NANDやセーブのコピーは行いません。各ユーザーのNAND、メモステ、コンビ、ゲーム別起動プロファイル、上限、通常の設定・セーブ・ステートが分離されます。設定は従来どおり各メモステのSYSTEMに保存されます。ユーザー名は表示名だけで、フォルダ名は変更しません。

ユーザー選択は共通の2記録ジャーナルで保存し、再起動後に読み込む設計です。作成・選択・現在の名前変更を実装し、ユーザー単位の削除・コピーは未実装です。一括バックアップは下記のフォルダ方式に対応します。外部指定PPST、任意のISO、アプリ共通キャッシュなどは自動で分離されません。これは管理上の分離であり、悪意あるソフトに対するアクセス制御ではありません。ルート変更は001・メモステ001で行ってください。上位ユーザー切替はAndroid専用で、明示的な --memstick 起動時は無効です。

## PSPユーザー上限・コンビ自動起動 / User limit and combo auto launch

PSPユーザー新規作成上限は1〜999（初期値999）で全ユーザー共通です。PSP-USERS内の2記録で保持します。上限は新規作成番号の制限で、上限外の既存ユーザーは一覧に * を付けて表示し、切り替え・改名を引き続き許可します。ファイルの削除や移動は行いません。

Androidでゲーム別プロファイルのコンビ切り替えを承認すると、アプリ再起動後、同じPSPユーザー・NAND・メモステ・コンビとプロファイルを確認して選択したゲームファイルを一度だけ起動します。再選択は不要です。プロセス終了時には引継ぎ情報が失われる設計です。環境不一致やファイルアクセス失敗の場合は自動起動しません。ファームウェア画面の手動コンビ切り替えは従来通りです。別メモステ内へのゲームファイルの探索・コピーは行いません。他プラットフォームは従来の再選択方式です。

## ISOフォルダ管理と旧FW音源 / ISO libraries and legacy firmware sounds

AndroidのPSP環境管理で、元の保存先直下の `ISO-SHARED`（全ユーザー共通）、現在のPSPユーザーのルート直下の `ISO-USER`（ユーザー専用）、選択中メモステ直下の `ISO`（メモステ専用）を自動準備します。メモステ001でも3種類は別パスです。新規ユーザーの作成時も専用フォルダを準備し、失敗時は管理画面から再作成できます。

「PSPファームウェア（XMB）→ ISOフォルダ管理」から各ライブラリの表示を変更できます。初期値は共通・ユーザーがオン、メモステがオフ。表示設定は現在のメモステのPPSSPP設定に保存します。各ライブラリは独立タブでISO/CSO/CHDを表示し、サブフォルダ移動、検索、起動に対応します。既存のゲームタブ・履歴・任意パス起動は変更せず、ファイルの移動・コピー・削除やXMBへの仮想ISOマウントは行いません。表示設定はアクセス制御ではありません。

PSP操作音の検索に従来の名前に加え、1.00 Bogus系のゼロ埋め名と1.02開発版系のVSH1113接頭辞を候補として追加します。RCO内のVAGを読み込めることが前提で、不一致や欠損の音は個別にPPSSPP標準音へフォールバックします。実際の旧FWファイルでの互換性は未検証です。ログに採用された音源名・読み取れたVAG名を出力します。

## UMD挿入・交換とメモステコピー / UMD and Memory Stick copy

UMD挿入・交換画面にもメインメニューと同じ表示設定の共通ISO、ユーザーISO、メモステISOタブを追加します。選択時は既存のUMD挿入・交換処理を利用し、現在のPSP環境を変更せず、ゲーム別コンビ切り替えや再起動を行いません。XMBのメモリースティック一覧への仮想マウントとは別機能です。

AndroidのPSPファームウェア画面の「メモリースティックユーザー → メモステ間データコピー」で、現在のPSPユーザーに属する既存スロットから任意のコピー元・先を選びます。対象は PSP/GAME、PSP/SAVEDATA、メモステ直下のISOのいずれか1種類ずつです。v0.9.2ではソース一覧をバックグラウンドで読み込み、チェックボックスで最上位のファイル・フォルダを個別・複数選択できます。初期状態は未選択で、全選択・全解除に対応します。フォルダを選ぶと内部全体をコピーします。個々のファイルはサイズを表示し、フォルダ容量の事前集計は行いません。コピー開始時に選択項目の名前・種別・更新時刻（取得可能な範囲）・ファイルサイズを再確認し、途中で新しく追加された最上位項目を自動選択しません。コピー中は相対パス、ファイル進捗率、処理済み選択項目数（スキップを含む）、累計書き込み容量、経過時間を表示します。ゲーム実行中は不可。コピー先に同名の項目があればフォルダ単位でスキップし、コピー元・既存項目の削除や上書きは行いません。NAND、SYSTEM、他PSPユーザーは対象外です。

v0.9.3ではメモステ間移動（GAME/SAVEDATA/ISO）、環境管理ツールの3階層ISOライブラリ間コピー・移動（現在のPSPユーザーの既存ISOフォルダのみ）、ステートセーブ個別・複数選択コピーを追加しました。移動は確認ダイアログ後、ステージング・反映・公開済みコピーと元の全ファイルのバイト照合を行い、照合成功した項目だけ元を削除します。元の削除は照合済みファイルと空のフォルダのみ。失敗時は処理を停止し、完全な移動先コピーを維持します。削除途中の失敗では元が一部残る場合があります。外部アプリでの同時変更を防ぐロックはなく、移動したISOの履歴・外部ショートカット等のパスは自動更新しません。

ステートコピーは PSP/PPSSPP_STATE の通常 .ppst と対応する .jpg / .name.txt（存在する場合）をセットで扱い、元を保持します。Undo履歴・load_undo.ppst・管理外パスは除外。同名の本体・関連ファイル・Undoファイルがあればセットをスキップします。ステート本体は関連ファイルの反映後に公開します。途中失敗では一時ファイルや関連ファイルだけが残る場合があります。コピー先のFW・ゲーム版・設定・PPSSPP版とのロード互換性は保証されません。ステートの移動は未実装です。

コピーはワーカーで行い、新規項目ごとに一時名で作成、ファイルの書き込み・サイズ確認後に同じ親フォルダ内で正式名へ変更します。ハッシュ照合・全体の一括ロールバック・途中キャンセルは未実装です。失敗時は停止し、完了済み項目と .experimental-copy-* の一時項目が残る場合があります。処理中は外部アプリで対象フォルダを変更しないでください。SAFプロバイダのリネーム対応が必要です。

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

メインメニューの「PPSSPP Extendについて」（縦画面は情報アイコン）で独自版、本家Gitバージョン、Androidバージョン名・コード、コミット、ブランチ、ビルド種別、構成日時（UTC）、Actions実行IDを確認・共有できます。本家クレジットも維持します。

Normal系APKの独自版とバージョンコードは `EXPERIMENTAL_VERSION.txt` が正本です。版番号は major.minor.patch または major.minor.patch-rcN で指定します。v1.0.0-rc1は130000100（v0.9.9の130000099より大きい値）。次の公開版ではコードを必ず増加させます。同一リビジョンの再ビルドは同一コードで、コミットとActions実行IDで区別します。従来のANDROID_VERSION_NAME/CODE指定はNormal系には適用しません。他フレーバーは従来方式です。

手動ビルドのAPK・アーティファクト名に独自版（Normal系）、種別、コミット、実行番号と再実行番号を含めます。日時はCMakeの構成時刻で、インストール日時ではありません。未埋め込み情報は不明と表示します。既存の署名・アプリID・保存形式は維持します。ビルド・実機検証は未確認です。

## Build (Android)

一般の利用者は本リポジトリを自身のGitHubアカウントへフォークし、`experimental-vsh-2.0` ブランチを取得してください。フォーク時に既定ブランチだけをコピーする設定は解除してください。

1. 自分のフォークで GitHub Actions を有効化。
2. **Manual Generate Android APK** ワークフローの **Run workflow** を選択。
3. Branch: `experimental-vsh-2.0`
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

v0.6.6ではNormalDebug APKのみ、v0.9.5からはNormalDebugとNormalOptimizedFullAccessで、Android 11以降に「すべてのファイルへのアクセス」をユーザーが任意で許可できます。通常は許可不要で、従来のSAFを使用します。一覧取得が0件になる端末での検証用です。

1. ExtendのAPKをインストールし、Android設定の「特別なアプリアクセス」→「すべてのファイルへのアクセス」から PPSSPP Extend を選び、必要な場合のみ許可。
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

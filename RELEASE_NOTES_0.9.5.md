# PPSSPP Extend v0.9.5 — Preview / プレビュー版

本家PPSSPP正式版v2.0を土台にした非公式実験版です。旧Experimental VSH v0.8.3とは別アプリとしてインストールできます。

## 主な機能

- 最大999のPSPユーザー、NAND、メモステ、コンビ管理。ゲーム別起動プロファイルと再起動診断。
- 最大999枠のステートセーブ、名前付け・個別コピー。
- 共通・ユーザー・メモステの3階層ISOライブラリ、個別コピー・照合付き移動。
- フォルダ／ZIPバックアップ、新規フォルダ復元、リアルタイム進捗。
- v0.9.5: NAND、GAME、通常セーブ、ステート、3種ISOの選択バックアップ。設定・管理情報は常に保存。

## 注意事項

Android向けプレビューです。3種類は独立したアプリIDで共存可能な設計です。

| ビルド | 用途 | 全ファイルアクセス |
| --- | --- | --- |
| NormalDebug | 開発・検証 | 任意 |
| NormalOptimized | 一般配布 | なし |
| NormalOptimizedFullAccess | 最適化・ストレージ管理 | 任意 |

各アプリで別々の保存先を使ってください。既存データを事前に別のストレージへ保存し、旧版・本家と同じ保存ルートを共有しないでください。部分バックアップは除外したデータを復元しません。復元は新規フォルダへの展開のみ。FW、ゲーム、外部パスとの互換性は保証されません。音量・リフレッシュレート拡張は後続版予定です。

---

An unofficial experimental fork based on official PPSSPP v2.0.

Features: independent PSP users, NAND and Memory Stick slots, combo profiles, extended named save states, three ISO libraries, verified file moves, folder/ZIP backups and selective backup categories with live progress. Partial backups omit unchecked categories; management metadata is retained. Restore into a new folder only. Back up valuable data separately before use.

Android preview: NormalDebug (development, optional full-file access), NormalOptimized (general distribution), and NormalOptimizedFullAccess (optimized, optional full-file access). Each has its own application ID. Use separate data directories for each edition and upstream/legacy builds. Not affiliated with the official PPSSPP project.

License: GPL-2.0-or-later; bundled components retain their respective licenses. Based on PPSSPP by Henrik Rydgard and contributors.

# PPSSPP Extend v0.9.8 — Preview / プレビュー版

本家PPSSPP v2.0を土台にした非公式Android拡張版です。v0.9.7の後継プレビューです。

## v0.9.8の新機能

- 常時固定速度：1–2000%、1%刻み。既定は無効（100%）。通常モードの速度を起動時から適用し、ゲーム中にも変更できます。
- 全体設定・ゲーム別設定に保存。カスタム速度1/2・早送り等は一時的に上書きし、通常モードに戻ると固定速度が再適用されます。
- キーマッピング：固定速度を10パーセントポイント増減、100%へリセット。
- 固定速度は現在の仮想リフレッシュレートを基準とします。仮想VBlank周期自体は変更しません。ネット対戦制限、ハードコア減速制限は維持します。
- GitHub Actionsに歴代バージョン再ビルド用Workflowを追加。公開タグやコミットSHAを指定し、当時の対応エディション・任意の完全ソース・SHA256をArtifactsに出力できます。公開済みリリースは変更しません。

高速度や高解像度は実験的な機能です。端末性能やゲーム、GPU、音声等の制限により設定値どおり動作しないことがあります。過去のソースは当時の依存関係が取得できる場合にビルド可能で、当時のAPKとのバイト単位の一致は保証しません。

| ビルド | 用途 | 全ファイルアクセス |
| --- | --- | --- |
| NormalDebug | 開発・検証 | 任意 |
| NormalOptimized | 一般利用 | なし |
| NormalOptimizedFullAccess | 最適化・ストレージ管理 | 任意 |

各エディションの保存ルートを分離し、重要なデータは別ストレージへバックアップしてください。バックアップ形式は従来のV1/V2を維持しています。

---

An unofficial Android preview fork based on PPSSPP v2.0.

New: persistent normal-mode speed multiplier from 1 to 2000% in 1% increments; disabled by default. Apply on startup and adjust in-game. Saved in global/per-game settings. Temporary alternate speeds and fast-forward override the multiplier; returning to normal mode restores it. Mappable hotkeys adjust by ten percentage points or reset to 100%. The multiplier is relative to virtual refresh rate, not a VBlank timing change. Existing network and hardcore restrictions apply. Hardware and game behavior may limit achievable speeds.

A separate historical Android build workflow accepts an existing Extend tag or unambiguous commit SHA and creates available original APK variants, optional recursive source ZIP, metadata and checksums in an artifact bundle. It cannot modify published releases; historical dependencies and byte-identical builds are not guaranteed.

Android editions: NormalDebug (development, optional full-file access), NormalOptimized (general use), NormalOptimizedFullAccess (optimized, optional full-file access). Use separate storage roots and back up important data.

License: GPL-2.0-or-later; bundled components retain their respective licenses. Based on PPSSPP by Henrik Rydgard and contributors. Not affiliated with the official PPSSPP project.

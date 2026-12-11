# PPSSPP Extend v0.9.6 — Preview / プレビュー版

本家PPSSPP v2.0を土台にした非公式Android拡張版です。v0.9.5の後継プレビューです。

## v0.9.6の新機能

- フォルダ・ZIPバックアップの保存先を標準Androidのフォルダ選択画面から指定可能。従来のEXTEND-BACKUPSも使用可能。
- 別のディレクトリにあるExtend形式ZIP、完了済みバックアップフォルダを直接指定して復元。新規展開先も独立して指定可能。
- ゲーム・代替速度・UI・実績通知・ゲームプレビューの音量上限200%。既定値は変更なし。
- 開発者設定の仮想ディスプレイリフレッシュレート1〜1000Hz。ネットワーク速度制限・ハードコア時は60Hz未満を適用しません。
- 3種類のAndroid APKと完全ソース、SHA256、公開前ドラフトを同一コミットから生成するリリースWorkflowを追加。

## 注意事項

Androidプレビュー版です。既存データを別ストレージに保存してください。復元は新規フォルダのみで、上書きや自動切替は行いません。完了マーカーのあるExtend形式のみ対応。従来のV1/V2バックアップを維持しています。外部出力は安全性を確認できるローカルフォルダに限定し、クラウド等のフォルダプロバイダは未対応です。ZIP読み込みにはseek可能なファイルが必要です。100%超の音量では音割れやクリッピングの可能性があります。仮想Hzは物理画面のリフレッシュレートではなく、PSPのタイミングに影響します。通常は60Hzを推奨します。

| ビルド | 用途 | 全ファイルアクセス |
| --- | --- | --- |
| NormalDebug | 開発・検証 | 任意 |
| NormalOptimized | 一般利用 | なし |
| NormalOptimizedFullAccess | 最適化・ストレージ管理 | 任意 |

各アプリは別のアプリIDを使用します。共有ストレージを指定する場合は、本家・旧版を含めて別々の保存ルートを使用してください。

---

An unofficial Android preview fork based on PPSSPP v2.0.

New: choose a local destination for folder/ZIP backups; browse for a completed folder snapshot or Extend ZIP in another directory and choose a separate extraction destination. No overwrite or automatic activation. Existing backup formats are retained. Output is limited to verifiable local storage; opaque/cloud folder providers are not supported. Volume controls now support up to 200% (clipping possible); defaults remain unchanged. Virtual display refresh rate supports 1–1000Hz, subject to network/hardcore restrictions; this affects emulated timing, not the physical screen. 60Hz is recommended for normal use.

Android editions: NormalDebug (development, optional full-file access), NormalOptimized (general use), NormalOptimizedFullAccess (optimized, optional full-file access). Back up valuable data separately and use separate data roots.

License: GPL-2.0-or-later; bundled components retain their respective licenses. Based on PPSSPP by Henrik Rydgard and contributors. Not affiliated with the official PPSSPP project.
